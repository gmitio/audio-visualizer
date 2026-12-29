// Plain host window for the analysis views. The skin replaces this file.
#include "analyzer.h"
#include "audio_engine.h"
#include "platform.h"
#include "views.h"
#include "visuals.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <string>

using namespace av;

static const Color kPanel{22, 28, 33, 255}, kButton{42, 52, 60, 255}, kAccent{90, 230, 140, 255};

static bool button(Rectangle r, const char* text, bool lit = false) {
    const bool hot = CheckCollisionPointRec(GetMousePosition(), r);
    DrawRectangleRec(r, hot ? Color{60, 74, 84, 255} : kButton);
    if (lit) DrawRectangleRec({r.x, r.y + r.height - 2, r.width, 2}, kAccent);
    DrawText(text, int(r.x + (r.width - MeasureText(text, 10)) / 2), int(r.y + r.height / 2 - 5), 10, RAYWHITE);
    return hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

// Returns true while dragged, and writes the new 0..1 value.
static bool slider(int id, Rectangle r, float& v) {
    static int active = 0;
    const Vector2 m = GetMousePosition();
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
        CheckCollisionPointRec(m, {r.x - 4, r.y - 6, r.width + 8, r.height + 12})) active = id;
    const bool on = active == id;
    if (on) v = std::clamp((m.x - r.x) / r.width, 0.0f, 1.0f);
    if (on && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) active = 0;
    DrawRectangleRec(r, kButton);
    DrawRectangleRec({r.x, r.y, r.width * v, r.height}, kAccent);
    DrawRectangleRec({r.x + r.width * v - 2, r.y - 4, 4, r.height + 8}, RAYWHITE);
    return on;
}

static const char* clockText(double s) { return TextFormat("%d:%02d", int(s) / 60, int(s) % 60); }

