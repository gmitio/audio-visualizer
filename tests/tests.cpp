// Checks the numbers behind the views. Runs without a window or a sound card.
#include "analyzer.h"
#include "audio_engine.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>
#include <vector>
using namespace av;

static int failures = 0;
static void check(bool ok, const char* what, double got, double want) {
    std::printf("%s  %-46s got %10.3f  want %10.3f\n", ok ? "ok  " : "FAIL", what, got, want);
    failures += !ok;
}
static void wait(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

int main(int argc, char** argv) {
    // 1. Pure analysis: frequency and level of a sine.
    for (float rate : {44100.0f, 48000.0f, 96000.0f})
        for (float hz : {50.0f, 440.0f, 1000.0f, 12345.0f}) {
            std::vector<float> s(kFftSize);
            for (int i = 0; i < kFftSize; ++i) s[i] = 0.5f * std::sin(2 * 3.14159265358979 * hz * i / rate);
            Analyzer a;
            const Peak p = strongestPeak(a.process(s.data(), s.data(), rate, true, 0.016f));
            char n[64]; std::snprintf(n, sizeof n, "sine %.0f Hz at %.0f, Hz", hz, rate);
            check(std::fabs(p.hz - hz) < 0.15f * rate / kFftSize, n, p.hz, hz);
            check(std::fabs(p.db + 6.02f) < 0.5f, "  its level, dB", p.db, -6.02);
        }

    // 2. Through the real playback path, on a silent device.
    AudioEngine e; e.start(true);
    Analyzer a; std::vector<float> l(kFftSize), r(kFftSize);
    auto peak = [&] {
        e.latest(l.data(), r.data(), kFftSize);
        return strongestPeak(a.process(l.data(), r.data(), e.sampleRate(), true, 0.016f));
    };
    for (float hz : {110.0f, 440.0f, 5000.0f}) {
        e.playTone(hz); wait(500);
        check(std::fabs(peak().hz - hz) < 2, "engine tone, Hz", peak().hz, hz);
    }
    e.pause(); wait(400);
    check(peak().db < -100, "paused is silent, dB", peak().db, kMinDb);
    const double at = e.position(); wait(100);
    check(e.position() == at, "position holds while paused", e.position(), at);

    // 3. A file, if given: path, tone in it, its length.
    if (argc > 3) {
        const double hz = std::atof(argv[2]), len = std::atof(argv[3]);
        check(e.openFile(argv[1]), "file opens", 1, 1);
        wait(700);
        check(std::fabs(peak().hz - hz) < 2, "file tone, Hz", peak().hz, hz);
        check(std::fabs(e.duration() - len) < 0.1, "file length, s", e.duration(), len);
        e.seek(len - 0.6); wait(200);
        check(std::fabs(e.position() - (len - 0.4)) < 0.15, "seek position, s", e.position(), len - 0.4);
        wait(1000);
        check(e.state() == PlayState::Stopped, "stops at the end", double(e.state()), 0);
        e.play(); wait(300);
        check(e.position() > 0.1 && e.position() < 0.5, "plays again from the start", e.position(), 0.3);
        check(!e.openFile("/nonexistent.mp3") && !e.error().empty(), "bad file reports an error", 1, 1);
    }
    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures != 0;
}
