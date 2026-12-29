// The data every view, skin and visualization receives once per drawn frame.
// No drawing or audio library is needed to use this file.
#pragma once
#include <cstdint>

namespace av {

constexpr int   kWaveSize  = 2048;             // newest samples per channel
constexpr int   kFftSize   = 4096;
constexpr int   kBinCount  = kFftSize / 2 + 1;
constexpr int   kBandCount = 64;               // log spaced, kBandLowHz..kBandHighHz
constexpr float kBandLowHz = 30.0f, kBandHighHz = 16000.0f;
constexpr float kMinDb     = -120.0f;

struct AnalysisFrame {
    uint64_t index = 0;                // goes up by 1 per analysis
    double   time = 0;                 // seconds since the analyzer started
    float    sampleRate = 48000;
    bool     playing = false;

    // Time domain: raw samples, -1..1, oldest first, newest last.
    float waveL[kWaveSize] = {}, waveR[kWaveSize] = {};

    // Frequency domain, mono mix (L+R)/2. Bin i is centred on i*sampleRate/kFftSize Hz.
    // dBFS: a full-scale sine reads 0 dB. Not smoothed.
    float spectrumDb[kBinCount] = {};

    // Ready-made bars, 0..1 (-70 dB..0 dB), with fast rise and slow fall,
    // plus falling peak caps.
    float bands[kBandCount] = {}, bandPeaks[kBandCount] = {};

    // Levels, 0..1 linear, over the newest 1024 samples.
    float rmsL = 0, rmsR = 0, peakL = 0, peakR = 0;

    // Convenience for visualizations, 0..1.
    float bass = 0, mid = 0, treble = 0;   // <250 Hz, 250-4000 Hz, >4000 Hz
    float beat = 0;                        // jumps to 1 on a bass hit, then decays
};

inline float binHz(const AnalysisFrame& f, int bin) { return bin * f.sampleRate / kFftSize; }

} // namespace av
