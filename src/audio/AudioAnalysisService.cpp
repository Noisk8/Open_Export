#include "audio/AudioAnalysisService.h"
#include "library/AudioImportService.h"
#include "core/ProcessWait.h"

#include <QByteArray>
#include <QProcess>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>
#include <vector>

namespace opendeck {
namespace audio {

namespace {

constexpr int kFftSize = 4096;
constexpr int kOnsetHop = 128; // local alignment at ~5.8 ms
constexpr int kHopSize = 512; // ~23.2 ms at 22050 Hz
constexpr int kChromaHop = kFftSize * 2; // non-overlapping windows keep the FFT cost low

// Krumhansl-Schmuckler key profiles, starting at C.
constexpr double kMajorProfile[12] = {
        6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88};
constexpr double kMinorProfile[12] = {
        6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17};

// Camelot wheel. Index 0 is C, 1 is C#, … 11 is B.
constexpr const char* kMajorCamelot[12] = {
        "8B", "3B", "10B", "5B", "12B", "7B", "2B", "9B", "4B", "11B", "6B", "1B"};
constexpr const char* kMinorCamelot[12] = {
        "5A", "12A", "7A", "2A", "9A", "4A", "11A", "6A", "1A", "8A", "3A", "10A"};

// In-place iterative radix-2 FFT.
void fft(std::vector<std::complex<float>>& data) {
    const int n = static_cast<int>(data.size());
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(data[i], data[j]);
        }
    }
    for (int len = 2; len <= n; len <<= 1) {
        const double angle = -2.0 * M_PI / static_cast<double>(len);
        const std::complex<float> step(static_cast<float>(std::cos(angle)),
                static_cast<float>(std::sin(angle)));
        for (int i = 0; i < n; i += len) {
            std::complex<float> w(1.0F, 0.0F);
            for (int k = 0; k < len / 2; ++k) {
                const std::complex<float> u = data[i + k];
                const std::complex<float> v = data[i + k + len / 2] * w;
                data[i + k] = u + v;
                data[i + k + len / 2] = u - v;
                w *= step;
            }
        }
    }
}

// Accumulate throughout the file with bounded memory, including late sections.
void accumulateChroma(const std::vector<float>& samples, double chroma[12]) {
    std::vector<std::complex<float>> window(kFftSize);
    for (int i = 0; i < kFftSize; ++i) {
        const double hann = 0.5 * (1.0 - std::cos(2.0 * M_PI * i / (kFftSize - 1)));
        window[i] = std::complex<float>(samples[i] * hann, 0);
    }
    fft(window);
    for (int bin = 1; bin < kFftSize / 2; ++bin) {
        const double frequency = double(bin) * AudioAnalysisService::kSampleRate / kFftSize;
        if (frequency < 65 || frequency > 2000) continue;
        const int pitch = int(std::round(69 + 12 * std::log2(frequency / 440))) % 12;
        chroma[pitch] += std::abs(window[bin]);
    }
}

struct DecodedAudio {
    qint64 count = 0;
    std::vector<float> keyWindow;
    double chroma[12] = {};
    std::vector<double> envelope;
    std::vector<double> onsetEnvelope;
    std::vector<float> peaks;
};

DecodedAudio decode(const QString& filePath, QString* error, const QAtomicInteger<bool>* cancel) {
    const QString program =
            QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (program.isEmpty()) {
        *error = QStringLiteral("No se encontró ffmpeg en el PATH");
        return {};
    }

    QProcess process;
    process.start(program,
            {QStringLiteral("-v"), QStringLiteral("error"),
                    QStringLiteral("-nostdin"),
                    QStringLiteral("-i"), filePath,
                    QStringLiteral("-map"), QStringLiteral("0:a:0"),
                    QStringLiteral("-vn"),
                    QStringLiteral("-ac"), QStringLiteral("1"),
                    QStringLiteral("-ar"), QString::number(AudioAnalysisService::kSampleRate),
                    QStringLiteral("-f"), QStringLiteral("f32le"),
                    QStringLiteral("-")});
    DecodedAudio audio;
    QByteArray remainder;
    double energy = 0, previous = 0, onsetEnergy = 0, previousOnset = 0;
    constexpr int rate = AudioAnalysisService::kSampleRate;
    constexpr int columns = AudioAnalysisService::kWaveformColumnsPerSecond;
    const bool ok = waitForProcess(process, 180000, cancel, error, [&](const QByteArray& chunk) {
        QByteArray bytes = remainder;
        bytes.append(chunk);
        const auto aligned = bytes.size() - bytes.size() % sizeof(float);
        for (size_t offset = 0; offset < aligned; offset += sizeof(float)) {
            float sample;
            std::memcpy(&sample, bytes.constData() + offset, sizeof(sample));
            if (audio.count % kChromaHop < kFftSize) {
                audio.keyWindow.push_back(sample);
                if (audio.keyWindow.size() == kFftSize) {
                    accumulateChroma(audio.keyWindow, audio.chroma);
                    audio.keyWindow.clear();
                }
            }
            const size_t column = audio.count * columns / rate;
            if (column == audio.peaks.size()) audio.peaks.push_back(0);
            audio.peaks[column] = std::max(audio.peaks[column], std::abs(sample));
            energy += static_cast<double>(sample) * sample;
            onsetEnergy += static_cast<double>(sample) * sample;
            ++audio.count;
            if (audio.count % kOnsetHop == 0) {
                const double rms = std::sqrt(onsetEnergy / kOnsetHop);
                audio.onsetEnvelope.push_back(std::max(0.0, rms - previousOnset));
                previousOnset = rms;
                onsetEnergy = 0;
            }
            if (audio.count % kHopSize == 0) {
                const double rms = std::sqrt(energy / kHopSize);
                audio.envelope.push_back(std::max(0.0, rms - previous));
                previous = rms;
                energy = 0;
            }
        }
        remainder = bytes.mid(aligned);
    });
    if (!ok) return {};
    if (audio.count < 1024 || !remainder.isEmpty()) {
        *error = QStringLiteral("El PCM decodificado es incompleto o demasiado corto");
        return {};
    }
    return audio;
}

void normalizeEnvelope(std::vector<double>& envelope) {
    // Normalise so that autocorrelations of different tracks are comparable.
    double mean = 0.0;
    for (const double value : envelope) {
        mean += value;
    }
    mean /= std::max<size_t>(1, envelope.size());
    double variance = 0.0;
    for (double& value : envelope) {
        value -= mean;
        variance += value * value;
    }
    const double deviation = std::sqrt(variance / std::max<size_t>(1, envelope.size()));
    if (deviation > 1e-12) {
        for (double& value : envelope) {
            value /= deviation;
        }
    }

}

struct Tempo {
    double bpm = 0.0;         // the value the grid is built from
    double detectedBpm = 0.0; // what the audio actually says, always reported
    int offsetFrames = 0;
};

// Tempo from the autocorrelation of the onset envelope, reinforced with the
// first harmonics so that half/double time is less likely to win.
Tempo detectTempo(const std::vector<double>& envelope, double taggedBpm) {
    Tempo result;
    const double framesPerSecond =
            static_cast<double>(AudioAnalysisService::kSampleRate) / kHopSize;
    const int minLag = static_cast<int>(std::round(framesPerSecond * 60.0 / 200.0));
    const int maxLag = static_cast<int>(std::round(framesPerSecond * 60.0 / 60.0));
    const int size = static_cast<int>(envelope.size());
    if (size < minLag * 2) {
        return result;
    }

    // Short tracks cannot supply four harmonics of the slowest tempo; use as
    // many lags as the signal actually has instead of discarding the track.
    const int maxCorrelation = std::min(maxLag * 4, size - 1);
    std::vector<double> correlation(static_cast<size_t>(maxCorrelation + 1), 0.0);
    for (int lag = 1; lag <= maxCorrelation; ++lag) {
        double sum = 0.0;
        for (int i = 0; i + lag < size; ++i) {
            sum += envelope[static_cast<size_t>(i)] * envelope[static_cast<size_t>(i + lag)];
        }
        correlation[static_cast<size_t>(lag)] = sum / (size - lag);
    }

    double bestLag = minLag;
    double bestScore = -1e30;
    // Fractional periods prevent rounding a 120 BPM beat to 21 or 22 frames.
    for (double lag = minLag; lag <= std::min(maxLag, maxCorrelation); lag += 0.05) {
        double score = 0.0;
        for (int harmonic = 1; harmonic <= 4; ++harmonic) {
            const double position = lag * harmonic;
            const int left = static_cast<int>(position);
            if (left + 1 > maxCorrelation) break;
            const double fraction = position - left;
            score += ((1.0 - fraction) * correlation[left]
                    + fraction * correlation[left + 1]) / harmonic;
        }
        if (score > bestScore) {
            bestScore = score;
            bestLag = lag;
        }
    }
    // A pulse train also correlates at two beats. Prefer the shorter period
    // when onsets support it, including when the half-period spans two bins.
    const double half = bestLag / 2;
    if (half >= minLag && bestScore > 0) {
        const int left = static_cast<int>(half);
        const double peak = correlation[left] + correlation[left + 1];
        const int full = static_cast<int>(std::lround(bestLag));
        if (peak > 0.7 * correlation[full]) bestLag = half;
    }
    const bool tagged = std::isfinite(taggedBpm) && taggedBpm >= 1 && taggedBpm <= 655.35;
    // The estimate is derived from the audio alone: a tag must not change how
    // the detector works, only which tempo the grid is built from.
    if (bestScore <= 0.0) return result;
    // Measure across several beats to reduce frame quantization and grid drift.
    const int intervals = std::min(16, static_cast<int>(size / (2 * bestLag)));
    if (intervals >= 4) {
        const double expected = bestLag * intervals;
        const int radius = static_cast<int>(std::ceil(std::min(bestLag / 4, intervals * 0.5)));
        double strongest = 0;
        for (int lag = std::lround(expected) - radius; lag <= std::lround(expected) + radius; ++lag) {
            double sum = 0;
            for (int i = lag; i < size; ++i) sum += envelope[i] * envelope[i - lag];
            const double score = sum / (size - lag);
            if (score > strongest) {
                strongest = score;
                bestLag = static_cast<double>(lag) / intervals;
            }
        }
    }
    // The estimate is always reported, even when the tag drives the grid: the
    // caller stores both and lets the user choose which one to use.
    const double detected = framesPerSecond * 60.0 / bestLag;
    result.detectedBpm = detected;
    if (tagged) bestLag = framesPerSecond * 60.0 / taggedBpm;
    const double bpm = tagged ? taggedBpm : detected;

    // Find the phase that lines up with the strongest onsets.
    int bestOffset = 0;
    double bestPhase = -1e30;
    for (int offset = 0; offset < bestLag; ++offset) {
        double sum = 0.0;
        for (double beat = offset; std::lround(beat) < size; beat += bestLag) {
            sum += envelope[static_cast<size_t>(std::lround(beat))];
        }
        if (sum > bestPhase) {
            bestPhase = sum;
            bestOffset = offset;
        }
    }

    result.bpm = bpm;
    result.offsetFrames = bestOffset;
    return result;
}

// Builds the beat grid of the whole track from the estimated tempo and phase.
QList<core::Beat> buildBeatGrid(const Tempo& tempo, double duration) {
    QList<core::Beat> beats;
    if (tempo.bpm <= 0.0) {
        return beats;
    }
    const double period = 60.0 / tempo.bpm;
    const double first =
            static_cast<double>(tempo.offsetFrames) * kHopSize / AudioAnalysisService::kSampleRate;
    int index = 0;
    for (double time = first; time <= duration; time += period, ++index) {
        core::Beat beat;
        beat.number = 0; // Beat detected; bar position is unknown.
        beat.time = time;
        beat.tempo = tempo.bpm;
        beats.append(beat);
    }
    return beats;
}

// Follow local onsets rather than extrapolating one global period. The seed
// comes from the opening window, allowing later tempo changes to be followed.
QList<core::Beat> followBeats(const std::vector<double>& envelope,
                            const std::vector<double>& coarse, const Tempo& global,
                            double duration) {
    const double step = double(kOnsetHop) / AudioAnalysisService::kSampleRate;
    const int seedSize = std::min(int(coarse.size()), 8 * AudioAnalysisService::kSampleRate / kHopSize);
    const std::vector<double> opening(coarse.begin(), coarse.begin() + seedSize);
    const auto seed = detectTempo(opening, 0);
    double period = 60 / (seed.bpm > 0 ? seed.bpm : global.bpm);
    if (!std::isfinite(period) || period <= 0) return {};
    double maximum = 0;
    for (double value : envelope) maximum = std::max(maximum, value);
    if (maximum <= 0) return {};
    std::vector<double> onsets;
    for (int i = 0; i < int(envelope.size()); ++i) {
        const double value = envelope[i];
        if (value < maximum * 0.12) continue;
        if (i > 0 && value < envelope[i - 1]) continue;
        if (i + 1 < int(envelope.size()) && value <= envelope[i + 1]) continue;
        onsets.push_back(i * step);
    }
    if (onsets.empty()) return buildBeatGrid(global, duration);
    QList<core::Beat> beats;
    double time = onsets.front();
    size_t cursor = 1;
    while (time <= duration) {
        beats.append({0, time, 60 / period});
        const double expected = time + period;
        while (cursor < onsets.size() && onsets[cursor] < expected - period * 0.30) ++cursor;
        size_t best = onsets.size();
        for (size_t i = cursor; i < onsets.size() && onsets[i] <= expected + period * 0.30; ++i) {
            if (best == onsets.size() || std::abs(onsets[i] - expected) < std::abs(onsets[best] - expected)) best = i;
        }
        double next = expected;
        if (best < onsets.size() && std::abs(onsets[best] - expected) <= period * 0.30) {
            next = onsets[best];
            cursor = best + 1;
            period = std::clamp(0.7 * period + 0.3 * (next - time), 60.0 / 200, 1.0);
        }
        beats.last().tempo = 60 / (next - time);
        time = next;
    }
    if (beats.size() > 1) beats.last().tempo = beats[beats.size() - 2].tempo;
    return beats;
}

// Peak envelope, 150 columns per second, scaled so that the loudest column
// reaches 255. The ANLZ writer resamples it for the previews.
QByteArray buildWaveform(const std::vector<float>& values) {
    QByteArray peaks(values.size(), 0);
    double maximum = 0.0;
    for (const double value : values) {
        maximum = std::max(maximum, value);
    }
    if (maximum < 1e-9) {
        maximum = 1.0;
    }
    for (int i = 0; i < peaks.size(); ++i) {
        peaks[i] = static_cast<char>(static_cast<unsigned char>(
                std::min(255.0, values[static_cast<size_t>(i)] / maximum * 255.0)));
    }
    return peaks;
}

// Pearson correlation between a chromagram and a rotated key profile.
double correlation(const double chroma[12], const double profile[12], int rotation) {
    double sumA = 0.0, sumB = 0.0;
    for (int i = 0; i < 12; ++i) {
        sumA += chroma[i];
        sumB += profile[i];
    }
    const double meanA = sumA / 12.0;
    const double meanB = sumB / 12.0;
    double numerator = 0.0, denomA = 0.0, denomB = 0.0;
    for (int i = 0; i < 12; ++i) {
        const double a = chroma[i] - meanA;
        const double b = profile[(i - rotation + 12) % 12] - meanB;
        numerator += a * b;
        denomA += a * a;
        denomB += b * b;
    }
    if (denomA < 1e-12 || denomB < 1e-12) {
        return 0.0;
    }
    return numerator / std::sqrt(denomA * denomB);
}


} // namespace

