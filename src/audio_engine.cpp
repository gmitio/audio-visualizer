// Threads:
//   UI      - calls the public methods, hands commands to the feeder.
//   feeder  - decodes or synthesizes into the play ring. Slow disk reads and
//             seeks happen here, so neither the UI nor the sound card waits.
//   device  - callback; copies play ring -> sound card and -> history ring.
#define MA_NO_ENCODING
#define MA_NO_ENGINE
#define MA_NO_NODE_GRAPH
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_GENERATION
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include "audio_engine.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>
#include <vector>

namespace av {
namespace {

constexpr uint64_t kPlayRing = 16384;   // frames, power of two
constexpr uint64_t kHistRing = 65536;   // frames, power of two
constexpr double   kTau = 6.283185307179586;
constexpr float    kTestLevel = 0.5f;   // -6 dBFS

double nowSeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

struct Decoder {
    ma_decoder d{};
    bool ok = false;
    ~Decoder() { if (ok) ma_decoder_uninit(&d); }
};

ma_result openDecoder(Decoder& dec, const std::string& path, ma_uint32 rate) {
    ma_decoder_config c = ma_decoder_config_init(ma_format_f32, 2, rate);
    c.seekPointCount = 2000;   // one scan of an MP3 at open, then seeks are instant
    c.resampling.linear.lpfOrder = MA_MAX_FILTER_ORDER;
#ifdef _WIN32
    int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n : 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &w[0], n);
    ma_result r = ma_decoder_init_file_w(w.c_str(), &c, &dec.d);
#else
    ma_result r = ma_decoder_init_file(path.c_str(), &c, &dec.d);
#endif
    dec.ok = r == MA_SUCCESS;
    return r;
}

struct Signal {
    Source kind = Source::None;
    std::shared_ptr<Decoder> dec;
    float from = 0, to = 0, seconds = 1;

    double sweepHz(double t) const {
        return from * std::pow(double(to) / from, std::fmod(t, seconds) / seconds);
    }
};

} // namespace

struct AudioEngine::Impl {
    ma_context ctx{};
    ma_device  dev{};
    bool ctxOk = false, devOk = false;
    float rate = 48000;

    // Play ring. Counters only ever grow; index = counter & (size-1).
    std::vector<float> ring = std::vector<float>(kPlayRing * 2);
    std::atomic<uint64_t> written{0}, read{0}, flushTo{0};
    std::atomic<bool> playing{false};
    std::atomic<float> volume{0.8f}, balance{0.0f};
    float fade = 0, gainL = 0, gainR = 0;             // device thread only

    // What was sent to the sound card, before volume.
    std::vector<std::atomic<float>> hist = std::vector<std::atomic<float>>(kHistRing * 2);
    std::atomic<uint64_t> histWritten{0}, histBefore{0};
    std::atomic<double> cbTime{0};
    uint64_t shownEnd = 0;                            // UI thread only
    uint64_t deviceLag = 0;

    // Commands, UI -> feeder.
    std::mutex cmdM;
    std::condition_variable cmdCv;
    bool quit = false, haveSignal = false;
    Signal nextSignal;
    double nextSeek = -1;
    uint64_t issued = 0;

    // Where the ring's content sits in the source, feeder -> UI.
    std::mutex mapM;
    uint64_t done = 0, baseFrame = 0, endFrame = 0;
    double baseTime = 0;
    bool eof = false;

    // UI thread only.
    Signal cur;
    std::string title, error;
    double target = 0;
    bool stopped = true;
    double length = 0;

    std::thread feeder;

    static void callback(ma_device* d, void* out, const void*, ma_uint32 n) {
        static_cast<Impl*>(d->pUserData)->render(static_cast<float*>(out), n);
    }

