#include "ui/ConversionWorker.h"
#include "library/AudioImportService.h"

#include <QCryptographicHash>
#include <QFileInfo>
#include <QDir>
#include <QTemporaryFile>
#include "core/ProcessWait.h"
#include <QProcess>
#include <QStandardPaths>

#include <taglib/attachedpictureframe.h>
#include <taglib/flacfile.h>
#include <taglib/fileref.h>
#include <taglib/vorbisfile.h>
#include <taglib/flacpicture.h>
#include <taglib/flacproperties.h>
#include <taglib/id3v2tag.h>
#include <taglib/tpropertymap.h>
#include <taglib/wavfile.h>

namespace opendeck {
namespace ui {

namespace {

QString ffmpegExecutable() {
    return QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
}

const QStringList djPcmOptions = {"-ar", "44100", "-ac", "2", "-c:a", "pcm_s16le"};

QByteArray decodedPcm(const QString& ffmpeg, const QString& path, QString* error, const QAtomicInteger<bool>* cancel) {
    QProcess process;
    process.start(ffmpeg, QStringList{"-v", "error", "-nostdin", "-i", path, "-map", "0:a:0"}
            + djPcmOptions + QStringList{"-f", "s16le", "-"});
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 bytes = 0;
    if (!waitForProcess(process, 180000, cancel, error, [&](const QByteArray& chunk) {
        hash.addData(chunk);
        bytes += chunk.size();
    }) || bytes == 0) return {};
    return hash.result();
}

} // namespace

ConversionWorker::ConversionWorker(QObject* parent) : QObject(parent) {
}

void ConversionWorker::run() {
    int succeeded = 0;
    int failed = 0;
    for (int i = 0; i < m_jobs.size(); ++i) {
        if (m_cancelFlag != nullptr && m_cancelFlag->loadRelaxed()) {
            break;
        }
        emit itemStarted(i, QFileInfo(m_jobs.at(i).source).fileName());
        emit progress(i, m_jobs.size());
        const ConversionOutcome outcome = convert(m_jobs.at(i), i);
        if (outcome.ok) {
            ++succeeded;
        } else {
            ++failed;
        }
        emit itemFinished(i, outcome);
    }
    emit finished(succeeded, failed);
}

ConversionOutcome ConversionWorker::convert(const ConversionJob& job, int row) const {
    ConversionOutcome outcome;
    outcome.row = row;
    outcome.target = job.target;

    const QString ffmpeg = ffmpegExecutable();
    if (ffmpeg.isEmpty()) {
        outcome.message = QStringLiteral("No se encontró ffmpeg en el PATH");
        return outcome;
    }

    outcome.sourceHash = library::AudioImportService::fileHash(job.source, m_cancelFlag);
    if (outcome.sourceHash.isEmpty()) {
        outcome.message = QStringLiteral("No se pudo verificar el archivo de origen");
        return outcome;
    }
    const QByteArray sourcePath = job.source.toLocal8Bit();
    TagLib::FileRef source(sourcePath.constData());
    if (source.isNull() || !source.file()->isValid() || !source.audioProperties()) {
        outcome.message = QStringLiteral("No se pudo leer el audio de origen");
        return outcome;
    }
    const int sampleRate = source.audioProperties()->sampleRate();
    const int channels = source.audioProperties()->channels();
    auto* flac = dynamic_cast<TagLib::FLAC::File*>(source.file());
    auto* vorbis = dynamic_cast<TagLib::Vorbis::File*>(source.file());
    const int bitDepth = flac ? flac->audioProperties()->bitsPerSample() : 0;
    const auto properties = source.file()->properties();
    TagLib::List<TagLib::FLAC::Picture*> pictures;
    if (flac) pictures = flac->pictureList();
    else if (vorbis && vorbis->tag()) pictures = vorbis->tag()->pictureList();
    outcome.sampleRate = 44100;
    outcome.channels = 2;
    outcome.bitDepth = 16;

    // Only our own temporary file is ever passed to ffmpeg with overwrite enabled.
    QTemporaryFile temporary(QFileInfo(job.target).absolutePath() + "/.ode-XXXXXX.wav");
    if (!temporary.open()) {
        outcome.message = temporary.errorString();
        return outcome;
    }
    const QString workingPath = temporary.fileName();
    temporary.close();

    // 1) Decode and re-encode as PCM. -map_metadata 0 copies what ffmpeg can;
    //    TagLib restores the full tag set below.
    QProcess conversion;
    conversion.start(ffmpeg, QStringList{"-v", "error", "-nostdin", "-y", "-i", job.source,
            "-map", "0:a:0", "-map_metadata", "0"} + djPcmOptions
            + QStringList{"-rf64", "never", workingPath});
    if (!waitForProcess(conversion, 300000, m_cancelFlag, &outcome.message)) return outcome;
    if (QFileInfo(workingPath).size() == 0) {
        outcome.message = QStringLiteral("No se generó el WAV");
        return outcome;
    }

    // 2) Restore every tag (including custom Vorbis comment keys) and the
    //    embedded cover art in the WAV container.
    {
        const QByteArray targetPath = workingPath.toLocal8Bit();
        TagLib::RIFF::WAV::File wav(targetPath.constData());
        if (!wav.isValid()) {
            outcome.message = QStringLiteral("No se pudo abrir el WAV generado");
            return outcome;
        }
        if (TagLib::Tag* tag = wav.tag()) {
            tag->setTitle(properties.value("TITLE").isEmpty()
                    ? TagLib::String() : properties.value("TITLE").front());
            tag->setArtist(properties.value("ARTIST").isEmpty()
                    ? TagLib::String() : properties.value("ARTIST").front());
            tag->setAlbum(properties.value("ALBUM").isEmpty()
                    ? TagLib::String() : properties.value("ALBUM").front());
            tag->setGenre(properties.value("GENRE").isEmpty()
                    ? TagLib::String() : properties.value("GENRE").front());
            tag->setComment(properties.value("COMMENT").isEmpty()
                    ? TagLib::String() : properties.value("COMMENT").front());
            tag->setTrack(properties.value("TRACKNUMBER").isEmpty()
                    ? 0 : properties.value("TRACKNUMBER").front().toInt());
            tag->setYear(properties.value("DATE").isEmpty()
                    ? 0 : properties.value("DATE").front().toInt());
        }
        // Returns the keys the container could not store; the basics are also
        // written explicitly above so no common tag is lost.
        wav.setProperties(properties);

        if (!pictures.isEmpty()) {
            TagLib::ID3v2::Tag* id3 = wav.ID3v2Tag();
            if (id3 != nullptr) {
                for (const TagLib::FLAC::Picture* picture : pictures) {
                    auto* frame = new TagLib::ID3v2::AttachedPictureFrame;
                    frame->setMimeType(picture->mimeType());
                    frame->setPicture(picture->data());
                    frame->setDescription(picture->description());
                    frame->setType(static_cast<TagLib::ID3v2::AttachedPictureFrame::Type>(
                            picture->type()));
                    id3->addFrame(frame);
                }
            }
        }
        if (!wav.save()) {
            outcome.message = QStringLiteral("No se pudo guardar la metadata en el WAV");
            return outcome;
        }
    }

    // Count the tags that survived the round trip.
    {
        const QByteArray targetPath = workingPath.toLocal8Bit();
        TagLib::RIFF::WAV::File wav(targetPath.constData());
        const auto* audio = wav.audioProperties();
        if (!wav.isValid() || !audio || audio->format() != 1 || audio->bitsPerSample() != 16
                || audio->channels() != 2 || audio->sampleRate() != 44100
                || QFileInfo(workingPath).size() > 0xffffffffLL) {
            outcome.message = QStringLiteral("El WAV generado excede el perfil PCM de cabina o el límite de FAT32");
            return outcome;
        }
        {
            const TagLib::PropertyMap restored = wav.properties();
            for (auto tag = properties.begin(); tag != properties.end(); ++tag) {
                if (restored.value(tag->first) == tag->second) ++outcome.tagCount;
            }
            if (outcome.tagCount < static_cast<int>(properties.size())) {
                outcome.message = QStringLiteral("Metadata parcial: %1 de %2 claves")
                                          .arg(outcome.tagCount)
                                          .arg(static_cast<int>(properties.size()));
            }
        }
    }

    // Compare the published samples with an independent decode to the target format.
    QString verifyError;
    const QByteArray originalPcm = decodedPcm(ffmpeg, job.source, &verifyError, m_cancelFlag);
    const QByteArray convertedPcm = originalPcm.isEmpty() ? QByteArray() : decodedPcm(ffmpeg, workingPath, &verifyError, m_cancelFlag);
    if (originalPcm.isEmpty() || convertedPcm.isEmpty()) {
        outcome.message = QStringLiteral("No se pudo verificar el PCM: %1")
                                  .arg(verifyError);
        return outcome;
    }
    if (originalPcm != convertedPcm) {
        outcome.message = QStringLiteral("El audio del WAV difiere del PCM de cabina esperado");
        return outcome;
    }

    if (m_cancelFlag && m_cancelFlag->loadRelaxed()) {
        outcome.message = QStringLiteral("Operación cancelada");
        return outcome;
    }
    outcome.wavHash = library::AudioImportService::fileHash(workingPath, m_cancelFlag);
    if (outcome.wavHash.isEmpty()
            || outcome.sourceHash != library::AudioImportService::fileHash(job.source, m_cancelFlag)) {
        outcome.message = QStringLiteral("Conversión cancelada o el archivo de origen cambió");
        return outcome;
    }
    // QFile::rename refuses an existing destination, including a late collision.
    if (!QFile::rename(workingPath, job.target)) {
        outcome.message = QStringLiteral("No se publicó el WAV: destino ocupado o no escribible. El archivo existente se conserva.");
        return outcome;
    }
    temporary.setAutoRemove(false);
    outcome.ok = true;
    outcome.lossless = sampleRate == 44100 && channels == 2 && bitDepth > 0 && bitDepth <= 16;
    if (outcome.message.isEmpty())
        outcome.message = QStringLiteral("WAV DJ verificado · 44,1 kHz · 16 bits · estéreo");
    return outcome;
}

} // namespace ui
} // namespace opendeck
