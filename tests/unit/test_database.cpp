#include <QtTest>
#include <QTemporaryDir>
#include <QSqlDatabase>
#include <QSqlQuery>

#include "core/models/playlist.h"
#include "core/models/track.h"
#include "library/DatabaseManager.h"
#include "library/PlaylistRepository.h"
#include "library/TrackRepository.h"

using namespace opendeck;

namespace {

// Builds a database with the *original* v1 schema, optionally applying the
// v2 changes but deliberately omitting `is_folder` (the bug an earlier build
// shipped). `version` is the value stored in schema_version afterwards.
bool createLegacyDatabase(QSqlDatabase& db, int version) {
    QSqlQuery q(db);
    const QStringList statements = {
            QStringLiteral("CREATE TABLE schema_version (version INTEGER NOT NULL)"),
            QStringLiteral(R"SQL(
                CREATE TABLE tracks (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    title TEXT NOT NULL DEFAULT '', artist TEXT NOT NULL DEFAULT '',
                    album TEXT NOT NULL DEFAULT '', genre TEXT NOT NULL DEFAULT '',
                    year INTEGER NOT NULL DEFAULT 0, duration REAL NOT NULL DEFAULT 0,
                    file_path TEXT NOT NULL, file_hash TEXT NOT NULL DEFAULT '',
                    sample_rate INTEGER NOT NULL DEFAULT 0,
                    bitrate INTEGER NOT NULL DEFAULT 0,
                    channels INTEGER NOT NULL DEFAULT 0, bpm REAL NOT NULL DEFAULT 0,
                    musical_key TEXT NOT NULL DEFAULT '',
                    analysis_status INTEGER NOT NULL DEFAULT 0,
                    created_at TEXT NOT NULL DEFAULT (datetime('now'))
                ))SQL"),
            QStringLiteral("CREATE UNIQUE INDEX idx_tracks_hash ON tracks(file_hash)"),
            QStringLiteral(R"SQL(
                CREATE TABLE playlists (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    name TEXT NOT NULL,
                    parent_id INTEGER REFERENCES playlists(id) ON DELETE CASCADE,
                    sort_order INTEGER NOT NULL DEFAULT 0,
                    created_at TEXT NOT NULL DEFAULT (datetime('now'))
                ))SQL"),
            QStringLiteral(R"SQL(
                CREATE TABLE playlist_entries (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    playlist_id INTEGER NOT NULL,
                    track_id INTEGER NOT NULL,
                    position INTEGER NOT NULL DEFAULT 0
                ))SQL"),
    };
    for (const QString& statement : statements) {
        if (!q.exec(statement)) {
            return false;
        }
    }

    if (version >= 2) {
        // Everything that migration 2 adds, except `is_folder`.
        const QStringList v2 = {
                QStringLiteral("ALTER TABLE tracks ADD COLUMN label TEXT NOT NULL DEFAULT ''"),
                QStringLiteral("ALTER TABLE tracks ADD COLUMN comment TEXT NOT NULL DEFAULT ''"),
                QStringLiteral("ALTER TABLE tracks ADD COLUMN isrc TEXT NOT NULL DEFAULT ''"),
                QStringLiteral("ALTER TABLE tracks ADD COLUMN mix_name TEXT NOT NULL DEFAULT ''"),
                QStringLiteral("ALTER TABLE tracks ADD COLUMN composer TEXT NOT NULL DEFAULT ''"),
                QStringLiteral("ALTER TABLE tracks ADD COLUMN sample_depth INTEGER NOT NULL DEFAULT 0"),
                QStringLiteral("ALTER TABLE tracks ADD COLUMN track_number INTEGER NOT NULL DEFAULT 0"),
                QStringLiteral("ALTER TABLE tracks ADD COLUMN disc_number INTEGER NOT NULL DEFAULT 0"),
                QStringLiteral("ALTER TABLE tracks ADD COLUMN rating INTEGER NOT NULL DEFAULT 0"),
                QStringLiteral("ALTER TABLE tracks ADD COLUMN color_id INTEGER NOT NULL DEFAULT 0"),
                QStringLiteral("ALTER TABLE tracks ADD COLUMN date_added TEXT NOT NULL DEFAULT ''"),
                QStringLiteral(R"SQL(
                    CREATE TABLE track_beats (
                        track_id INTEGER NOT NULL, position INTEGER NOT NULL,
                        beat_number INTEGER NOT NULL DEFAULT 1,
                        time REAL NOT NULL DEFAULT 0, tempo REAL NOT NULL DEFAULT 0
                    ))SQL"),
                QStringLiteral(R"SQL(
                    CREATE TABLE track_cues (
                        id INTEGER PRIMARY KEY AUTOINCREMENT, track_id INTEGER NOT NULL,
                        kind INTEGER NOT NULL DEFAULT 0, hot_cue INTEGER NOT NULL DEFAULT 0,
                        time REAL NOT NULL DEFAULT 0, loop_time REAL NOT NULL DEFAULT 0,
                        color_id INTEGER NOT NULL DEFAULT 0,
                        name TEXT NOT NULL DEFAULT '', comment TEXT NOT NULL DEFAULT ''
                    ))SQL"),
                QStringLiteral(R"SQL(
                    CREATE TABLE track_waveform (
                        track_id INTEGER NOT NULL, channel INTEGER NOT NULL DEFAULT 0,
                        peaks BLOB NOT NULL
                    ))SQL"),
        };
        for (const QString& statement : v2) {
            if (!q.exec(statement)) {
                return false;
            }
        }
    }
    return q.exec(QStringLiteral("INSERT INTO schema_version (version) VALUES (%1)")
                          .arg(version));
}

bool hasIsFolder(const QSqlDatabase& db) {
    QSqlQuery q(db);
    if (!q.exec(QStringLiteral("PRAGMA table_info(playlists)"))) {
        return false;
    }
    while (q.next()) {
        if (q.value(1).toString() == QStringLiteral("is_folder")) {
            return true;
        }
    }
    return false;
}

} // namespace

