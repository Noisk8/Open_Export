#include <QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>

#include <cmath>
#include <cstring>

#include "audio/AudioAnalysisService.h"
#include "library/AudioImportService.h"
#include "library/DatabaseManager.h"
#include "library/TrackRepository.h"
#include "ui/AnalysisController.h"

using namespace opendeck;

namespace {

// Writes a mono 16 bit WAV made of short 1 kHz bursts at a known tempo. The
// onset envelope of this signal has a very clear periodicity, so it is a good
// fixture for the tempo and beat grid detectors.
bool writePulseWave(const QString& path, double bpm, double seconds, double offset = 0.0, double endBpm = 0.0) {
    constexpr int kRate = 44100;
    const int total = static_cast<int>(kRate * seconds);
    const double period = 60.0 / bpm;

    std::vector<double> pulses;
    for (double t = offset; t < seconds; t += 60 / (endBpm > 0 ? bpm + (endBpm - bpm) * t / seconds : bpm))
        pulses.push_back(t);
    size_t pulse = 0;
    QByteArray pcm(total * 2, 0);
    for (int i = 0; i < total; ++i) {
        const double time = static_cast<double>(i) / kRate;
        while (pulse + 1 < pulses.size() && pulses[pulse + 1] <= time) ++pulse;
        const double phase = time < offset ? period : time - pulses[pulse];
        const double envelope = phase < 0.06 ? std::exp(-phase * 45.0) : 0.0;
        const double sample =
                std::sin(2.0 * M_PI * 1000.0 * time) * envelope * 22000.0;
        const auto value = static_cast<qint16>(
                qBound(-32768.0, sample, 32767.0));
        std::memcpy(pcm.data() + i * 2, &value, sizeof(value));
    }

    QByteArray wav;
    const quint32 dataSize = static_cast<quint32>(pcm.size());
    const quint32 riffSize = 36 + dataSize;
    const quint16 channels = 1, bits = 16, format = 1, blockAlign = 2;
    const quint32 rate = kRate, byteRate = kRate * 2;
    auto appendU16 = [&wav](quint16 value) {
        wav.append(char(value & 0xff));
        wav.append(char((value >> 8) & 0xff));
    };
    auto appendU32 = [&wav](quint32 value) {
        for (int i = 0; i < 4; ++i) {
            wav.append(char((value >> (8 * i)) & 0xff));
        }
    };
    wav.append("RIFF", 4);
    appendU32(riffSize);
    wav.append("WAVE", 4);
    wav.append("fmt ", 4);
    appendU32(16);
    appendU16(format);
    appendU16(channels);
    appendU32(rate);
    appendU32(byteRate);
    appendU16(blockAlign);
    appendU16(bits);
    wav.append("data", 4);
    appendU32(dataSize);
    wav.append(pcm);

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    return file.write(wav) == wav.size();
}

// Resident set size of this process, or -1 where the kernel does not expose it.
qint64 residentBytes() {
    QFile status(QStringLiteral("/proc/self/status"));
    if (!status.open(QIODevice::ReadOnly)) return -1;
    const QList<QByteArray> lines = status.readAll().split('\n');
    for (const QByteArray& line : lines) {
        if (line.startsWith("VmRSS:"))
            return line.simplified().split(' ').value(1).toLongLong() * 1024;
    }
    return -1;
}

} // namespace

class TestAnalysis : public QObject {
    Q_OBJECT

  private slots:
    void exactKeys_data() {
        QTest::addColumn<int>("root");
        QTest::addColumn<bool>("minor");
        QTest::addColumn<QString>("expected");
        const QStringList major{"8B","3B","10B","5B","12B","7B","2B","9B","4B","11B","6B","1B"};
        const QStringList minorKeys{"5A","12A","7A","2A","9A","4A","11A","6A","1A","8A","3A","10A"};
        for (int root = 0; root < 12; ++root) {
            QTest::newRow(qPrintable(QString("major-%1").arg(root))) << root << false << major[root];
            QTest::newRow(qPrintable(QString("minor-%1").arg(root))) << root << true << minorKeys[root];
        }
    }
    void exactKeys() {
        QFETCH(int, root);
        QFETCH(bool, minor);
        QFETCH(QString, expected);
        // Independent symbolic triads: no detector profile copied into fixtures.
        double chroma[12] = {};
        chroma[root] = 3;
        chroma[(root + (minor ? 3 : 4)) % 12] = 2;
        chroma[(root + 7) % 12] = 2;
        QCOMPARE(audio::AudioAnalysisService::keyFromChroma(chroma), expected);
        QTemporaryDir dir;
        const QString path = dir.filePath("triad.wav");
        const auto hz = [](int midi) { return 440.0 * std::pow(2.0, (midi - 69) / 12.0); };
        const QString signal = QString("aevalsrc=0.3*sin(2*PI*%1*t)+0.2*sin(2*PI*%2*t)+0.2*sin(2*PI*%3*t):s=44100:d=2")
                .arg(hz(60 + root), 0, 'f', 8)
                .arg(hz(60 + root + (minor ? 3 : 4)), 0, 'f', 8)
                .arg(hz(67 + root), 0, 'f', 8);
        QCOMPARE(QProcess::execute("ffmpeg", {"-v", "error", "-f", "lavfi", "-i", signal, path}), 0);
        QCOMPARE(audio::AudioAnalysisService::analyze(path).musicalKey, expected);
    }

