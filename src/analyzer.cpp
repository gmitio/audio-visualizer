#include "analyzer.h"
#include <algorithm>
#include <cmath>

namespace av {
namespace {
constexpr double kPi = 3.141592653589793;

float unit(float db) { return std::clamp((db + 70.0f) / 70.0f, 0.0f, 1.0f); }

float follow(float cur, float target, float dt, float rise, float fall) {
    const float tau = target > cur ? rise : fall;
    return cur + (target - cur) * (1.0f - std::exp(-dt / tau));
}
} // namespace

Analyzer::Analyzer() : window(kFftSize), buf(kFftSize), twiddle(kFftSize / 2), rev(kFftSize) {
    for (int i = 0; i < kFftSize; ++i)
        window[i] = float(0.5 - 0.5 * std::cos(2 * kPi * i / kFftSize));   // Hann
    for (int i = 0; i < kFftSize / 2; ++i)
        twiddle[i] = std::polar(1.0f, float(-2 * kPi * i / kFftSize));
    for (int i = 1; i < kFftSize; ++i)
        rev[i] = (rev[i >> 1] >> 1) | ((i & 1) ? kFftSize / 2 : 0);
    std::fill(std::begin(f.spectrumDb), std::end(f.spectrumDb), kMinDb);
}

void Analyzer::fft() {
    for (int i = 0; i < kFftSize; ++i) if (i < rev[i]) std::swap(buf[i], buf[rev[i]]);
    for (int len = 2; len <= kFftSize; len <<= 1) {
        const int half = len / 2, step = kFftSize / len;
        for (int s = 0; s < kFftSize; s += len)
            for (int k = 0; k < half; ++k) {
                const auto a = buf[s + k], w = twiddle[k * step], b = buf[s + k + half];
                const std::complex<float> t(b.real() * w.real() - b.imag() * w.imag(),
                                            b.real() * w.imag() + b.imag() * w.real());
                buf[s + k] = a + t; buf[s + k + half] = a - t;
            }
    }
}

const AnalysisFrame& Analyzer::process(const float* l, const float* r, float rate, bool playing, float dt) {
    f.index++; f.time += dt; f.sampleRate = rate; f.playing = playing;
    std::copy(l + kFftSize - kWaveSize, l + kFftSize, f.waveL);
    std::copy(r + kFftSize - kWaveSize, r + kFftSize, f.waveR);

    double sl = 0, sr = 0; f.peakL = f.peakR = 0;
    for (int i = kWaveSize - 1024; i < kWaveSize; ++i) {
        sl += f.waveL[i] * f.waveL[i]; sr += f.waveR[i] * f.waveR[i];
        f.peakL = std::max(f.peakL, std::fabs(f.waveL[i]));
        f.peakR = std::max(f.peakR, std::fabs(f.waveR[i]));
    }
    f.rmsL = float(std::sqrt(sl / 1024)); f.rmsR = float(std::sqrt(sr / 1024));

    for (int i = 0; i < kFftSize; ++i) buf[i] = {(l[i] + r[i]) * 0.5f * window[i], 0.0f};
    fft();
    // A sine of amplitude A gives |X| = A * sum(window) / 2 = A * N / 4.
    const float norm = 4.0f / kFftSize;
    for (int i = 0; i < kBinCount; ++i)
        f.spectrumDb[i] = std::max(kMinDb, 10.0f * std::log10(std::norm(buf[i]) * norm * norm + 1e-20f));

    const float hzPerBin = rate / kFftSize;
    const float ratio = kBandHighHz / kBandLowHz;
    float sum[3] = {}; int cnt[3] = {};
    for (int b = 0; b < kBandCount; ++b) {
        const float lo = kBandLowHz * std::pow(ratio, float(b) / kBandCount);
        const float hi = kBandLowHz * std::pow(ratio, float(b + 1) / kBandCount);
        const float mid = std::sqrt(lo * hi);
        float db = dbAt(f, mid);
        for (int i = int(std::ceil(lo / hzPerBin)); i <= int(hi / hzPerBin) && i < kBinCount; ++i)
            db = std::max(db, f.spectrumDb[i]);
        const float v = unit(db);
        f.bands[b] = follow(f.bands[b], v, dt, 0.012f, 0.14f);
        f.bandPeaks[b] = std::max(f.bands[b], f.bandPeaks[b] - 0.35f * dt);
        const int g = mid < 250 ? 0 : mid < 4000 ? 1 : 2;
        sum[g] += v; cnt[g]++;
    }
    f.bass   = follow(f.bass,   sum[0] / cnt[0], dt, 0.012f, 0.12f);
    f.mid    = follow(f.mid,    sum[1] / cnt[1], dt, 0.012f, 0.12f);
    f.treble = follow(f.treble, sum[2] / cnt[2], dt, 0.012f, 0.12f);

    // Beat: energy below 150 Hz well above its own recent average.
    float e = 0;
    for (int i = 2; i * hzPerBin < 150; ++i) e += std::pow(10.0f, f.spectrumDb[i] / 10);
    sinceBeat += dt;
    f.beat *= std::exp(-dt / 0.15f);
    if (e > 1e-4f && e > 1.6f * bassAvg && sinceBeat > 0.22f) { f.beat = 1; sinceBeat = 0; }
    bassAvg += (e - bassAvg) * (1 - std::exp(-dt / 0.6f));
    return f;
}

float dbAt(const AnalysisFrame& f, float hz) {
    const float x = std::clamp(hz * kFftSize / f.sampleRate, 0.0f, float(kBinCount - 1));
    const int i = std::min(int(x), kBinCount - 2);
    return f.spectrumDb[i] + (f.spectrumDb[i + 1] - f.spectrumDb[i]) * (x - i);
}

Peak strongestPeak(const AnalysisFrame& f) {
    int m = 1;
    for (int i = 2; i < kBinCount - 1; ++i) if (f.spectrumDb[i] > f.spectrumDb[m]) m = i;
    const float a = f.spectrumDb[m - 1], b = f.spectrumDb[m], c = f.spectrumDb[m + 1];
    const float den = a - 2 * b + c;
    const float d = den < 0 ? std::clamp(0.5f * (a - c) / den, -0.5f, 0.5f) : 0.0f;
    return {(m + d) * f.sampleRate / kFftSize, b - 0.25f * (a - c) * d};
}

} // namespace av
