#include "ui/LibraryController.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QUrl>
#include <QSet>
#include <QTimer>

#include "library/AudioImportService.h"
#include "library/DatabaseManager.h"
#include "library/LibraryRelocator.h"
#include "library/TrackRepository.h"

namespace opendeck {
namespace ui {

LibraryController::LibraryController(library::DatabaseManager& db, QObject* parent)
        : QAbstractListModel(parent), m_db(db) {
    reload();
    auto* timer = new QTimer(this);
    timer->setInterval(5000);
    connect(timer, &QTimer::timeout, this, [this] {
        if (m_missingCount > 0 && !m_importing) missingTrackIds();
    });
    timer->start();
    connect(this, &LibraryController::importProgress, this, [this](int current, int total) {
        m_importStatus = QStringLiteral("Importando %1/%2…").arg(current).arg(total);
        emit importingChanged();
    });
}

LibraryController::~LibraryController() {
    m_cancelImport.storeRelaxed(true);
    if (m_importThread) m_importThread->wait();
    if (m_relocateThread) m_relocateThread->wait();
}

void LibraryController::cancelImport() { m_cancelImport.storeRelaxed(true); }

void LibraryController::importAsync(const QList<QUrl>& urls, qint64 playlistId) {
    if (m_importing || urls.isEmpty()) return;
    delete m_importThread;
    m_cancelImport.storeRelaxed(false);
    m_importing = true;
    m_importStatus = QStringLiteral("Buscando archivos…");
    emit importingChanged();
    const QString dbPath = m_db.databasePath();
    m_importThread = QThread::create([this, urls, dbPath, playlistId] {
        QStringList files;
        for (const auto& url : urls) {
            if (m_cancelImport.loadRelaxed()) break;
            if (!url.isLocalFile()) continue;
            const QString path = url.toLocalFile();
            if (QFileInfo(path).isDir()) {
                QDirIterator it(path, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
                while (it.hasNext() && !m_cancelImport.loadRelaxed()) {
                    const QString file = it.next();
                    if (library::AudioImportService::isSupportedExtension(file)) files.append(file);
                }
            } else if (library::AudioImportService::isSupportedExtension(path)) files.append(path);
        }
        files.removeDuplicates();
        library::DatabaseManager workerDb(dbPath);
        QString error;
        int imported = 0, skipped = 0, failed = 0;
        QList<qint64> trackIds;
        if (workerDb.open(&error)) {
            library::TrackRepository repository(workerDb);
            for (int i = 0; i < files.size() && !m_cancelImport.loadRelaxed(); ++i) {
                emit importProgress(i + 1, files.size());
                const auto track = library::AudioImportService::readMetadata(files[i], &m_cancelImport);
                if (m_cancelImport.loadRelaxed()) break;
                if (track.fileHash.isEmpty()) { ++failed; continue; }
                bool changed = false;
                const auto id = repository.importTrack(track, &changed);
                if (!id) ++failed;
                else if (changed) ++imported;
                else ++skipped;
                if (playlistId > 0 && id > 0) trackIds.append(id);
            }
        }
        const bool cancelled = m_cancelImport.loadRelaxed();
        QMetaObject::invokeMethod(this, [this, imported, skipped, failed, error, cancelled, playlistId, trackIds] {
            m_importStatus = error.isEmpty()
                ? QStringLiteral("%1%2 importadas · %3 duplicadas · %4 errores")
                    .arg(cancelled ? QStringLiteral("Cancelado · ") : QString()).arg(imported).arg(skipped).arg(failed)
                : QStringLiteral("Error importando: %1").arg(error);
            // The thread has no more work touching the library at this point.
            m_importThread->wait();
            m_importing = false;
            reload();
            if (!trackIds.isEmpty()) emit playlistTracksImported(playlistId, trackIds);
            emit importingChanged();
            emit importFinished(imported, skipped);
        }, Qt::QueuedConnection);
    });
    m_importThread->setParent(this);
    m_importThread->start();
}

int LibraryController::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(m_tracks.size());
}

QVariant LibraryController::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_tracks.size()) {
        return {};
    }
    const core::Track& t = m_tracks.at(index.row());
    switch (role) {
    case IdRole: return t.id;
    case TitleRole: return t.title;
    case ArtistRole: return t.artist;
    case AlbumRole: return t.album;
    case GenreRole: return t.genre;
    case YearRole: return t.year;
    case DurationRole: return t.duration;
    case BpmRole: return t.bpm;
    case KeyRole: return t.musicalKey;
    case KeyConfidenceRole: return t.keyConfidence;
    case AnalysisStatusRole: return static_cast<int>(t.analysisStatus);
    case FilePathRole: return t.filePath;
    case MissingRole: return !QFileInfo(t.filePath).isFile();
    case BpmTaggedRole: return t.bpmTagged;
    case BpmDetectedRole: return t.bpmDetected;
    default: return {};
    }
}