    void ffmpegIsPresent() {
        QVERIFY(audio::AudioAnalysisService::ffmpegAvailable());
    }

    void detectsTempoAndBuildsBeatGrid() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.path() + QStringLiteral("/120bpm.wav");
        QVERIFY(writePulseWave(path, 120.0, 12.0));

        const audio::AnalysisResult result = audio::AudioAnalysisService::analyze(path);
        QVERIFY2(result.ok, qPrintable(result.error));
        QVERIFY2(std::abs(result.bpm - 120.0) < 3.0,
                qPrintable(QStringLiteral("BPM detectado: %1").arg(result.bpm)));
        QVERIFY(result.beats.size() >= 20);
        // Beat phase does not establish bar position.
        QCOMPARE(result.beats.first().number, 0);
        QCOMPARE(result.beats.at(1).number, 0);
        QVERIFY(std::abs(result.beats.at(1).time - result.beats.first().time - 0.5) < 0.025);
        for (const core::Beat& beat : result.beats) {
            QVERIFY(beat.tempo > 0);
        }
    }

    void usesTaggedTempoForGrid() {
        QTemporaryDir dir;
        const auto wav = dir.filePath("pulse.wav");
        const auto flac = dir.filePath("tagged.flac");
        QVERIFY(writePulseWave(wav, 120.0, 8.0));
        QCOMPARE(QProcess::execute("ffmpeg", {"-v", "error", "-i", wav, "-metadata",
                "BPM=60.25", flac}), 0);
        // The grid follows the tag, but the estimate is still reported, so the
        // tag can never masquerade as a detector result.
        const auto result = audio::AudioAnalysisService::analyze(flac);
        QVERIFY2(std::abs(result.bpm - 120.0) < 3.0,
                qPrintable(QStringLiteral("BPM detectado: %1").arg(result.bpm)));
        QVERIFY(result.beats.size() > 2);
        QCOMPARE(result.beats[1].tempo, 60.25);
        QVERIFY(std::abs(result.beats[1].time - result.beats[0].time - 60 / 60.25) < 0.0001);
    }

    // Re-analyzing must not let the tag survive as the estimate, and must not
    // lose it either: the same audio reports the same estimate whether or not
    // it carries a tag.
    void taggedAndEstimatedTempoAreIndependent() {
        if (!audio::AudioAnalysisService::ffmpegAvailable()) QSKIP("ffmpeg unavailable");
        // The tag must not perturb the detector at any tempo: the verifier found
        // 1.2 BPM of drift at 128 and 1.45 at 174 when the tag skipped the
        // multi-beat refinement.
        for (const double bpm : {120.0, 128.0, 174.0}) {
            QTemporaryDir dir;
            const auto wav = dir.filePath("pulse.wav");
            const auto tagged = dir.filePath("tagged.flac");
            const auto untagged = dir.filePath("clean.flac");
            QVERIFY(writePulseWave(wav, bpm, 12.0));
            QCOMPARE(QProcess::execute("ffmpeg", {"-v", "error", "-y", "-i", wav, "-metadata",
                    "BPM=90", tagged}), 0);
            QCOMPARE(QProcess::execute("ffmpeg", {"-v", "error", "-y", "-i", wav, untagged}), 0);

            const auto withTag = audio::AudioAnalysisService::analyze(tagged);
            const auto withoutTag = audio::AudioAnalysisService::analyze(untagged);
            QVERIFY(withTag.ok && withoutTag.ok);
            QVERIFY2(std::abs(withTag.bpm - withoutTag.bpm) < 0.001,
                    qPrintable(QStringLiteral("%1 BPM: %2 with tag vs %3 without")
                                       .arg(bpm).arg(withTag.bpm).arg(withoutTag.bpm)));
            QVERIFY2(std::abs(withTag.bpm - 90.0) > 1.0,
                    qPrintable(QStringLiteral("BPM estimado: %1").arg(withTag.bpm)));
            QCOMPARE(withTag.beats.first().tempo, 90.0);

            // Asking for the estimate instead moves the grid, not the stored tag.
            const auto fromAudio = audio::AudioAnalysisService::analyze(tagged, nullptr, false);
            QVERIFY(fromAudio.ok);
            QVERIFY2(std::abs(fromAudio.beats.first().tempo - bpm) < 10,
                    qPrintable(QString("reference %1 first tempo %2 first time %3").arg(bpm).arg(fromAudio.beats.first().tempo).arg(fromAudio.beats.first().time)));
            QVERIFY2(std::abs(fromAudio.bpm - bpm) < 3.0,
                    qPrintable(QStringLiteral("%1 BPM fixture estimated %2").arg(bpm).arg(fromAudio.bpm)));
        }
    }

    void estimatesPulseTempo_data() {
        QTest::addColumn<double>("bpm");
        QTest::newRow("slow") << 72.0;
        QTest::newRow("house") << 128.0;
        QTest::newRow("drum-and-bass") << 174.0;
    }

    void estimatesPulseTempo() {
        QFETCH(double, bpm);
        QTemporaryDir dir;
        const QString path = dir.filePath("beat.wav");
        QVERIFY(writePulseWave(path, bpm, 120.0, 0.137));
        const auto result = audio::AudioAnalysisService::analyze(path);
        QVERIFY(!result.beats.isEmpty());
        const double period = 60.0 / bpm;
        const double phase = std::remainder(result.beats.first().time - 0.137, period);
        const double drift = result.beats.last().time - result.beats.first().time
                - (result.beats.size() - 1) * period;
        qInfo("reference=%.3f bpm_error=%.6f phase_ms=%.3f drift_ms=%.3f", bpm,
              result.bpm - bpm, phase * 1000, drift * 1000);
        QVERIFY(std::isfinite(phase) && std::isfinite(drift));
        // Characterization limits, not professional timing requirements.
        QVERIFY(std::abs(phase) < 0.010);
        QVERIFY(std::abs(drift) < 0.010);
        QVERIFY2(std::abs(result.bpm - bpm) < 1, qPrintable(QString::number(result.bpm)));
    }

    void followsChangingTempo_data() {
        QTest::addColumn<double>("startBpm");
        QTest::addColumn<double>("endBpm");
        QTest::newRow("accelerando") << 100.0 << 150.0;
        QTest::newRow("ritardando") << 150.0 << 100.0;
    }
    void followsChangingTempo() {
        QFETCH(double, startBpm);
        QFETCH(double, endBpm);
        QTemporaryDir dir;
        const auto path = dir.filePath("ramp.wav");
        QVERIFY(writePulseWave(path, startBpm, 90, 0.137, endBpm));
        const auto result = audio::AudioAnalysisService::analyze(path);
        QVERIFY(result.ok);
        std::vector<double> expected;
        for (double t = 0.137; t < 90; t += 60 / (startBpm + (endBpm - startBpm) * t / 90)) expected.push_back(t);
        QCOMPARE(result.beats.size(), qsizetype(expected.size()));
        double maxError = 0;
        for (int i = 0; i < result.beats.size(); ++i) {
            maxError = std::max(maxError, std::abs(result.beats[i].time - expected[i]));
            QCOMPARE(result.beats[i].number, 0);
        }
        qInfo("variable tempo maximum timing error_ms=%.3f", maxError * 1000);
        QVERIFY(maxError < 0.010);
        QVERIFY(std::abs(result.beats.last().tempo - result.beats.first().tempo) > 35);
        library::DatabaseManager db(dir.filePath("library.db"));
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));
        library::TrackRepository repository(db);
        core::Track track;
        track.filePath = path;
        track.fileHash = "variable-tempo-fixture";
        track.id = repository.insertTrack(track);
        QVERIFY(track.id > 0);
        QVERIFY(repository.saveAnalysis(track, result.beats, result.peaks));
        const auto stored = repository.beats(track.id);
        QCOMPARE(stored.size(), result.beats.size());
        for (int i = 0; i < stored.size(); ++i) {
            QCOMPARE(stored[i].time, result.beats[i].time);
            QCOMPARE(stored[i].tempo, result.beats[i].tempo);
            QCOMPARE(stored[i].number, 0);
        }
    }

    void keyUsesAudioAfterTwoMinutes() {
        QTemporaryDir dir;
        const auto path = dir.filePath("late.wav");
        const QString signal = R"(aevalsrc=if(lt(t\,125)\,0\,0.3*sin(2*PI*261.625565*t)+0.2*sin(2*PI*329.627557*t)+0.2*sin(2*PI*391.995436*t)):s=22050:d=130)";
        QCOMPARE(QProcess::execute("ffmpeg", {"-v", "error", "-f", "lavfi", "-i", signal, path}), 0);
        const auto result = audio::AudioAnalysisService::analyze(path);
        QCOMPARE(result.musicalKey, QString("8B"));
        QVERIFY(result.keyConfidence > 0);
        QVERIFY(result.keyConfidence <= 1);
        double uniform[12];
        std::fill(std::begin(uniform), std::end(uniform), 1.0);
        double confidence = 1;
        QVERIFY(audio::AudioAnalysisService::keyFromChroma(uniform, &confidence).isEmpty());
        QCOMPARE(confidence, 0.0);
    }

    void waveformHasTheRightResolution() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.path() + QStringLiteral("/wave.wav");
        QVERIFY(writePulseWave(path, 128.0, 4.0));

        const audio::AnalysisResult result = audio::AudioAnalysisService::analyze(path);
        QVERIFY(result.ok);
        const int expected = static_cast<int>(std::ceil(
                result.duration * audio::AudioAnalysisService::kWaveformColumnsPerSecond));
        QCOMPARE(result.peaks.size(), expected);

        bool hasPeaks = false;
        for (const char value : result.peaks) {
            if (static_cast<quint8>(value) > 0) {
                hasPeaks = true;
                break;
            }
        }
        QVERIFY(hasPeaks);
    }

    // Ten minutes of audio decode to 53 MB of mono float PCM at the analysis
    // rate. Retaining the whole song and copying it would add more than 100 MB;
    // streaming keeps the chroma window, the onset envelope and the peaks, about
    // 13 MB. The bound is generous enough to stay green on a busy runner while
    // still failing if whole-song PCM comes back.
    void longAnalysisKeepsResidentMemoryBounded() {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("ffmpeg unavailable");
        const qint64 before = residentBytes();
        if (before < 0) QSKIP("resident memory is not exposed on this platform");

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.path() + QStringLiteral("/long.wav");
        QCOMPARE(QProcess::execute(QStringLiteral("ffmpeg"), {QStringLiteral("-v"),
                QStringLiteral("error"), QStringLiteral("-f"), QStringLiteral("lavfi"),
                QStringLiteral("-i"), QStringLiteral("sine=frequency=440:duration=600:sample_rate=8000"),
                QStringLiteral("-ac"), QStringLiteral("1"), QStringLiteral("-c:a"),
                QStringLiteral("pcm_s16le"), path}), 0);

        const audio::AnalysisResult result = audio::AudioAnalysisService::analyze(path);
        QVERIFY(result.ok);
        QCOMPARE(qRound(result.duration), 600);
        QVERIFY(result.peaks.size() >= 600
                * audio::AudioAnalysisService::kWaveformColumnsPerSecond);

        const qint64 after = residentBytes();
        QVERIFY(after >= 0);
        const qint64 grown = after - before;
        QVERIFY2(grown < 40LL * 1024 * 1024,
                qPrintable(QStringLiteral("resident memory grew by %1 MB")
                        .arg(grown / (1024 * 1024))));
    }

    void keyIsInCamelotNotation() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.path() + QStringLiteral("/key.wav");
        QVERIFY(writePulseWave(path, 100.0, 3.0));

        const audio::AnalysisResult result = audio::AudioAnalysisService::analyze(path);
        QVERIFY(result.ok);
        QVERIFY(!result.musicalKey.isEmpty());
        QVERIFY(result.musicalKey.endsWith(QStringLiteral("A"))
                || result.musicalKey.endsWith(QStringLiteral("B")));
    }

    void reportsTheFailureOfAnInvalidFile() {
        const audio::AnalysisResult result =
                audio::AudioAnalysisService::analyze(QStringLiteral("/does/not/exist.wav"));
        QVERIFY(!result.ok);
        QVERIFY(!result.error.isEmpty());
    }

    // A tag must not fabricate an estimate for audio that has no pulse at all.
    // The detector's answer must depend on the audio, not on the metadata.
    void taggedSilenceDoesNotFabricateAnEstimate() {
        if (!audio::AudioAnalysisService::ffmpegAvailable()) QSKIP("ffmpeg unavailable");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString wav = dir.filePath("silence.wav");
        const QString flac = dir.filePath("silence.flac");
        QCOMPARE(QProcess::execute("ffmpeg", {"-v", "error", "-y", "-f", "lavfi", "-i",
                "anullsrc=r=44100:cl=mono", "-t", "6", "-c:a", "pcm_s16le", wav}), 0);
        QCOMPARE(QProcess::execute("ffmpeg", {"-v", "error", "-y", "-i", wav,
                "-metadata", "BPM=90", flac}), 0);

        const auto result = audio::AudioAnalysisService::analyze(flac);
        QVERIFY2(result.bpm < 1.0,
                qPrintable(QStringLiteral("estimate fabricated from the tag: %1").arg(result.bpm)));
        QVERIFY(result.beats.isEmpty());
        QCOMPARE(result.taggedBpm, 90.0);
    }

    // A failed "Recalcular" must leave the stored BPM and the stored grid in
    // agreement: the previous analysis stays, only the status changes.
    void failedRecalculationLeavesBpmAndGridConsistent() {
        if (!audio::AudioAnalysisService::ffmpegAvailable()) QSKIP("ffmpeg unavailable");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString wav = dir.filePath("pulse.wav");
        const QString flac = dir.filePath("pulse.flac");
        QVERIFY(writePulseWave(wav, 120.0, 8.0));
        QCOMPARE(QProcess::execute("ffmpeg", {"-v", "error", "-y", "-i", wav,
                "-metadata", "BPM=90", flac}), 0);

        library::DatabaseManager db(dir.filePath("library.db"));
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));
        library::TrackRepository repository(db);
        bool changed = false;
        const qint64 id = repository.importTrack(
                library::AudioImportService::readMetadata(flac), &changed);
        QVERIFY(id > 0 && changed);

        ui::AnalysisController controller(db);
        QSignalSpy finished(&controller, &ui::AnalysisController::finished);
        controller.analyzeAll();
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0 && !controller.running(), 60000);

        const core::Track analyzed = repository.tracksByIds({id}).first();
        QCOMPARE(analyzed.bpm, 90.0);
        QCOMPARE(repository.beats(id).first().tempo, 90.0);

        // Corrupt the audio: the recalculation cannot produce a new estimate.
        QFile broken(flac);
        QVERIFY(broken.open(QIODevice::WriteOnly));
        QCOMPARE(broken.write("not audio"), QByteArray("not audio").size());
        broken.close();

        finished.clear();
        controller.chooseBpm({id}, static_cast<int>(core::BpmSource::Detected));
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0 && !controller.running(), 60000);

        const core::Track failed = repository.tracksByIds({id}).first();
        QCOMPARE(failed.analysisStatus, core::AnalysisStatus::Failed);
        QCOMPARE(failed.bpm, 90.0);
        QCOMPARE(failed.bpmSource, core::BpmSource::Auto);
        QCOMPARE(repository.beats(id).first().tempo, 90.0);
    }

    // A row migrated from the single-column schema has no provenance; the next
    // analysis must restore the tag from the file instead of leaving it lost.
    void reanalysisRestoresTheTagLostByMigration() {
        if (!audio::AudioAnalysisService::ffmpegAvailable()) QSKIP("ffmpeg unavailable");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString wav = dir.filePath("pulse.wav");
        const QString flac = dir.filePath("pulse.flac");
        QVERIFY(writePulseWave(wav, 120.0, 8.0));
        QCOMPARE(QProcess::execute("ffmpeg", {"-v", "error", "-y", "-i", wav,
                "-metadata", "BPM=90", flac}), 0);

        library::DatabaseManager db(dir.filePath("library.db"));
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));
        library::TrackRepository repository(db);
        bool changed = false;
        const qint64 id = repository.importTrack(
                library::AudioImportService::readMetadata(flac), &changed);
        QVERIFY(id > 0);

        // Simulate the migrated row: only the old effective column survives.
        core::Track migrated = repository.tracksByIds({id}).first();
        migrated.bpmTagged = 0.0;
        migrated.bpmDetected = 0.0;
        migrated.bpm = 90.0;
        QVERIFY(repository.updateTrack(migrated));
        QCOMPARE(core::effectiveBpm(repository.tracksByIds({id}).first()), 90.0);

        ui::AnalysisController controller(db);
        QSignalSpy finished(&controller, &ui::AnalysisController::finished);
        controller.analyzeTracks({id});
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0 && !controller.running(), 60000);

        const core::Track restored = repository.tracksByIds({id}).first();
        QCOMPARE(restored.bpmTagged, 90.0);
        QVERIFY(restored.bpmDetected > 0.0);
        QCOMPARE(restored.bpm, 90.0);
        QCOMPARE(repository.beats(id).first().tempo, 90.0);
    }

    // A library-wide re-analysis recomputes the estimates but must respect the
    // source each track was explicitly set to.
    void reanalyzeAllKeepsAnExplicitTaggedChoice() {
        if (!audio::AudioAnalysisService::ffmpegAvailable()) QSKIP("ffmpeg unavailable");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString wav = dir.filePath("pulse.wav");
        const QString flac = dir.filePath("pulse.flac");
        QVERIFY(writePulseWave(wav, 120.0, 8.0));
        QCOMPARE(QProcess::execute("ffmpeg", {"-v", "error", "-y", "-i", wav,
                "-metadata", "BPM=90", flac}), 0);

        library::DatabaseManager db(dir.filePath("library.db"));
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));
        library::TrackRepository repository(db);
        bool changed = false;
        const qint64 id = repository.importTrack(
                library::AudioImportService::readMetadata(flac), &changed);
        QVERIFY(id > 0);

        core::Track chosen = repository.tracksByIds({id}).first();
        chosen.bpmSource = core::BpmSource::Tagged;
        chosen.bpm = core::effectiveBpm(chosen);
        QCOMPARE(chosen.bpm, 90.0);
        QVERIFY(repository.updateTrack(chosen));

        ui::AnalysisController controller(db);
        QSignalSpy finished(&controller, &ui::AnalysisController::finished);
        controller.reanalyzeAll();
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0 && !controller.running(), 60000);

        const core::Track after = repository.tracksByIds({id}).first();
        QCOMPARE(after.bpmSource, core::BpmSource::Tagged);
        QCOMPARE(after.bpm, 90.0);
        QVERIFY(after.bpmDetected > 0.0);
        QCOMPARE(repository.beats(id).first().tempo, 90.0);
    }

    void controllerPersistsResultsFromAWorkerThread() {
        if (!audio::AudioAnalysisService::ffmpegAvailable()) {
            QSKIP("ffmpeg unavailable");
        }
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.path() + QStringLiteral("/pulse.wav");
        QVERIFY(writePulseWave(path, 120.0, 10.0));

        library::DatabaseManager db(dir.path() + QStringLiteral("/library.db"));
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));

        library::TrackRepository repository(db);
        core::Track track;
        track.title = QStringLiteral("Pulse");
        track.filePath = path;
        track.fileHash = QStringLiteral("pulse-hash");
        const qint64 id = repository.insertTrack(track);
        QVERIFY(id > 0);

        ui::AnalysisController controller(db);
        QCOMPARE(controller.pendingCount(), 1);
        QVERIFY(!controller.running());

        QSignalSpy spy(&controller, &ui::AnalysisController::finished);
        controller.analyzeAll();
        QVERIFY(controller.running());
        QTRY_VERIFY_WITH_TIMEOUT(spy.count() > 0, 30000);
        QVERIFY(!controller.running());
        QCOMPARE(controller.pendingCount(), 0);

        const QList<core::Track> tracks = repository.allTracks();
        QCOMPARE(tracks.size(), 1);
        QVERIFY(tracks.first().bpm > 0.0);
        QVERIFY(!tracks.first().musicalKey.isEmpty());
        QCOMPARE(tracks.first().analysisStatus, core::AnalysisStatus::Analyzed);
        QVERIFY(repository.beats(id).size() > 10);
        QCOMPARE(repository.beats(id).first().number, 0);
        QVERIFY(tracks.first().keyConfidence >= 0 && tracks.first().keyConfidence <= 1);
        QVERIFY(!repository.waveform(id, 0).isEmpty());
        // The estimate is stored on its own; with no tag the effective value is
        // that estimate and the source stays automatic.
        QCOMPARE(tracks.first().bpmTagged, 0.0);
        QVERIFY(tracks.first().bpmDetected > 0.0);
        QCOMPARE(tracks.first().bpm, tracks.first().bpmDetected);
        QCOMPARE(tracks.first().bpmSource, core::BpmSource::Auto);
    }
};

QTEST_MAIN(TestAnalysis)
#include "test_analysis.moc"