    void render(float* out, uint32_t n) {
        uint64_t r = read.load(std::memory_order_relaxed);
        const uint64_t f = flushTo.load(std::memory_order_acquire);
        if (r < f) r = f;
        const uint64_t w = written.load(std::memory_order_acquire);
        const bool on = playing.load(std::memory_order_relaxed);
        const float v = volume.load(std::memory_order_relaxed), b = balance.load(std::memory_order_relaxed);
        const float wantL = v * std::min(1.0f, 1.0f - b), wantR = v * std::min(1.0f, 1.0f + b);
        const float fadeStep = 1.0f / (0.005f * rate), slew = 1.0f / (0.01f * rate);
        uint64_t h = histWritten.load(std::memory_order_relaxed);
        histBefore.store(h, std::memory_order_relaxed);
        cbTime.store(nowSeconds(), std::memory_order_relaxed);
        for (uint32_t i = 0; i < n; ++i) {
            fade = std::clamp(fade + (on ? fadeStep : -fadeStep), 0.0f, 1.0f);
            float l = 0, rr = 0;
            if (fade > 0 && r < w) {
                const size_t k = (r & (kPlayRing - 1)) * 2;
                l = ring[k] * fade; rr = ring[k + 1] * fade;
                ++r;
            }
            const size_t hk = (h & (kHistRing - 1)) * 2;
            hist[hk].store(l, std::memory_order_relaxed);
            hist[hk + 1].store(rr, std::memory_order_relaxed);
            ++h;
            gainL += std::clamp(wantL - gainL, -slew, slew);
            gainR += std::clamp(wantR - gainR, -slew, slew);
            out[i * 2] = l * gainL; out[i * 2 + 1] = rr * gainR;
        }
        histWritten.store(h, std::memory_order_release);
        read.store(r, std::memory_order_release);
    }

    void feed() {
        Signal sig;
        double t = 0, phase = 0;         // for test signals
        bool eofLocal = true;
        std::vector<float> buf(1024 * 2);
        for (;;) {
            Signal ns; bool gotSignal = false; double sk = -1; uint64_t id = 0;
            {
                std::unique_lock<std::mutex> lk(cmdM);
                auto pending = [&] { return quit || haveSignal || nextSeek >= 0; };
                const uint64_t space = kPlayRing - (written.load() - read.load(std::memory_order_acquire));
                if (eofLocal) cmdCv.wait(lk, pending);
                else if (space < 1024) cmdCv.wait_for(lk, std::chrono::milliseconds(5), pending);
                if (quit) return;
                if (haveSignal) { ns = std::move(nextSignal); nextSignal = {}; gotSignal = true; haveSignal = false; }
                sk = nextSeek; nextSeek = -1; id = issued;
            }
            if (gotSignal) { sig = std::move(ns); t = 0; phase = 0; if (sk < 0) sk = 0; }
            if (sk >= 0) {
                if (sig.dec) ma_decoder_seek_to_pcm_frame(&sig.dec->d, ma_uint64(sk * rate));
                t = sk;
                eofLocal = sig.kind == Source::None;
                std::lock_guard<std::mutex> lk(mapM);
                baseFrame = written.load(); baseTime = sk; eof = false; done = id;
                flushTo.store(baseFrame, std::memory_order_release);
            }
            const uint64_t w = written.load(std::memory_order_relaxed);
            if (eofLocal || kPlayRing - (w - read.load(std::memory_order_acquire)) < 1024) continue;

            ma_uint64 got = 1024;
            if (sig.kind == Source::File) {
                got = 0;
                ma_decoder_read_pcm_frames(&sig.dec->d, buf.data(), 1024, &got);
            } else {
                for (int i = 0; i < 1024; ++i) {
                    const double hz = sig.kind == Source::Tone ? sig.from : sig.sweepHz(t);
                    buf[i * 2] = buf[i * 2 + 1] = kTestLevel * float(std::sin(phase * kTau));
                    phase += hz / rate; phase -= std::floor(phase);
                    t += 1.0 / rate;
                }
            }
            for (uint64_t i = 0; i < got; ++i) {
                const size_t k = ((w + i) & (kPlayRing - 1)) * 2;
                ring[k] = buf[i * 2]; ring[k + 1] = buf[i * 2 + 1];
            }
            written.store(w + got, std::memory_order_release);
            if (got == 0) {
                eofLocal = true;
                std::lock_guard<std::mutex> lk(mapM);
                eof = true; endFrame = w;
            }
        }
    }