QHash<int, QByteArray> LibraryController::roleNames() const {
    return {
            {IdRole, "trackId"},
            {TitleRole, "title"},
            {ArtistRole, "artist"},
            {AlbumRole, "album"},
            {GenreRole, "genre"},
            {YearRole, "year"},
            {DurationRole, "duration"},
            {BpmRole, "bpm"},
            {KeyRole, "key"},
            {KeyConfidenceRole, "keyConfidence"},
            {AnalysisStatusRole, "analysisStatus"},
            {FilePathRole, "filePath"},
            {MissingRole, "missing"},
            {BpmTaggedRole, "bpmTagged"},
            {BpmDetectedRole, "bpmDetected"},
    };
}

int LibraryController::importFiles(const QList<QUrl>& urls) {
    // Flatten the drop payload (files and folders) into a list of audio paths.
    QStringList files;
    for (const QUrl& url : urls) {
        if (!url.isLocalFile()) {
            continue;
        }
        const QString path = url.toLocalFile();
        const QFileInfo info(path);
        if (info.isDir()) {
            collectAudioFiles(path, files);
        } else if (library::AudioImportService::isSupportedExtension(path)) {
            files.append(path);
        }
    }

    library::TrackRepository repository(m_db);
    int imported = 0;
    int skipped = 0;
    const int total = files.size();

    for (int i = 0; i < files.size(); ++i) {
        emit importProgress(i + 1, total);
        const QString& path = files.at(i);

        core::Track track = library::AudioImportService::readMetadata(path);

        // Deduplicate by content hash (persistent identity) or, failing that,
        // by path.
        if (track.fileHash.isEmpty()) {
            ++skipped;
            continue;
        }
        bool changed = false;
        if (repository.importTrack(track, &changed) && changed) ++imported;
        else ++skipped;
    }

    reload();
    emit importFinished(imported, skipped);
    return imported;
}

int LibraryController::importFolder(const QString& path) {
    return importFiles({QUrl::fromLocalFile(path)});
}

int LibraryController::trackCount() const {
    return static_cast<int>(m_tracks.size());
}

qint64 LibraryController::trackIdAt(int row) const {
    if (row < 0 || row >= m_tracks.size()) {
        return 0;
    }
    return m_tracks.at(row).id;
}

void LibraryController::reload() {
    beginResetModel();
    library::TrackRepository repository(m_db);
    m_tracks = repository.allTracks();
    endResetModel();
    emit trackCountChanged();
    missingTrackIds();
}

QList<qint64> LibraryController::missingTrackIds() {
    QList<qint64> ids;
    for (const core::Track& track : m_tracks) {
        if (!QFileInfo(track.filePath).isFile()) ids.append(track.id);
    }
    const int count = ids.size();
    if (count != m_missingCount) {
        m_missingCount = count;
        emit missingCountChanged();
    }
    return ids;
}