QString AudioAnalysisService::keyFromChroma(const double chroma[12], double* confidence) {
    if (confidence) *confidence = 0;
    double total = 0.0;
    for (int i = 0; i < 12; ++i) {
        if (!std::isfinite(chroma[i]) || chroma[i] < 0) return {};
        total += chroma[i];
    }
    if (total < 1e-9) {
        return {};
    }

    int bestRoot = 0;
    bool bestMajor = true;
    double bestScore = -1e30;
    double secondScore = -1e30;
    for (int root = 0; root < 12; ++root) {
        const double majorScore = correlation(chroma, kMajorProfile, root);
        const double minorScore = correlation(chroma, kMinorProfile, root);
        if (majorScore > bestScore) {
            secondScore = bestScore;
            bestScore = majorScore;
            bestRoot = root;
            bestMajor = true;
        } else secondScore = std::max(secondScore, majorScore);
        if (minorScore > bestScore) {
            secondScore = bestScore;
            bestScore = minorScore;
            bestRoot = root;
            bestMajor = false;
        } else secondScore = std::max(secondScore, minorScore);
    }
    // Relative separation of the best two hypotheses; not a probability.
    if (confidence) *confidence = std::clamp((bestScore - secondScore) / 0.25, 0.0, 1.0);
    if (bestScore <= 0) return {};
    return QString::fromLatin1(bestMajor ? kMajorCamelot[bestRoot] : kMinorCamelot[bestRoot]);
}
bool AudioAnalysisService::ffmpegAvailable() {
    return !QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty();
}