    void command(const Signal* s, double seekTo) {
        {
            std::lock_guard<std::mutex> lk(cmdM);
            if (s) { nextSignal = *s; haveSignal = true; }
            nextSeek = seekTo; ++issued;
        }
        target = seekTo;
        cmdCv.notify_one();
    }

    void begin(Signal s, std::string name) {
        cur = std::move(s); title = std::move(name); error.clear();
        length = 0;
        command(&cur, 0);
        stopped = false; playing = true;
    }

    // Rewinds once the last sample has been handed over.
    void checkEnd() {
        if (stopped) return;
        bool over;
        {
            std::lock_guard<std::mutex> lk(mapM);
            over = done == issued && eof && read.load() >= endFrame;
        }
        if (over) { playing = false; stopped = true; command(nullptr, 0); }
    }

    double pos() {
        std::lock_guard<std::mutex> lk(mapM);
        if (done != issued) return target;
        const uint64_t r = std::max(read.load(), baseFrame);
        return baseTime + double(r - baseFrame) / rate;
    }
};

AudioEngine::AudioEngine() : p(new Impl) {}

AudioEngine::~AudioEngine() {
    if (p->feeder.joinable()) {
        { std::lock_guard<std::mutex> lk(p->cmdM); p->quit = true; }
        p->cmdCv.notify_one();
        p->feeder.join();
    }
    if (!p->devOk) return;
    p->playing = false;
    // ma_device_uninit alone does not wake the PulseAudio/PipeWire loop, so it
    // waits forever if the server has stopped asking for sound (for example a
    // suspended output). ma_device_stop does wake it. If the server does not
    // answer at all, give up after a second and let process exit clean up.
    struct Gate { std::mutex m; std::condition_variable cv; bool done = false; };
    auto gate = std::make_shared<Gate>();
    Impl* raw = p.release();          // the closing thread owns it from here
    std::thread([raw, gate] {
        ma_device_stop(&raw->dev);
        ma_device_uninit(&raw->dev);
        if (raw->ctxOk) ma_context_uninit(&raw->ctx);
        delete raw;
        std::lock_guard<std::mutex> lk(gate->m);
        gate->done = true;
        gate->cv.notify_one();
    }).detach();
    std::unique_lock<std::mutex> lk(gate->m);
    gate->cv.wait_for(lk, std::chrono::seconds(1), [&] { return gate->done; });
}

bool AudioEngine::start(bool nullDevice) {
    auto tryOpen = [&](bool silent) {
        ma_backend nb = ma_backend_null;
        ma_result r = ma_context_init(silent ? &nb : nullptr, silent ? 1 : 0, nullptr, &p->ctx);
        if (r != MA_SUCCESS) return r;
        ma_device_config c = ma_device_config_init(ma_device_type_playback);
        c.playback.format = ma_format_f32;
        c.playback.channels = 2;
        c.sampleRate = silent ? 48000 : 0;             // 0: the device's own rate
        c.dataCallback = Impl::callback;
        c.pUserData = p.get();
        r = ma_device_init(&p->ctx, &c, &p->dev);
        if (r != MA_SUCCESS) { ma_context_uninit(&p->ctx); return r; }
        p->ctxOk = p->devOk = true;
        p->rate = float(p->dev.sampleRate);
        const auto& pb = p->dev.playback;
        p->deviceLag = uint64_t(double(pb.internalPeriodSizeInFrames) *
                                (pb.internalPeriods > 1 ? pb.internalPeriods - 1 : 0) *
                                p->rate / pb.internalSampleRate);
        p->deviceLag = std::min<uint64_t>(p->deviceLag, 16384);
        return ma_device_start(&p->dev);
    };
    ma_result r = tryOpen(nullDevice);
    const bool ok = r == MA_SUCCESS;
    if (!ok) {
        if (p->devOk) { ma_device_uninit(&p->dev); ma_context_uninit(&p->ctx); p->devOk = p->ctxOk = false; }
        tryOpen(true);   // keep the views running without sound
        p->error = std::string("No sound device: ") + ma_result_description(r);
    }
    p->feeder = std::thread([this] { p->feed(); });
    return ok;
}