int main(int argc, char** argv) {
    std::string file, shot;
    float tone = 0, shotAfter = 3; double startAt = 0;
    int view = 0;
    bool sweep = false, silent = false, bench = false;
    const auto args = utf8Args(argc, argv);
    for (size_t i = 0; i < args.size(); ++i) {
        auto next = [&] { return i + 1 < args.size() ? args[++i] : std::string("0"); };
        const std::string& a = args[i];
        if (a == "--tone") tone = float(std::atof(next().c_str()));
        else if (a == "--sweep") sweep = true;
        else if (a == "--view") view = std::clamp(std::atoi(next().c_str()), 0, 3);
        else if (a == "--no-sound") silent = true;
        else if (a == "--start") startAt = std::atof(next().c_str());
        else if (a == "--shot") shot = next();
        else if (a == "--after") shotAfter = float(std::atof(next().c_str()));
        else if (a == "--bench") bench = true;
        else if (a.rfind("--", 0) == 0) {
            std::printf("audio-visualizer [file.mp3|file.wav] [--tone HZ] [--sweep] [--start SECONDS]\n"
                        "                 [--view 0-3] [--no-sound] [--shot OUT.png --after SECONDS] [--bench]\n");
            return a == "--help" ? 0 : 2;
        } else file = a;
    }

    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_HIGHDPI | (bench ? 0 : FLAG_VSYNC_HINT));
    InitWindow(1100, 760, "Audio Visualizer");
    if (!IsWindowReady()) { std::fprintf(stderr, "Cannot open a window (OpenGL 3.3 or ES 3.0 is needed)\n"); return 1; }
    SetWindowMinSize(720, 480);
    SetExitKey(KEY_NULL);

    int status = 0;
    {
        AudioEngine audio;
        audio.start(silent);
        std::string note = audio.error();
        double noteUntil = note.empty() ? 0 : 1e9;
        auto say = [&](const std::string& s) { note = s; noteUntil = GetTime() + 6; };
        auto open = [&](const std::string& s) { if (!audio.openFile(s)) say(audio.error()); };

        if (!file.empty()) { open(file); if (startAt > 0) audio.seek(startAt); }
        else if (tone > 0) audio.playTone(tone);
        else if (sweep) audio.playSweep();
        if (tone <= 0) tone = 440;

        Analyzer analyzer;
        SpectrumView spectrum; WaterfallView waterfall; WaveformView waveform;
        auto visuals = makeVisuals();
        std::vector<float> l(kFftSize), r(kFftSize);
        struct Picked { std::string path, problem; };
        std::future<Picked> dialog;
        const double t0 = GetTime();
        double busy = 0, worst = 0; long frames = 0;

        while (!WindowShouldClose()) {
            const auto c0 = std::chrono::steady_clock::now();
            const float dt = std::clamp(GetFrameTime(), 0.0005f, 0.25f);
            const float W = float(GetScreenWidth()), H = float(GetScreenHeight());

            // ---- input ----
            if (IsFileDropped()) {
                FilePathList d = LoadDroppedFiles();
                if (d.count) open(d.paths[0]);
                UnloadDroppedFiles(d);
            }
            if (dialog.valid() && dialog.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                const Picked p = dialog.get();
                if (!p.path.empty()) open(p.path);
                if (!p.problem.empty()) say(p.problem);
            }
            auto pick = [&] {
                if (!dialog.valid())
                    dialog = std::async(std::launch::async, [] { Picked p; p.path = chooseAudioFile(p.problem); return p; });
            };
            auto toggle = [&] { audio.state() == PlayState::Playing ? audio.pause() : audio.play(); };
            auto setTone = [&](float hz) { tone = std::clamp(hz, 20.0f, 20000.0f); audio.playTone(tone); };
            if (IsKeyPressed(KEY_O)) pick();
            if (IsKeyPressed(KEY_SPACE)) toggle();
            if (IsKeyPressed(KEY_S)) audio.stop();
            if (IsKeyPressed(KEY_T)) setTone(tone);
            if (IsKeyPressed(KEY_W)) audio.playSweep();
            const int views = int(visuals.size()) + 1;      // 0 is the analysis screen
            if (IsKeyPressed(KEY_V)) view = (view + 1) % views;
            for (int i = 0; i < views; ++i) if (IsKeyPressed(KEY_ONE + i)) view = i;
            if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();
            const int ud = IsKeyPressed(KEY_UP) - IsKeyPressed(KEY_DOWN);
            const int lr = IsKeyPressed(KEY_RIGHT) - IsKeyPressed(KEY_LEFT);
            if (ud && audio.source() == Source::Tone) setTone(ud > 0 ? tone * 2 : tone / 2);
            else if (ud) audio.setVolume(audio.volume() + 0.05f * ud);
            if (lr && audio.source() == Source::File) audio.seek(audio.position() + 5 * lr);

            // ---- analysis ----
            audio.latest(l.data(), r.data(), kFftSize);
            const AnalysisFrame& f = analyzer.process(l.data(), r.data(), audio.sampleRate(),
                                                      audio.state() == PlayState::Playing, dt);

            // ---- views ----
            const float top = 74, gap = 4, body = H - top - 3 * gap;
            const Rectangle aSpec{gap, top, W - 2 * gap, float(int(body * 0.36f))};
            const Rectangle aFall{gap, aSpec.y + aSpec.height + gap, W - 2 * gap, float(int(body * 0.36f))};
            const Rectangle aWave{gap, aFall.y + aFall.height + gap, W - 2 * gap,
                                  H - gap - (aFall.y + aFall.height + gap)};
            const Rectangle aAll{gap, top, W - 2 * gap, H - top - gap};
            View* visual = view ? visuals[view - 1].get() : nullptr;
            if (visual) visual->update(f, dt, aAll);
            else { spectrum.update(f, dt, aSpec); waveform.update(f, dt, aWave); }
            waterfall.update(f, dt, aFall);                 // keeps its history while hidden

            BeginDrawing();
            ClearBackground(kPanel);
            if (visual) visual->draw(f, aAll);
            else { spectrum.draw(f, aSpec); waterfall.draw(f, aFall); waveform.draw(f, aWave); }

            // ---- controls ----
            const bool isPlaying = audio.state() == PlayState::Playing;
            const Source src = audio.source();
            if (button({8, 8, 60, 26}, "Open")) pick();
            if (button({72, 8, 60, 26}, isPlaying ? "Pause" : "Play")) toggle();
            if (button({136, 8, 60, 26}, "Stop")) audio.stop();
            if (button({214, 8, 60, 26}, "Tone", src == Source::Tone)) setTone(tone);
            if (button({278, 8, 26, 26}, "/2")) setTone(tone / 2);
            if (button({308, 8, 26, 26}, "x2")) setTone(tone * 2);
            if (button({338, 8, 60, 26}, "Sweep", src == Source::Sweep)) audio.playSweep();
            const char* vn = TextFormat("View: %s", visual ? visual->name() : "Analysis");
            if (button({416, 8, 150, 26}, vn)) view = (view + 1) % views;
            float vol = audio.volume();
            DrawText("Volume", int(W) - 176, 16, 10, LIGHTGRAY);
            if (slider(1, {W - 130, 18, 116, 6}, vol)) audio.setVolume(vol);

            const std::string title = src == Source::None ? "Open or drop an MP3 or WAV, or try Tone or Sweep" : audio.title();
            const bool showNote = GetTime() < noteUntil;
            BeginScissorMode(8, 40, int(W * 0.5f) - 16, 28);
            DrawText(showNote ? note.c_str() : title.c_str(), 8, 44, showNote ? 10 : 20, showNote ? ORANGE : RAYWHITE);
            EndScissorMode();
            const float sx = W * 0.5f + 60, sw = W - sx - 60;
            if (src == Source::File) {
                static float drag = -1;
                const double d = audio.duration();
                float at = d > 0 ? float(audio.position() / d) : 0;
                if (drag >= 0) at = drag;
                if (slider(2, {sx, 51, sw, 6}, at) && d > 0) drag = at;
                if (drag >= 0 && !IsMouseButtonDown(MOUSE_BUTTON_LEFT)) { audio.seek(drag * d); drag = -1; }
                DrawText(clockText(drag >= 0 ? drag * d : audio.position()), int(sx) - 44, 49, 10, LIGHTGRAY);
                DrawText(d > 0 ? clockText(d) : "-:--", int(W) - 48, 49, 10, LIGHTGRAY);
            } else if (src != Source::None && isPlaying) {
                DrawText(TextFormat("Signal now: %.1f Hz", audio.testFrequency()), int(sx), 44, 20, kAccent);
            }
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - c0).count();
            if (frames > 10) { busy += ms; worst = std::max(worst, ms); }
            EndDrawing();
            ++frames;

            if ((!shot.empty() || bench) && GetTime() - t0 > shotAfter) {
                if (!shot.empty()) { Image im = LoadImageFromScreen(); ExportImage(im, shot.c_str()); UnloadImage(im); }
                const Peak p = strongestPeak(f);
                std::printf("peak_hz %.2f peak_db %.2f signal_hz %.2f position %.2f duration %.2f fps %.0f cpu_ms_avg %.3f cpu_ms_worst %.3f\n",
                            p.hz, p.db, audio.testFrequency(), audio.position(), audio.duration(),
                            frames / (GetTime() - t0), busy / std::max(1L, frames - 11), worst);
                break;
            }
        }
        if (!file.empty() && audio.source() == Source::None) status = 1;
    }
    CloseWindow();
    return status;
}
