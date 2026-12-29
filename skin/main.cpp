// The player: audio engine, analyzer and visualizations inside the skin.
#include "analyzer.h"
#include "audio_engine.h"
#include "file_dialog.h"
#include "platform.h"
#include "player_skin.h"
#include "visuals.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

using namespace av;

int main(int argc, char** argv) {
    std::vector<std::string> files;
    std::string shot; float after = 3; int view = 0, scale = 0, finish = 0;
    bool trace = false, silent = false, bench = false, tone = false, sweep = false;
    const auto args = utf8Args(argc, argv);
    for (size_t i = 0; i < args.size(); ++i) {
        auto next = [&] { return i + 1 < args.size() ? args[++i] : std::string("0"); };
        const std::string& a = args[i];
        if (a == "--view") view = std::atoi(next().c_str());
        else if (a == "--scale") scale = std::atoi(next().c_str());
        else if (a == "--finish") finish = std::atoi(next().c_str());
        else if (a == "--tone") tone = true;
        else if (a == "--sweep") sweep = true;
        else if (a == "--no-sound") silent = true;
        else if (a == "--trace") trace = true;
        else if (a == "--shot") shot = next();
        else if (a == "--after") after = float(std::atof(next().c_str()));
        else if (a == "--bench") bench = true;
        else if (a.rfind("--", 0) == 0) {
            std::printf("audio-visualizer [files...] [--view 0-3] [--scale 1-6] [--finish 0-2] [--tone] [--sweep]\n"
                        "                 [--no-sound] [--shot OUT.png --after SECONDS] [--bench]\n");
            return a == "--help" ? 0 : 2;
        } else files.push_back(a);
    }
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(bench ? PlayerSkin::windowFlags() & ~FLAG_VSYNC_HINT : PlayerSkin::windowFlags());
    InitWindow(1200, 556, "Audio Visualizer");
    if (!IsWindowReady()) { std::fprintf(stderr, "Cannot open a window (OpenGL 3.3 or ES 3.0 is needed)\n"); return 1; }
    SetExitKey(KEY_NULL);
    if (!bench) SetTargetFPS(std::max(60, GetMonitorRefreshRate(GetCurrentMonitor())));   // backstop where vsync is ignored
    {
        AudioEngine audio;
        Analyzer analyzer;
        auto visuals = makeVisuals();
        std::vector<View*> list; for (auto& v : visuals) list.push_back(v.get());
        PlayerSkin skin(audio, list);
        skin.setFinish(finish); if (scale) skin.setScale(scale);
        if (!audio.start(silent)) skin.tell(audio.error(), 8);
        if (shot.empty() && !bench) { const std::string s = settingsFolder(); if (!s.empty()) skin.rememberPlaylist(s + "/playlist.m3u8"); }
        if (!files.empty()) skin.addFiles(files, true);
        else if (tone) audio.playTone(440); else if (sweep) audio.playSweep();
        if (view > 0) skin.showVisual(view - 1);
        std::vector<float> l(kFftSize), r(kFftSize);
        double busy = 0, worst = 0; long frames = 0; const double t0 = GetTime();
        while (!WindowShouldClose() && !skin.wantsQuit()) {
            const auto c0 = std::chrono::steady_clock::now();
            const float dt = std::clamp(GetFrameTime(), 0.0005f, 0.25f);
            audio.latest(l.data(), r.data(), kFftSize);
            const AnalysisFrame& f = analyzer.process(l.data(), r.data(), audio.sampleRate(), audio.state() == PlayState::Playing, dt);
            skin.update(f, dt);
            if (trace) { static std::string last; std::string s = skin.status(); if (s != last) { std::printf("%.1f %s\n", audio.position(), s.c_str()); std::fflush(stdout); last = s; } }
            BeginDrawing();
            skin.draw(f);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - c0).count();
            if (frames++ > 10) { busy += ms; worst = std::max(worst, ms); }
            EndDrawing();
            if ((!shot.empty() || bench) && GetTime() - t0 > after) {
                if (!shot.empty()) { Image im = LoadImageFromScreen(); ExportImage(im, shot.c_str()); UnloadImage(im); }
                std::printf("fps %.0f cpu_ms_avg %.3f cpu_ms_worst %.3f position %.2f\n", frames / (GetTime() - t0), busy / std::max(1L, frames - 11), worst, audio.position());
                break;
            }
        }
        // Closing must never hang. If the sound or graphics system does not answer in time, leave anyway.
        std::thread([] { std::this_thread::sleep_for(std::chrono::seconds(2)); std::_Exit(0); }).detach();
        closeAudioFilesDialog();
    }
    CloseWindow();
    std::fflush(stdout);
    std::_Exit(0);   // skips waiting for a thread that may still be reading from the file dialog
}
