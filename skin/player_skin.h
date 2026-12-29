// The skinned player window: controls, playlist and pixel-style analysis panels.
// Depends on raylib and the interface headers. Look and layout follow skin-prototype.html.
#pragma once
#include "analysis_frame.h"
#include "audio_engine.h"
#include "raylib.h"
#include "view.h"
#include <atomic>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace av {

class PlayerSkin {
public:
    PlayerSkin(AudioEngine& engine, std::vector<View*> visuals);   // after InitWindow
    ~PlayerSkin();                              // before CloseWindow

    static unsigned windowFlags();              // pass to SetConfigFlags before InitWindow

    void rememberPlaylist(const std::string& file);  // load it now, then save every change to it
    void addFiles(const std::vector<std::string>& paths, bool playFirst);
    void update(const AnalysisFrame& f, float dt);   // input and offscreen drawing, before BeginDrawing
    void draw(const AnalysisFrame& f);               // inside BeginDrawing
    void tell(std::string s, float seconds);         // show a message in the track display
    void showVisual(int i);                          // -1 shows the analysis panels
    std::string status() const;                      // one line for tests
    bool wantsQuit() const { return quit; }

    void setFinish(int i);                      // 0 Amber (default), 1 Gunmetal, 2 Silver
    void setScale(int s);                       // whole-number zoom; 0 picks one for the monitor
    int  finish() const { return finishIdx; }

private:
    enum Panel { Main, List, Spec, Wave, Fall, Visual, PanelCount };
    struct Track { std::string path, name; double length = 0; int kbps = 0, khz = 0, channels = 0; };
    struct Hit { Rectangle r; int id; };

    AudioEngine& audio;
    std::vector<Track> tracks;
    struct Dialog { std::vector<std::string> files; std::atomic<bool> done{false}; };
    std::shared_ptr<Dialog> dialog;                 // shared with its thread, so closing the app never waits for it
    bool dialogPlays = false;

    std::vector<View*> visuals; int visual = 0; bool full = false;
    bool menu = false; int menuAt = 0;              // the visualization dropdown and its highlighted row

    std::string listFile;                           // empty: the playlist is not saved
    bool failed = false;                            // the current track could not be opened

    // view state
    bool open[PanelCount] = {true, true, true, true, true, false}, rolled[PanelCount] = {};
    int  specMode = 0, waveMode = 0, fallMode = 0, finishIdx = 0, scale = 2;
    bool remain = false, shuffle = false, repeat = true, quit = false, dirtyLayout = true;
    int  current = -1, selected = 0, scroll = 0;
    PlayState wanted = PlayState::Stopped;       // what the user asked for, to spot a track ending
    std::string note; float noteTime = 0, marquee = 0, blink = 0, clickTime = 9;
    int  clickRow = -1, clickBar = -1;

    // input
    std::vector<Hit> hits; int hot = 0, grab = 0; bool movingWindow = false; Vector2 moveFrom{};
    float pendingSeek = -1;

    // drawing
    Vector2 origin[PanelCount] = {}; int width = 300, height = 130; float ox = 0, oy = 0;
    RenderTexture2D canvas{}; std::map<int, RenderTexture2D> chrome;
    Texture2D fallTex{}; int fallRow = 0; float fallClock = 0;
    Texture2D barTex[2]{};
    float level[268] = {}, trace[2][268] = {}, peaks[67] = {};

    int  panelHeight(Panel p) const;
    bool shown(Panel p) const { return open[p] && !(open[Visual] && p >= Spec && p != Visual); }   // a visualization takes the whole right side
    void layout();
    void buildChrome(Panel p, int h);
    void rebuildTextures();
    void analyse(const AnalysisFrame& f, float dt);
    void pushFall(const AnalysisFrame& f, float dt);
    void handleInput(float dt);
    void press(int id, bool doubled), drag(int id, float x);
    void say(std::string s);
    bool playTrack(int i);
    void savePlaylist();
    void step(int dir), togglePlay(), playPressed(), stopPressed();
    void openDialog(bool playFirst);
    void hit(float x, float y, float w, float h, int id);
    void button(int x, int y, int w, int h, int id, const char* label, int icon, int lamp);
    void windowButton(int x, int id, bool close);
    void drawMenu();
    void chooseMenu(int row);
    void drawMain(const AnalysisFrame& f), drawList(), drawSpec(float dt), drawWave(), drawFall();
    Rectangle visualArea() const;
    void toggleFull();
    static void probe(Track& t);
};

} // namespace av