class TestDatabase : public QObject {
    Q_OBJECT

  private slots:
    void insertAndQueryTrack() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        library::DatabaseManager db(dir.path() + QStringLiteral("/test.db"));
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));

        library::TrackRepository repo(db);
        core::Track t;
        t.title = QStringLiteral("Track One");
        t.artist = QStringLiteral("Artist A");
        t.album = QStringLiteral("Album X");
        t.genre = QStringLiteral("House");
        t.year = 2024;
        t.duration = 301.5;
        t.filePath = QStringLiteral("/music/a.mp3");
        t.fileHash = QStringLiteral("abc123");
        t.sampleRate = 44100;
        t.bitrate = 320;
        t.channels = 2;
        t.bpm = 128.5;
        t.musicalKey = QStringLiteral("8A");
        t.keyConfidence = 0.72;

        const qint64 id = repo.insertTrack(t);
        QVERIFY(id > 0);

        const auto tracks = repo.allTracks();
        QCOMPARE(tracks.size(), 1);
        QCOMPARE(tracks[0].id, id);
        QCOMPARE(tracks[0].title, QStringLiteral("Track One"));
        QCOMPARE(tracks[0].artist, QStringLiteral("Artist A"));
        QCOMPARE(tracks[0].bpm, 128.5);
        QCOMPARE(tracks[0].musicalKey, QStringLiteral("8A"));
        QCOMPARE(tracks[0].keyConfidence, 0.72);
        t.id = id;
        t.keyConfidence = 0.25;
        QVERIFY(repo.updateTrack(t));
        QCOMPARE(repo.allTracks().first().keyConfidence, 0.25);
        QCOMPARE(tracks[0].duration, 301.5);
        QVERIFY(repo.existsByHash(QStringLiteral("abc123")));
        QVERIFY(repo.existsByPath(QStringLiteral("/music/a.mp3")));
        QVERIFY(!repo.existsByHash(QStringLiteral("missing")));
    }

    // Same path with different bytes is a replacement, not a duplicate: the old
    // analysis and the WAV converted from the old bytes must not survive.
    void replacingContentAtTheSamePathInvalidatesAnalysisAndConversion() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        library::DatabaseManager db(dir.path() + QStringLiteral("/test.db"));
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));
        library::TrackRepository repo(db);

        core::Track original;
        original.title = QStringLiteral("Loop");
        original.filePath = QStringLiteral("/music/loop.flac");
        original.fileHash = QStringLiteral("hash-old");
        original.bpm = 128.0;
        bool changed = false;
        const qint64 id = repo.importTrack(original, &changed);
        QVERIFY(id > 0);
        QVERIFY(changed);

        // The old bytes own the analysis and the converted WAV.
        core::Track analysed = repo.tracksByIds({id}).first();
        analysed.analysisStatus = core::AnalysisStatus::Analyzed;
        analysed.musicalKey = QStringLiteral("8A");
        core::Beat beat;
        beat.time = 0.5;
        beat.number = 1;
        beat.tempo = 128.0;
        QVERIFY(repo.saveAnalysis(analysed, {beat}, QByteArray(4, 'x')));
        QVERIFY(repo.registerVerifiedWav(QStringLiteral("hash-old"),
                dir.path() + QStringLiteral("/loop.wav"), QStringLiteral("wav-old")));

        core::Track replaced = original;
        replaced.fileHash = QStringLiteral("hash-new");
        replaced.bpm = 90.0;
        changed = false;
        QCOMPARE(repo.importTrack(replaced, &changed), id);
        QVERIFY(changed);

        const core::Track stored = repo.tracksByIds({id}).first();
        QCOMPARE(stored.fileHash, QStringLiteral("hash-new"));
        QCOMPARE(stored.bpm, 90.0);
        QCOMPARE(stored.analysisStatus, core::AnalysisStatus::NotAnalyzed);
        QVERIFY(repo.beats(id).isEmpty());
        QCOMPARE(repo.verifiedWav(QStringLiteral("hash-new")).first, QString());
        QCOMPARE(repo.verifiedWav(QStringLiteral("hash-old")).first,
                dir.path() + QStringLiteral("/loop.wav"));

        // Re-importing the same bytes again is a duplicate and changes nothing.
        changed = true;
        QCOMPARE(repo.importTrack(replaced, &changed), id);
        QVERIFY(!changed);
    }

    void keepsTaggedAndEstimatedBpmApart() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        library::DatabaseManager db(dir.path() + QStringLiteral("/test.db"));
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));
        library::TrackRepository repo(db);

        core::Track track;
        track.title = QStringLiteral("Tagged");
        track.filePath = QStringLiteral("/music/tagged.flac");
        track.fileHash = QStringLiteral("tagged-hash");
        track.bpmTagged = 90.0;
        track.bpmDetected = 120.185;
        track.bpm = core::effectiveBpm(track);
        QCOMPARE(track.bpm, 90.0);
        const qint64 id = repo.insertTrack(track);
        QVERIFY(id > 0);

        core::Track stored = repo.tracksByIds({id}).first();
        QCOMPARE(stored.bpmTagged, 90.0);
        QCOMPARE(stored.bpmDetected, 120.185);
        QCOMPARE(stored.bpm, 90.0);

        // Choosing the estimate moves the effective value, not the tag.
        stored.bpmSource = core::BpmSource::Detected;
        stored.bpm = core::effectiveBpm(stored);
        QCOMPARE(stored.bpm, 120.185);
        QVERIFY(repo.updateTrack(stored));

        const core::Track chosen = repo.tracksByIds({id}).first();
        QCOMPARE(chosen.bpmSource, core::BpmSource::Detected);
        QCOMPARE(chosen.bpm, 120.185);
        QCOMPARE(chosen.bpmTagged, 90.0);

        // A source with no value on its side falls back instead of going silent.
        core::Track fallback = chosen;
        fallback.bpmSource = core::BpmSource::Tagged;
        fallback.bpmDetected = 0.0;
        QCOMPARE(core::effectiveBpm(fallback), 90.0);
        // A row migrated from the single-column schema has no provenance at all:
        // the stored effective value survives until analysis fills both sides.
        fallback.bpmTagged = 0.0;
        QCOMPARE(core::effectiveBpm(fallback), 120.185);
    }

    // A v4 database has one bpm column and no provenance. Migration must not
    // invent a side: the old value survives and both new columns stay empty.
    void migrationDoesNotFabricateProvenance() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        library::DatabaseManager db(dir.path() + QStringLiteral("/test.db"));
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));
        QSqlQuery insert(db.database());
        QVERIFY(insert.exec(QStringLiteral(
                "INSERT INTO tracks (title, file_path, file_hash, bpm, analysis_status) "
                "VALUES ('Legacy', '/m/legacy.flac', 'legacy-hash', 90, 2)")));
        library::TrackRepository repo(db);
        const QList<core::Track> tracks = repo.allTracks();
        QCOMPARE(tracks.size(), 1);
        QCOMPARE(tracks.first().bpm, 90.0);
        QCOMPARE(tracks.first().bpmTagged, 0.0);
        QCOMPARE(tracks.first().bpmDetected, 0.0);
        QCOMPARE(core::effectiveBpm(tracks.first()), 90.0);
    }

    // The real v4 shape: no provenance columns and no v5 row. Reopening must
    // add them through ALTER TABLE without inventing a side.
    void upgradesV4ProvenanceColumnsWithoutFabricating() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.path() + QStringLiteral("/test.db");
        {
            library::DatabaseManager db(path);
            QString error;
            QVERIFY2(db.open(&error), qPrintable(error));
            QSqlQuery insert(db.database());
            QVERIFY(insert.exec(QStringLiteral(
                    "INSERT INTO tracks (title, file_path, file_hash, bpm, analysis_status) "
                    "VALUES ('Legacy', '/m/legacy.flac', 'legacy-hash', 90, 2)")));
            QSqlQuery drop(db.database());
            QVERIFY(drop.exec(QStringLiteral("ALTER TABLE tracks DROP COLUMN bpm_source")));
            QVERIFY(drop.exec(QStringLiteral("ALTER TABLE tracks DROP COLUMN bpm_detected")));
            QVERIFY(drop.exec(QStringLiteral("ALTER TABLE tracks DROP COLUMN bpm_tagged")));
            QVERIFY(drop.exec(QStringLiteral("DELETE FROM schema_version WHERE version>=5")));
        }

        library::DatabaseManager reopened(path);
        QString error;
        QVERIFY2(reopened.open(&error), qPrintable(error));
        library::TrackRepository repo(reopened);
        const QList<core::Track> tracks = repo.allTracks();
        QCOMPARE(tracks.size(), 1);
        QCOMPARE(tracks.first().bpm, 90.0);
        QCOMPARE(tracks.first().bpmTagged, 0.0);
        QCOMPARE(tracks.first().bpmDetected, 0.0);
        QCOMPARE(core::effectiveBpm(tracks.first()), 90.0);

        QSqlQuery columns(reopened.database());
        QVERIFY(columns.exec(QStringLiteral("PRAGMA table_info(tracks)")));
        QStringList names;
        while (columns.next()) names.append(columns.value(1).toString());
        QVERIFY(names.contains(QStringLiteral("bpm_tagged")));
        QVERIFY(names.contains(QStringLiteral("bpm_detected")));
        QVERIFY(names.contains(QStringLiteral("bpm_source")));
    }

    void migrationIsIdempotent() {
        QTemporaryDir dir;
        const QString path = dir.path() + QStringLiteral("/test.db");
        QString error;
        {
            library::DatabaseManager db(path);
            QVERIFY2(db.open(&error), qPrintable(error));
        }
        // Reopening the same file must migrate cleanly (no duplicate table).
        library::DatabaseManager db2(path);
        QVERIFY2(db2.open(&error), qPrintable(error));
    }

    void upgradesLegacyV1Database() {
        QTemporaryDir dir;
        const QString path = dir.path() + QStringLiteral("/legacy.db");
        const QString connection = QStringLiteral("legacy_v1_setup");
        {
            QSqlDatabase legacy = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
            legacy.setDatabaseName(path);
            QVERIFY(legacy.open());
            QVERIFY(createLegacyDatabase(legacy, 1));
            legacy.close();
        }
        QSqlDatabase::removeDatabase(connection);

        library::DatabaseManager db(path);
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));
        QVERIFY(hasIsFolder(db.database()));

        library::PlaylistRepository repository(db);
        core::Playlist playlist;
        playlist.name = QStringLiteral("Main Room");
        QVERIFY(repository.savePlaylist(playlist) > 0);
        QCOMPARE(repository.allPlaylists().size(), 1);
    }

    void repairsV2DatabaseMissingIsFolder() {
        // Regression: a database created by the original v1 schema that had
        // already reached schema_version 2 with the broken build. Without the
        // `is_folder` column, `SELECT ... is_folder` and the INSERT both fail,
        // so playlists never show up and cannot be created in the UI.
        QTemporaryDir dir;
        const QString path = dir.path() + QStringLiteral("/legacy.db");
        const QString connection = QStringLiteral("legacy_v2_setup");
        {
            QSqlDatabase legacy = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
            legacy.setDatabaseName(path);
            QVERIFY(legacy.open());
            QVERIFY(createLegacyDatabase(legacy, 2));
            QVERIFY(!hasIsFolder(legacy));
            legacy.close();
        }
        QSqlDatabase::removeDatabase(connection);

        library::DatabaseManager db(path);
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));
        QVERIFY(hasIsFolder(db.database()));

        library::PlaylistRepository repository(db);
        core::Playlist playlist;
        playlist.name = QStringLiteral("Main Room");
        const qint64 id = repository.savePlaylist(playlist);
        QVERIFY(id > 0);
        QCOMPARE(repository.allPlaylists().size(), 1);
        QCOMPARE(repository.allPlaylists().first().name, QStringLiteral("Main Room"));

        // A second open must not try to add the column again.
        library::DatabaseManager reopened(path);
        QVERIFY2(reopened.open(&error), qPrintable(error));
    }
};

QTEST_MAIN(TestDatabase)
#include "test_database.moc"