AnalysisResult AudioAnalysisService::analyze(const QString& filePath, const QAtomicInteger<bool>* cancel, bool useTaggedTempo) {
    AnalysisResult result;
    QString error;
    auto audio = decode(filePath, &error, cancel);
    if (audio.count == 0) {
        result.error = error;
        return result;
    }

    result.duration = static_cast<double>(audio.count) / kSampleRate;
    normalizeEnvelope(audio.envelope);
    normalizeEnvelope(audio.onsetEnvelope);
    // The tag is read once and reported back, so the caller can keep it even
    // after a migration lost the column: analysis restores it from the file.
    const double taggedBpm =
            library::AudioImportService::readMetadata(filePath, nullptr, false).bpmTagged;
    const Tempo tempo = detectTempo(audio.envelope, useTaggedTempo ? taggedBpm : 0);
    result.bpm = tempo.detectedBpm;
    result.taggedBpm = taggedBpm;
    const bool taggedGrid = useTaggedTempo && std::isfinite(taggedBpm)
            && taggedBpm >= 1 && taggedBpm <= 655.35;
    result.beats = taggedGrid ? buildBeatGrid(tempo, result.duration)
                             : followBeats(audio.onsetEnvelope, audio.envelope, tempo, result.duration);
    result.peaks = buildWaveform(audio.peaks);
    if (cancel && cancel->loadRelaxed()) return result;
    result.musicalKey = keyFromChroma(audio.chroma, &result.keyConfidence);
    result.ok = result.bpm > 0.0 && !result.peaks.isEmpty();
    return result;
}

} // namespace audio
} // namespace opendeck
