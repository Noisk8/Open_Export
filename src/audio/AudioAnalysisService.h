#pragma once
#include <QAtomicInteger>

#include <QString>

#include "audio/AnalysisResult.h"

namespace opendeck {
namespace audio {

// AudioAnalysisService decodes an audio file and derives the musical data
// that the Pioneer ANLZ files carry: tempo, beat grid, tonalidad and the
// waveform envelope. Bar position is unknown; no downbeat detector is claimed.
//
// The PCM is decoded with the external `ffmpeg` binary (mono, 22050 Hz,
// 32 bit float little endian), so the project does not need the libav
// development headers. All the signal processing is plain C++.
//
// Tempo is seeded by autocorrelation and the untagged grid follows local
// onsets. Tagged grids remain fixed by user choice. Key profiles use chroma
// accumulated across the file. Confidence is a relative margin, not calibrated
// probability. Results need musical review.
class AudioAnalysisService {
  public:
    // Decodes and analyses a file. Never throws; check `ok` and `error`.
    //
    // `useTaggedTempo` chooses which BPM the beat grid is built from: the tag
    // read from the file when it has one, or the detector's estimate. It never
    // changes `AnalysisResult::bpm`, which is always the estimate, so callers
    // can keep the tag and the estimate side by side.
    [[nodiscard]] static AnalysisResult analyze(const QString& filePath, const QAtomicInteger<bool>* cancel = nullptr, bool useTaggedTempo = true);

    // Classifies C..B chroma magnitudes; empty for silence.
    [[nodiscard]] static QString keyFromChroma(const double chroma[12], double* confidence = nullptr);

    // True when an ffmpeg executable is reachable.
    [[nodiscard]] static bool ffmpegAvailable();

    // Sample rate of the internal PCM and the resolution of the waveform.
    static constexpr int kSampleRate = 22050;
    static constexpr int kWaveformColumnsPerSecond = 150;
};

} // namespace audio
} // namespace opendeck