int LibraryController::removeMissing(const QList<qint64>& ids) {
    if (m_importing) return -1;
    const QSet<qint64> confirmed(ids.begin(), ids.end());
    auto missing = missingTrackIds();
    missing.removeIf([&](qint64 id) { return !confirmed.contains(id); });
    return removeTracks(missing);
}

int LibraryController::removeTracks(const QList<qint64>& ids) {
    if (m_importing) return -1;
    const QSet<qint64> selected(ids.begin(), ids.end());
    QList<qint64> existing;
    for (const auto& track : m_tracks) {
        if (selected.contains(track.id)) existing.append(track.id);
    }
    if (existing.isEmpty()) return 0;

    library::TrackRepository repository(m_db);
    if (!repository.removeTracks(existing)) return -1;
    reload();
    emit tracksRemoved();
    return existing.size();
}

bool LibraryController::trackMissing(qint64 trackId) const {
    for (const core::Track& t : m_tracks) {
        if (t.id == trackId) return !QFileInfo(t.filePath).isFile();
    }
    return false;
}

QString LibraryController::trackExpectedPath(qint64 trackId) const {
    for (const core::Track& t : m_tracks) {
        if (t.id == trackId) return t.filePath;
    }
    return {};
}

QString LibraryController::trackTitle(qint64 trackId) const {
    for (const core::Track& t : m_tracks) {
        if (t.id == trackId) return t.title;
    }
    return {};
}

QString LibraryController::trackArtist(qint64 trackId) const {
    for (const core::Track& t : m_tracks) {
        if (t.id == trackId) return t.artist;
    }
    return {};
}

bool LibraryController::relocateTrack(qint64 trackId, const QString& newPath) {
    if (m_importing || newPath.isEmpty()) return false;
    library::TrackRepository repository(m_db);
    for (core::Track& t : m_tracks) {
        if (t.id != trackId) continue;
        if (QFileInfo(newPath).isFile()) {
            t.filePath = newPath;
            const bool ok = repository.updateTrack(t);
            if (ok) {
                missingTrackIds(); // refresh count
                emit trackCountChanged();
            }
            return ok;
        }
        return false;
    }
    return false;
}

int LibraryController::missingCount() const {
    return m_missingCount;
}

int LibraryController::relocateMissing() {
    if (m_importing) return 0;
    QString error;
    const library::RelocationReport report = library::LibraryRelocator::relocate(m_db, &error);
    reload();
    return report.relocated;
}

void LibraryController::relocateMissingAsync() {
    if (m_importing || m_relocating) return;
    delete m_relocateThread;
    m_relocateThread = nullptr;
    m_relocating = true;
    const QString dbPath = m_db.databasePath();
    m_relocateThread = QThread::create([this, dbPath] {
        int relocated = 0;
        library::DatabaseManager workerDb(dbPath);
        QString error;
        if (workerDb.open(&error)) {
            const library::RelocationReport report =
                    library::LibraryRelocator::relocate(workerDb, &error);
            relocated = report.relocated;
        }
        QMetaObject::invokeMethod(this, [this, relocated] {
            if (m_relocateThread) m_relocateThread->wait();
            m_relocating = false;
            if (relocated > 0) reload();
            emit relocationFinished(relocated);
        }, Qt::QueuedConnection);
    });
    m_relocateThread->setParent(this);
    m_relocateThread->start();
}

void LibraryController::refresh() {
    reload();
}

void LibraryController::collectAudioFiles(const QString& dir, QStringList& out) {
    QDir directory(dir);
    const QFileInfoList entries = directory.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo& entry : entries) {
        if (entry.isDir()) {
            collectAudioFiles(entry.absoluteFilePath(), out);
        } else if (library::AudioImportService::isSupportedExtension(entry.absoluteFilePath())) {
            out.append(entry.absoluteFilePath());
        }
    }
}

} // namespace ui
} // namespace opendeck