bool AudioEngine::openFile(const std::string& path) {
    const size_t cut = path.find_last_of("/\\");
    const std::string name = cut == std::string::npos ? path : path.substr(cut + 1);
    Signal s;
    s.kind = Source::File;
    s.dec = std::make_shared<Decoder>();
    const ma_result r = openDecoder(*s.dec, path, ma_uint32(p->rate));
    if (r != MA_SUCCESS) {
        p->error = "Cannot play " + name + ": " + ma_result_description(r);
        return false;
    }
    ma_uint64 n = 0;
    ma_decoder_get_length_in_pcm_frames(&s.dec->d, &n);
    p->begin(std::move(s), name);
    p->length = double(n) / p->rate;
    return true;
}

void AudioEngine::playTone(float hz) {
    Signal s; s.kind = Source::Tone;
    s.from = s.to = std::clamp(hz, 1.0f, p->rate * 0.49f);
    char b[64]; std::snprintf(b, sizeof b, "Test tone %.0f Hz", s.from);
    p->begin(s, b);
}

void AudioEngine::playSweep(float from, float to, float seconds) {
    Signal s; s.kind = Source::Sweep;
    s.from = std::max(from, 1.0f); s.to = std::min(to, p->rate * 0.49f); s.seconds = std::max(seconds, 0.1f);
    char b[64]; std::snprintf(b, sizeof b, "Test sweep %.0f Hz to %.0f Hz", s.from, s.to);
    p->begin(s, b);
}

void AudioEngine::play()  { if (p->cur.kind != Source::None) { p->stopped = false; p->playing = true; } }
void AudioEngine::pause() { p->playing = false; }
void AudioEngine::stop()  { p->playing = false; p->stopped = true; p->command(nullptr, 0); }
void AudioEngine::seek(double t) {
    const double d = duration();
    p->command(nullptr, std::max(0.0, d > 0 ? std::min(t, d) : t));
}

Source AudioEngine::source() const { return p->cur.kind; }
PlayState AudioEngine::state() const {
    p->checkEnd();
    return p->stopped ? PlayState::Stopped : p->playing ? PlayState::Playing : PlayState::Paused;
}
double AudioEngine::position() const { p->checkEnd(); return p->pos(); }
double AudioEngine::duration() const { return p->length; }
std::string AudioEngine::title() const { return p->title; }
std::string AudioEngine::error() const { return p->error; }
float AudioEngine::sampleRate() const { return p->rate; }
float AudioEngine::testFrequency() const {
    if (p->cur.kind == Source::Tone) return p->cur.from;
    if (p->cur.kind == Source::Sweep) return float(p->cur.sweepHz(p->pos()));
    return 0;
}
void  AudioEngine::setVolume(float v) { p->volume = std::clamp(v, 0.0f, 1.0f); }
float AudioEngine::volume() const { return p->volume; }
void  AudioEngine::setBalance(float b) { p->balance = std::clamp(b, -1.0f, 1.0f); }
float AudioEngine::balance() const { return p->balance; }

void AudioEngine::latest(float* l, float* r, int n) const {
    // Sound reaches the card in blocks. Move smoothly through the newest block
    // by the clock, and lag by what the card still has queued, so that the
    // picture matches what is heard.
    const uint64_t w = p->histWritten.load(std::memory_order_acquire);
    const uint64_t before = p->histBefore.load(std::memory_order_relaxed);
    const double since = std::max(0.0, nowSeconds() - p->cbTime.load(std::memory_order_relaxed));
    uint64_t end = std::min(w, before + uint64_t(std::min(since, 1.0) * p->rate));
    end = end > p->deviceLag ? end - p->deviceLag : 0;
    end = p->shownEnd = std::max(end, p->shownEnd);
    for (int i = 0; i < n; ++i) {
        const int64_t f = int64_t(end) - n + i;
        const size_t k = size_t(uint64_t(f) & (kHistRing - 1)) * 2;
        l[i] = f < 0 ? 0 : p->hist[k].load(std::memory_order_relaxed);
        r[i] = f < 0 ? 0 : p->hist[k + 1].load(std::memory_order_relaxed);
    }
}

} // namespace av
