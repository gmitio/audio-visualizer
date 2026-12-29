// Turns samples into an AnalysisFrame. No audio device or drawing code.
#pragma once
#include "analysis_frame.h"
#include <complex>
#include <vector>

namespace av {

class Analyzer {
public:
    Analyzer();
    // left/right: the newest kFftSize samples, oldest first.
    // dt: seconds since the previous call.
    const AnalysisFrame& process(const float* left, const float* right,
                                 float sampleRate, bool playing, float dt);
    const AnalysisFrame& frame() const { return f; }

private:
    void fft();
    AnalysisFrame f;
    std::vector<float> window;
    std::vector<std::complex<float>> buf, twiddle;
    std::vector<int> rev;
    float bassAvg = 0, sinceBeat = 1;
};

// Level at any frequency, interpolated between bins.
float dbAt(const AnalysisFrame& f, float hz);

struct Peak { float hz = 0, db = kMinDb; };
// Strongest frequency, resolved finer than one bin.
Peak strongestPeak(const AnalysisFrame& f);

} // namespace av
