#include "player_skin.h"
#include "file_dialog.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>

// raylib's own copy of the pointer lags a frame behind while the window itself moves, so ask GLFW directly.
extern "C" { void* glfwGetCurrentContext(void); void glfwGetCursorPos(void*, double*, double*); void glfwGetWindowPos(void*, int*, int*); }

namespace av {
namespace {
Vector2 pointerOnDesktop() { void* w = glfwGetCurrentContext(); double x, y; int wx, wy; glfwGetCursorPos(w, &x, &y); glfwGetWindowPos(w, &wx, &wy); return {(float)(wx + x), (float)(wy + y)}; }

// ---------- Layout, in 1x pixels ----------
constexpr int W = 300, TITLE = 14, PLOT_X = 24, PLOT_W = 268, FALL_H = 74, ROWS = 10;
constexpr float AXIS_LO = 30, AXIS_HI = 18000, DB_RANGE = 80;
constexpr int PANEL_H[] = {130, 148, 96, 72, 110, 278};
const char* PANEL_NAME[] = {"AUDIO VISUALIZER", "PLAYLIST", "SPECTRUM", "WAVEFORM", "WATERFALL", "VISUALIZATION"};
constexpr Rectangle VIEW[] = {{0, 0, 0, 0}, {8, 19, 284, 106}, {8, 19, 284, 64}, {8, 19, 284, 46}, {8, 19, 284, 78}, {8, 19, 284, 251}};
constexpr int MENU_W = 122, MENU_ROW = 12;
constexpr Rectangle TIME{8, 19, 100, 46}, TRACK{114, 19, 178, 13}, RATE{114, 36, 30, 11}, KHZ{166, 36, 20, 11},
                    VOL{114, 53, 100, 11}, BAL{222, 53, 70, 11}, SEEK{8, 71, 284, 10};

enum Id { None, Prev, Play, Pause, Stop, Next, Eject, Shuffle, Repeat, ToggleBase = 20, Clock = 30, Finish, Volume, Balance,
          Seek, Add, PlaySel, Clear, ViewBase = 40, RollBase = 50, CloseBase = 60, BarBase = 70, MenuBase = 80, RowBase = 100 };
enum Icon { NoIcon, IPrev, IPlay, IPause, IStop, INext, IEject };

// ---------- Finishes ----------
constexpr Color C(unsigned h) { return {(unsigned char)(h >> 16), (unsigned char)(h >> 8), (unsigned char)h, 255}; }
struct Skin { const char* name; Color m1, m2, hi, lo, ink, shade, well, grid, led, dim, accent, note, bars[3], fall[6]; };
const Skin SKINS[] = {
    {"AMBER", C(0x5b534a), C(0x2c2723), C(0xaea291), C(0x110e0c), C(0xf3e7d3), C(0x1b1714), C(0x080401), C(0x241505), C(0xffae1f), C(0x3b2405), C(0xff6a3a), C(0xff6a3a),
     {C(0xa34a00), C(0xffae1f), C(0xfff2bd)}, {C(0x080401), C(0x3d1500), C(0xa34a00), C(0xffae1f), C(0xffe79a), C(0xffffff)}},
    {"GUNMETAL", C(0x666c84), C(0x383d50), C(0xaeb5cf), C(0x171a24), C(0xe4e8f6), C(0x1c1f2b), C(0x040705), C(0x10201a), C(0x2dff74), C(0x0c3519), C(0xffb52e), C(0xffb52e),
     {C(0x0fae3a), C(0xd9e02a), C(0xff3a1c)}, {C(0x040705), C(0x06351f), C(0x12a84a), C(0xe6e53a), C(0xff4a1c), C(0xfff3d8)}},
    {"SILVER", C(0xdde2ea), C(0xa4adbd), C(0xffffff), C(0x4f586a), C(0x1b2333), C(0xf4f7fb), C(0x02070d), C(0x0c2130), C(0x62d6ff), C(0x0a2c3d), C(0xc2410c), C(0xffb27a),
     {C(0x1660d6), C(0x3ecbff), C(0xffffff)}, {C(0x02070d), C(0x0a2a6b), C(0x1660d6), C(0x3ecbff), C(0xc8f3ff), C(0xffffff)}}};
const Color HEAT[] = {C(0x000004), C(0x3b0f70), C(0xb5367a), C(0xfb8861), C(0xfcfdbf)};
const Color GRAY_RAMP[] = {C(0x000000), C(0x555555), C(0xffffff)};
Skin S = SKINS[0];

// ---------- Pixel drawing kit ----------
void box(float x, float y, float w, float h, Color c) { DrawRectangleRec({std::floor(x), std::floor(y), w, h}, c); }
Color mix(Color a, Color b, float t) {
    auto m = [t](int p, int q) { return (unsigned char)std::lround(p + (q - p) * t); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), 255};
}
Color ramp(const Color* s, int n, float t) {
    t = std::clamp(t, 0.f, .9999f) * (n - 1);
    return mix(s[(int)t], s[(int)t + 1], t - (int)t);
}
void edge(float x, float y, float w, float h, Color a, Color b) {
    box(x, y, w, 1, a); box(x, y, 1, h, a); box(x, y + h - 1, w, 1, b); box(x + w - 1, y, 1, h, b);
}
void metal(int x, int y, int w, int h, Color a, Color b) {
    int r = 7;
    for (int j = 0; j < h; j++) { r = (r * 73 + 41) % 101; box(x, y + j, w, 1, mix(mix(a, b, (float)j / h), r % 2 ? S.hi : S.lo, (r % 5) * .012f)); }
}
void plate(int x, int y, int w, int h, bool down) {
    metal(x, y, w, h, down ? S.m2 : mix(S.m1, S.hi, .22f), down ? mix(S.m1, S.m2, .5f) : S.m2);
    edge(x, y, w, h, S.lo, S.lo);
    edge(x + 1, y + 1, w - 2, h - 2, down ? S.lo : S.hi, down ? mix(S.m1, S.hi, .3f) : mix(S.m2, S.lo, .55f));
}
void well(Rectangle r) {
    edge(r.x - 1, r.y - 1, r.width + 2, r.height + 2, mix(S.m2, S.lo, .75f), S.hi);
    box(r.x, r.y, r.width, r.height, S.well); box(r.x, r.y, r.width, 1, BLACK); box(r.x, r.y, 1, r.height, BLACK);
}

// Tiny lettering: five rows per glyph, each a bit mask.
struct Tiny { int w; unsigned char row[5]; };
Tiny tinyGlyph(char ch) {
    static const struct { char c; const char* rows; } G[] = {
        {'A', "25755"}, {'B', "65656"}, {'C', "34443"}, {'D', "65556"}, {'E', "74647"}, {'F', "74644"}, {'G', "34553"}, {'H', "55755"}, {'I', "72227"},
        {'J', "11152"}, {'K', "55655"}, {'L', "44447"}, {'O', "25552"}, {'P', "65644"}, {'Q', "25563"}, {'R', "65655"}, {'S', "34216"}, {'T', "72222"},
        {'U', "55557"}, {'V', "55552"}, {'X', "55255"}, {'Y', "55222"}, {'Z', "71247"}, {'0', "75557"}, {'1', "26227"}, {'2', "71747"}, {'3', "71317"},
        {'4', "55711"}, {'5', "74717"}, {'6', "74757"}, {'7', "71122"}, {'8', "75757"}, {'9', "75717"}, {'-', "00700"}, {'%', "51245"}, {'/', "11244"}, {'+', "02720"}};
    if (ch == 'M') return {5, {17, 27, 21, 17, 17}};
    if (ch == 'W') return {5, {17, 17, 21, 27, 17}};
    if (ch == 'N') return {4, {9, 13, 11, 9, 9}};
    if (ch == '.') return {1, {0, 0, 0, 0, 1}};
    if (ch == ':') return {1, {0, 1, 0, 1, 0}};
    for (auto& g : G) if (g.c == ch) { Tiny t{3, {}}; for (int i = 0; i < 5; i++) t.row[i] = g.rows[i] - '0'; return t; }
    return {2, {}};
}
int tinyW(const char* s) { int n = -1; for (; *s; s++) n += tinyGlyph(*s).w + 1; return n; }
void tiny(const char* s, float x, float y, Color c) {
    for (; *s; s++) { Tiny g = tinyGlyph(*s);
        for (int r = 0; r < 5; r++) for (int i = 0; i < g.w; i++) if (g.row[r] >> (g.w - 1 - i) & 1) box(x + i, y + r, 1, 1, c);
        x += g.w + 1; }
}
// Display lettering: 5x7 dot matrix, five column bytes each, space to Z.
const unsigned char DOT[][5] = {{0,0,0,0,0},{0,0,0x5f,0,0},{0,7,0,7,0},{0x14,0x7f,0x14,0x7f,0x14},{0x24,0x2a,0x7f,0x2a,0x12},{0x23,0x13,8,0x64,0x62},{0x36,0x49,0x56,0x20,0x50},{0,0,7,0,0},{0,0x1c,0x22,0x41,0},{0,0x41,0x22,0x1c,0},{0x2a,0x1c,0x7f,0x1c,0x2a},{8,8,0x3e,8,8},{0,0x50,0x30,0,0},{8,8,8,8,8},{0,0x60,0x60,0,0},{0x20,0x10,8,4,2},
    {0x3e,0x51,0x49,0x45,0x3e},{0,0x42,0x7f,0x40,0},{0x72,0x49,0x49,0x49,0x46},{0x21,0x41,0x49,0x4d,0x33},{0x18,0x14,0x12,0x7f,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3c,0x4a,0x49,0x49,0x31},{0x41,0x21,0x11,9,7},{0x36,0x49,0x49,0x49,0x36},{0x46,0x49,0x49,0x29,0x1e},{0,0x36,0x36,0,0},{0,0x56,0x36,0,0},{8,0x14,0x22,0x41,0},{0x14,0x14,0x14,0x14,0x14},{0,0x41,0x22,0x14,8},{2,1,0x59,9,6},{0x3e,0x41,0x5d,0x59,0x4e},
    {0x7e,0x11,0x11,0x11,0x7e},{0x7f,0x49,0x49,0x49,0x36},{0x3e,0x41,0x41,0x41,0x22},{0x7f,0x41,0x41,0x41,0x3e},{0x7f,0x49,0x49,0x49,0x41},{0x7f,9,9,9,1},{0x3e,0x41,0x41,0x51,0x72},{0x7f,8,8,8,0x7f},{0,0x41,0x7f,0x41,0},{0x20,0x40,0x41,0x3f,1},{0x7f,8,0x14,0x22,0x41},{0x7f,0x40,0x40,0x40,0x40},{0x7f,2,0x1c,2,0x7f},{0x7f,4,8,0x10,0x7f},{0x3e,0x41,0x41,0x41,0x3e},{0x7f,9,9,9,6},{0x3e,0x41,0x51,0x21,0x5e},{0x7f,9,0x19,0x29,0x46},{0x26,0x49,0x49,0x49,0x32},{1,1,0x7f,1,1},{0x3f,0x40,0x40,0x40,0x3f},{0x1f,0x20,0x40,0x20,0x1f},{0x3f,0x40,0x38,0x40,0x3f},{0x63,0x14,8,0x14,0x63},{3,4,0x78,4,3},{0x61,0x51,0x49,0x45,0x43}};
void dots(const std::string& s, float x, float y, Color c, float x0 = -9999, float x1 = 9999) {
    for (char raw : s) {
        if (x >= x1) return;
        int ch = toupper((unsigned char)raw); if (ch == '_') ch = ' '; if (ch < ' ' || ch > 'Z') ch = '?';
        if (x + 5 > x0) for (int i = 0; i < 5; i++) if (x + i >= x0 && x + i < x1) for (int r = 0; r < 7; r++) if (DOT[ch - 32][i] >> r & 1) box(x + i, y + r, 1, 1, c);
        x += 6;
    }
}
int dotsW(const std::string& s) { return (int)s.size() * 6 - 1; }
void digit(char ch, float x, float y) {
    static const Rectangle R[] = {{2, 0, 7, 2}, {9, 1, 2, 8}, {9, 10, 2, 8}, {2, 17, 7, 2}, {0, 10, 2, 8}, {0, 1, 2, 8}, {2, 8, 7, 2}};
    static const int ON[] = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
    int bits = ch == '-' ? 64 : ch >= '0' && ch <= '9' ? ON[ch - '0'] : 0;
    for (int i = 0; i < 7; i++) box(x + R[i].x, y + R[i].y, R[i].width, R[i].height, bits >> i & 1 ? S.led : S.dim);
}
void icon(int k, float x, float y, Color c) {
    if (k == IPrev) { box(x, y, 2, 9, c); for (int i = 0; i < 5; i++) { box(x + 2 + i, y + 4 - i, 1, 1 + 2 * i, c); box(x + 7 + i, y + 4 - i, 1, 1 + 2 * i, c); } }
    if (k == IPlay) for (int i = 0; i < 5; i++) box(x + 2 + i * 2, y + i, 2, 9 - 2 * i, c);
    if (k == IPause) { box(x + 2, y, 3, 9, c); box(x + 7, y, 3, 9, c); }
    if (k == IStop) box(x + 2, y, 9, 9, c);
    if (k == INext) { for (int i = 0; i < 5; i++) { box(x + i, y + i, 1, 9 - 2 * i, c); box(x + 5 + i, y + i, 1, 9 - 2 * i, c); } box(x + 10, y, 2, 9, c); }
    if (k == IEject) { for (int i = 0; i < 5; i++) box(x + 5 - i, y + i, 2 + 2 * i, 1, c); box(x + 1, y + 7, 10, 2, c); }
}
void thumb(float x, float y, int w, int h, bool down) {
    int X = (int)std::lround(x); plate(X, y, w, h, down);
    box(X + w / 2 - 1, y + 3, 1, h - 6, S.lo); box(X + w / 2, y + 3, 1, h - 6, S.hi);
}
std::string mmss(double t) { char b[32]; int s = std::max(0, (int)t); snprintf(b, sizeof b, "%02d:%02d", s / 60, s % 60); return b; }
float freqAt(float u) { return AXIS_LO * std::pow(AXIS_HI / AXIS_LO, u); }
float posOf(float f) { return std::log(f / AXIS_LO) / std::log(AXIS_HI / AXIS_LO); }
Color label() { return mix(S.dim, S.led, .7f); }

} // namespace

// ---------- Life cycle ----------
unsigned PlayerSkin::windowFlags() { return FLAG_WINDOW_UNDECORATED | FLAG_WINDOW_TRANSPARENT | FLAG_VSYNC_HINT; }

PlayerSkin::PlayerSkin(AudioEngine& e, std::vector<View*> v) : audio(e), visuals(std::move(v)) {
    Image im = GenImageColor(PLOT_W, FALL_H, S.well);
    fallTex = LoadTextureFromImage(im); UnloadImage(im);
    setFinish(0); setScale(0); layout();
}
PlayerSkin::~PlayerSkin() {
    for (auto& c : chrome) UnloadRenderTexture(c.second);
    UnloadRenderTexture(canvas); UnloadTexture(fallTex);
    for (auto& t : barTex) UnloadTexture(t);
}
void PlayerSkin::setFinish(int i) { finishIdx = (i % 3 + 3) % 3; S = SKINS[finishIdx]; rebuildTextures(); }
void PlayerSkin::setScale(int s) {
    if (s <= 0) { int m = GetCurrentMonitor();
        s = std::min({4, (int)(GetMonitorWidth(m) * .92f / (2 * W)), (int)(GetMonitorHeight(m) * .9f / 278)}); }
    scale = std::clamp(s, 1, 6); dirtyLayout = true;
}
void PlayerSkin::rebuildTextures() {
    for (auto& c : chrome) UnloadRenderTexture(c.second);
    chrome.clear();
    for (int k = 0; k < 2; k++) {                       // one column per bar style, so a bar is a single quad
        if (barTex[k].id) UnloadTexture(barTex[k]);
        Image im = GenImageColor(1, 60, BLANK);
        for (int j = 0; j < 60; j++) if (!k || j % 3 < 2) ImageDrawPixel(&im, 0, 59 - j, ramp(S.bars, 3, (k ? j - j % 3 : j) / 60.f));
        barTex[k] = LoadTextureFromImage(im); UnloadImage(im);
    }
}
int PlayerSkin::panelHeight(Panel p) const { return rolled[p] ? TITLE : PANEL_H[p]; }
void PlayerSkin::layout() {
    bool two = open[Spec] || open[Wave] || open[Fall] || open[Visual];
    int y[2] = {0, 0};
    for (Panel p : {Main, List, Spec, Wave, Fall, Visual}) if (shown(p)) { int c = p >= Spec; origin[p] = {(float)c * W, (float)y[c]}; y[c] += panelHeight(p); }
    int w = two ? 2 * W : W, h = std::max(y[0], y[1]);
    if (!canvas.id || w != width || h != height) {
        if (canvas.id) UnloadRenderTexture(canvas);
        canvas = LoadRenderTexture(w, h); SetTextureFilter(canvas.texture, TEXTURE_FILTER_POINT);
    }
    width = w; height = h; if (!full) SetWindowSize(w * scale, h * scale); dirtyLayout = false;
}
void PlayerSkin::say(std::string s) { tell(std::move(s), 1.6f); }
void PlayerSkin::tell(std::string s, float seconds) { note = std::move(s); noteTime = seconds; }
void PlayerSkin::showVisual(int i) {
    bool on = i >= 0 && !visuals.empty();
    if (on) { visual = i % (int)visuals.size(); say(visuals[visual]->name()); }
    if (full && !on) toggleFull();
    if (open[Visual] != on) { open[Visual] = on; dirtyLayout = true; }
}
void PlayerSkin::toggleFull() {
    if (visuals.empty()) return;
    full = !full; if (full) open[Visual] = true;
    ToggleBorderlessWindowed(); dirtyLayout = true;
    if (!full) SetWindowState(FLAG_WINDOW_UNDECORATED);   // raylib puts the frame back on the way out
}
Rectangle PlayerSkin::visualArea() const {
    if (full) return {0, 0, (float)GetScreenWidth(), (float)GetScreenHeight()};
    Rectangle v = VIEW[Visual]; Vector2 o = origin[Visual];
    return {(o.x + v.x) * scale, (o.y + v.y) * scale, v.width * scale, v.height * scale};
}
// Facts the track display shows about the file itself. Playback does not use them.
void PlayerSkin::probe(Track& t) {
    FILE* f = fopenUtf8(t.path); if (!f) return;
    unsigned char b[65536]; size_t n = fread(b, 1, sizeof b, f), i = 0;
    auto le = [&](size_t k) { return b[k] | b[k + 1] << 8 | b[k + 2] << 16 | (unsigned)b[k + 3] << 24; };
    if (n > 44 && !memcmp(b, "RIFF", 4)) {
        for (i = 12; i + 24 < n; i += 8 + (size_t)le(i + 4) + (le(i + 4) & 1)) if (!memcmp(b + i, "fmt ", 4)) { t.channels = b[i + 10]; t.khz = (int)le(i + 12) / 1000; t.kbps = (int)le(i + 16) * 8 / 1000; break; }
    } else if (n > 22 && !memcmp(b, "fLaC", 4)) {
        t.khz = (b[18] << 12 | b[19] << 4 | b[20] >> 4) / 1000; t.channels = (b[20] >> 1 & 7) + 1;
    } else {
        if (n > 10 && !memcmp(b, "ID3", 3)) {                                    // skip tags and cover art
            long skip = 10 + (b[6] << 21 | b[7] << 14 | b[8] << 7 | b[9]); fseek(f, skip, SEEK_SET); n = fread(b, 1, sizeof b, f);
        }
        static const int R[] = {44100, 48000, 32000};
        for (i = 0; i + 4 < n; i++) {
            int ver = b[i + 1] >> 3 & 3, layer = b[i + 1] >> 1 & 3, rate = b[i + 2] >> 2 & 3, br = b[i + 2] >> 4;
            if (b[i] == 0xff && b[i + 1] >> 5 == 7 && ver != 1 && layer == 1 && rate != 3 && br && br != 15) { t.khz = R[rate] / (ver == 3 ? 1 : ver == 2 ? 2 : 4) / 1000; t.channels = b[i + 3] >> 6 == 3 ? 1 : 2; break; }
        }
    }
    fclose(f);
}

// ---------- Playlist and transport ----------
// The saved playlist is a normal M3U8 file, so other players can open it too.
void PlayerSkin::rememberPlaylist(const std::string& file) {
    namespace fs = std::filesystem;
    listFile = file;
    std::ifstream in(fs::u8path(file), std::ios::binary);
    int at = 0; double length = 0;
    for (std::string s; std::getline(in, s);) {         // files are not opened here, so a missing drive or a long list costs nothing
        if (!s.empty() && s.back() == '\r') s.pop_back();
        if (s.rfind("#EXTINF:", 0) == 0) length = std::max(0.0, std::atof(s.c_str() + 8));
        else if (s.rfind("#CURRENT:", 0) == 0) at = std::atoi(s.c_str() + 9) - 1;
        else if (!s.empty() && s[0] != '#') { Track t; t.path = s; t.name = GetFileNameWithoutExt(s.c_str()); t.length = length; tracks.push_back(std::move(t)); length = 0; }
    }
    selected = std::clamp(at, 0, std::max(0, (int)tracks.size() - 1));
    scroll = std::max(0, selected - ROWS + 1);
}
void PlayerSkin::savePlaylist() {
    if (listFile.empty()) return;
    namespace fs = std::filesystem;
    std::error_code ec; const fs::path to = fs::u8path(listFile), tmp = fs::u8path(listFile + ".tmp");
    fs::create_directories(to.parent_path(), ec);
    bool ok;
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << "#EXTM3U\n#CURRENT:" << (current >= 0 ? current : selected) + 1 << "\n";
        for (auto& t : tracks) if (t.path.find('\n') == std::string::npos) out << "#EXTINF:" << (t.length > 0 ? (int)std::lround(t.length) : -1) << "," << t.name << "\n" << t.path << "\n";
        out.close(); ok = out.good();
    }
    if (ok) { fs::rename(tmp, to, ec); ok = !ec; }      // swapped in whole, so a crash never leaves half a list
    if (!ok) say("Could not save playlist");
}
void PlayerSkin::addFiles(const std::vector<std::string>& paths, bool playFirst) {
    int added = 0, go = -1;
    for (auto& raw : paths) {
        if (raw == "!none") { say("Drop files on the player"); return; }
        if (!IsFileExtension(raw.c_str(), ".mp3;.wav;.flac")) continue;
        std::error_code ec; std::string p = std::filesystem::absolute(std::filesystem::u8path(raw), ec).lexically_normal().u8string(); if (ec) p = raw;
        if (playFirst) {                                // opening a track that is already listed plays it, not a second copy
            auto it = std::find_if(tracks.begin(), tracks.end(), [&](const Track& t) { return t.path == p; });
            if (it != tracks.end()) { if (go < 0) go = int(it - tracks.begin()); continue; }
        }
        Track t; t.path = p; t.name = GetFileNameWithoutExt(p.c_str()); if (go < 0) go = (int)tracks.size();
        tracks.push_back(std::move(t)); added++;
    }
    if (go < 0) { if (!paths.empty()) say("Only MP3, WAV and FLAC files"); return; }
    if (playFirst) playTrack(go); else { say("Added " + std::to_string(added) + (added == 1 ? " track" : " tracks")); savePlaylist(); }
}
bool PlayerSkin::playTrack(int i) {
    if (tracks.empty()) return false;
    current = selected = std::clamp(i, 0, (int)tracks.size() - 1); marquee = 0;
    scroll = std::clamp(scroll, std::max(0, current - ROWS + 1), current);
    Track& t = tracks[current];
    failed = !audio.openFile(t.path);
    if (failed) { audio.stop(); wanted = PlayState::Stopped; say("Cannot open this file"); savePlaylist(); return false; }
    if (!t.khz) probe(t);
    t.length = audio.duration();
    if (t.length > 0 && !t.kbps) {
        std::error_code ec; auto bytes = std::filesystem::file_size(std::filesystem::u8path(t.path), ec);
        t.kbps = ec ? 0 : (int)std::lround(bytes * 8.0 / t.length / 1000);
        for (int k : {64, 96, 128, 160, 192, 224, 256, 320}) if (std::abs(t.kbps - k) <= k / 50) t.kbps = k;   // tags add a little
    }
    wanted = PlayState::Playing; savePlaylist();
    return true;
}
void PlayerSkin::step(int dir) {
    int n = (int)tracks.size(); if (!n) return;
    if (dir < 0 && audio.position() > 3) { audio.seek(0); return; }
    int from = current < 0 ? (dir > 0 ? selected - 1 : selected + 1) : current;
    int to = shuffle && dir > 0 && n > 1 ? (from + GetRandomValue(1, n - 1)) % n : (from + dir + n) % n;
    bool run = wanted == PlayState::Playing;
    for (int tries = 0; tries < n && !playTrack(to); tries++) to = (to + dir + n) % n;   // skip files that are gone
    if (!run) { audio.stop(); wanted = PlayState::Stopped; }
}
void PlayerSkin::playPressed() {
    if (current < 0 && audio.source() == Source::None) { if (tracks.empty()) openDialog(true); else playTrack(selected); return; }
    if (failed) { playTrack(current); return; }
    audio.play(); wanted = PlayState::Playing;
}
void PlayerSkin::togglePlay() {
    if (wanted == PlayState::Playing) { audio.pause(); wanted = PlayState::Paused; }
    else if (wanted == PlayState::Paused) { audio.play(); wanted = PlayState::Playing; }
}
void PlayerSkin::stopPressed() { audio.stop(); wanted = PlayState::Stopped; }
void PlayerSkin::openDialog(bool playFirst) {
    if (dialog) return;                         // one at a time; the player keeps running
    dialogPlays = playFirst; dialog = std::make_shared<Dialog>();
    std::thread([d = dialog] { d->files = openAudioFilesDialog(); d->done = true; }).detach();
}

std::string PlayerSkin::status() const {
    static const char* st[] = {"stopped", "playing", "paused"};
    return TextFormat("%s/%s track %d/%d sel %d vol %.2f bal %.2f shuffle %d repeat %d remain %d finish %d modes %d%d%d shown %d%d%d%d%d rolled %d%d visual %d menu %d/%d scale %d size %dx%d note %s",
        st[(int)wanted], st[(int)audio.state()], current + 1, (int)tracks.size(), selected + 1, audio.volume(), audio.balance(), shuffle, repeat, remain, finishIdx, specMode, waveMode, fallMode,
        shown(List), shown(Spec), shown(Wave), shown(Fall), shown(Visual), rolled[Main], rolled[Wave], visual, menu, menuAt, scale, width, height, noteTime > 0 ? note.c_str() : "-");
}

// ---------- Input ----------
void PlayerSkin::hit(float x, float y, float w, float h, int id) { hits.push_back({{ox + x, oy + y, w, h}, id}); }
void PlayerSkin::press(int id, bool dbl) {
    auto onOff = [](bool b) { return b ? ": on" : ": off"; };
    switch (id) {
    case Prev: step(-1); break;
    case Play: playPressed(); break;
    case Pause: togglePlay(); break;
    case Stop: stopPressed(); break;
    case Next: step(1); break;
    case Eject: openDialog(true); break;
    case Add: openDialog(false); break;
    case PlaySel: if (tracks.empty()) openDialog(true); else playTrack(selected); break;
    case Clear: tracks.clear(); current = -1; selected = scroll = 0; failed = false; savePlaylist(); break;   // what is playing keeps playing
    case Shuffle: shuffle = !shuffle; say(std::string("Shuffle") + onOff(shuffle)); break;
    case Repeat: repeat = !repeat; say(std::string("Repeat") + onOff(repeat)); break;
    case Clock: remain = !remain; say(remain ? "Time remaining" : "Time elapsed"); break;
    case Finish: setFinish(finishIdx + 1); say(std::string("Finish: ") + S.name); break;
    case ViewBase + Spec: specMode = (specMode + 1) % 3; say(std::string("Spectrum: ") + (const char*[]){"solid bars", "LED bars", "line"}[specMode]); break;
    case ViewBase + Wave: waveMode = (waveMode + 1) % 3; say(std::string("Waveform: ") + (const char*[]){"line", "dots", "filled"}[waveMode]); break;
    case ViewBase + Fall: fallMode = (fallMode + 1) % 3; say(std::string("Waterfall: ") + (const char*[]){"skin colors", "heat", "gray"}[fallMode]); break;
    case ViewBase + Visual: if (dbl) toggleFull(); break;
    case CloseBase + Main: quit = true; break;
    default:
        if (id == ToggleBase + Visual) { menu = !visuals.empty(); menuAt = open[Visual] ? visual + 1 : 0; }
        else if (id >= MenuBase && id < MenuBase + 20) chooseMenu(id - MenuBase);
        else if (id > ToggleBase && id < ToggleBase + PanelCount) {
            int p = id - ToggleBase;                    // asking for a view while a visualization covers it brings it back
            if (p >= Spec && open[Visual]) { open[Visual] = false; open[p] = true; } else open[p] ^= true;
            dirtyLayout = true;
        }
        else if (id >= RollBase && id < RollBase + PanelCount) { rolled[id - RollBase] ^= true; dirtyLayout = true; }
        else if (id > CloseBase && id < CloseBase + PanelCount) { open[id - CloseBase] = false; dirtyLayout = true; }
        else if (id >= BarBase && id < BarBase + PanelCount && dbl) { rolled[id - BarBase] ^= true; dirtyLayout = true; }
        else if (id >= RowBase) { selected = id - RowBase; if (dbl) playTrack(selected); }
    }
}
void PlayerSkin::drag(int id, float x) {
    if (id == Volume) { audio.setVolume(std::clamp((x - VOL.x - 7) / (VOL.width - 14), 0.f, 1.f)); say(TextFormat("Volume: %d%%", (int)std::lround(audio.volume() * 100))); }
    if (id == Balance) {
        float b = std::clamp((x - BAL.x - BAL.width / 2) / ((BAL.width - 14) / 2), -1.f, 1.f); if (std::fabs(b) < .1f) b = 0;
        audio.setBalance(b); say(b ? TextFormat("Balance: %d%% %s", (int)std::lround(std::fabs(b) * 100), b < 0 ? "left" : "right") : "Balance: center");
    }
    if (id == Seek && audio.duration() > 0) {           // seek on release, so dragging does not stutter
        pendingSeek = std::clamp((x - SEEK.x - 12) / (SEEK.width - 24), 0.f, 1.f) * std::max(0.0, audio.duration() - .2);
        say("Seek: " + mmss(pendingSeek) + " / " + mmss(audio.duration()));
    }
}
void PlayerSkin::handleInput(float dt) {
    clickTime += dt;
    Vector2 m = GetMousePosition(); m.x /= scale; m.y /= scale;
    int over = None; for (auto& h : hits) if (CheckCollisionPointRec(m, h.r)) over = h.id;
    if (full) over = ViewBase + Visual;
    if (menu) {                                         // while it is open, everything else waits
        if (over >= MenuBase && over < MenuBase + 20) { if (GetMouseDelta().x || GetMouseDelta().y || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) menuAt = over - MenuBase; }
        else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { menu = false; return; }
        else if (grab != ToggleBase + Visual) over = None;
    }
    bool slider = grab == Volume || grab == Balance || grab == Seek;
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        grab = over; slider = grab == Volume || grab == Balance || grab == Seek;
        movingWindow = grab >= BarBase && grab < BarBase + PanelCount; Vector2 g = pointerOnDesktop(), p = GetWindowPosition(); moveFrom = {g.x - p.x, g.y - p.y};
    }
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && grab) {
        if (slider) drag(grab, m.x);
        if (movingWindow) { Vector2 g = pointerOnDesktop(), p = GetWindowPosition(); int x = (int)(g.x - moveFrom.x), y = (int)(g.y - moveFrom.y);
            if (x != (int)p.x || y != (int)p.y) SetWindowPosition(x, y); }
    }
    hot = grab && (over == grab || slider) ? grab : None;
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && grab) {
        if (grab == Seek && pendingSeek >= 0) { audio.seek(pendingSeek); if (wanted == PlayState::Stopped) { audio.play(); wanted = PlayState::Playing; } }
        else if (over == grab && !slider) { bool dbl = clickRow == grab && clickTime < .4f; clickRow = dbl ? None : grab; clickTime = 0; press(grab, dbl); }
        pendingSeek = -1; grab = hot = None; movingWindow = false;
    }
    SetMouseCursor(over && !(over >= BarBase && over < BarBase + PanelCount) ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_DEFAULT);
    float wheel = GetMouseWheelMove();
    auto volume = [&](float d) { audio.setVolume(std::clamp(audio.volume() + d, 0.f, 1.f)); say(TextFormat("Volume: %d%%", (int)std::lround(audio.volume() * 100))); };
    if (wheel) { if (over >= RowBase || over == ViewBase + List) scroll = std::clamp(scroll - (int)std::copysign(3, wheel), 0, std::max(0, (int)tracks.size() - ROWS)); else volume(wheel > 0 ? .04f : -.04f); }

    std::vector<int> pressed; for (int k; (k = GetKeyPressed());) pressed.push_back(k);   // the queue also has taps shorter than a frame
    auto tap = [&](int k) { return std::find(pressed.begin(), pressed.end(), k) != pressed.end(); };
    auto key = [&](int k) { return tap(k) || IsKeyPressedRepeat(k); };
    auto jump = [&](double d) { if (audio.duration() > 0) audio.seek(std::clamp(audio.position() + d, 0.0, std::max(0.0, audio.duration() - .2))); };
    if (menu) {
        int n = (int)visuals.size() + 1;
        if (key(KEY_DOWN)) menuAt = (menuAt + 1) % n;
        if (key(KEY_UP)) menuAt = (menuAt + n - 1) % n;
        if (tap(KEY_ENTER) || tap(KEY_KP_ENTER)) chooseMenu(menuAt);
        if (tap(KEY_ESCAPE)) menu = false;
        return;
    }
    if (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) { if (tap(KEY_D)) { setScale(scale >= 3 ? 1 : scale + 1); say(TextFormat("Size: %dX", scale)); } }
    else {
        if (tap(KEY_F11) || (full && tap(KEY_ESCAPE))) toggleFull();
        if (tap(KEY_M) && !full && !rolled[Main]) { menu = true; menuAt = open[Visual] ? visual + 1 : 0; }
        if (tap(KEY_ONE)) showVisual(-1);
        for (int i = 0; i < (int)visuals.size() && i < 8; i++) if (tap(KEY_TWO + i)) showVisual(i);
        if (tap(KEY_O)) openDialog(true);
        if (tap(KEY_T)) { audio.playTone(440); current = -1; failed = false; wanted = PlayState::Playing; }
        if (tap(KEY_W)) { audio.playSweep(); current = -1; failed = false; wanted = PlayState::Playing; }
        if (tap(KEY_Z)) step(-1);
        if (tap(KEY_X)) playPressed();
        if (tap(KEY_C)) togglePlay();
        if (tap(KEY_V)) stopPressed();
        if (tap(KEY_B)) step(1);
        if (tap(KEY_SPACE)) { if (wanted == PlayState::Stopped) playPressed(); else togglePlay(); }
        if (key(KEY_UP)) volume(.04f);
        if (key(KEY_DOWN)) volume(-.04f);
        if (key(KEY_LEFT)) jump(-5);
        if (key(KEY_RIGHT)) jump(5);
    }
}

// ---------- Analysis to pixels ----------
void PlayerSkin::analyse(const AnalysisFrame& f, float dt) {
    static float lo[PLOT_W], hi[PLOT_W]; static bool ready = false;
    if (!ready) { for (int i = 0; i < PLOT_W; i++) { lo[i] = freqAt((float)i / PLOT_W); hi[i] = freqAt((i + 1.f) / PLOT_W); } ready = true; }
    float perHz = kFftSize / f.sampleRate;
    for (int i = 0; i < PLOT_W; i++) {
        float a = lo[i] * perHz, b = hi[i] * perHz, db = kMinDb;
        if (a < kBinCount - 1) {
            int k = (int)a; db = f.spectrumDb[k] + (f.spectrumDb[k + 1] - f.spectrumDb[k]) * (a - k);
            for (int n = k + 1; n <= b && n < kBinCount; n++) db = std::max(db, f.spectrumDb[n]);
        }
        float v = f.playing ? std::clamp((db + DB_RANGE) / DB_RANGE, 0.f, 1.f) : 0;
        level[i] = v > level[i] ? level[i] + (v - level[i]) * .7f : std::max(v, level[i] - dt * 1.6f);
    }
    // Four samples per pixel, started at an upward zero crossing so steady tones stand still.
    constexpr int N = PLOT_W * 4;
    auto s = [&](int i) { return (f.waveL[i] + f.waveR[i]) * .5f; };
    int at = kWaveSize - N;
    for (int i = at; i > 0; i--) if (s(i - 1) < 0 && s(i) >= 0) { at = i; break; }
    for (int i = 0; i < PLOT_W; i++) {
        float mn = 1, mx = -1; for (int k = 0; k < 4; k++) { float v = f.playing ? s(at + i * 4 + k) : 0; mn = std::min(mn, v); mx = std::max(mx, v); }
        trace[0][i] = std::clamp(mn, -1.f, 1.f); trace[1][i] = std::clamp(mx, -1.f, 1.f);
    }
}
void PlayerSkin::pushFall(const AnalysisFrame& f, float dt) {
    if (wanted == PlayState::Paused) return;            // a paused waterfall holds still
    fallClock += dt; if (fallClock < .033f) return;
    fallClock = std::min(fallClock - .033f, .033f); (void)f;
    static Color lut[256]; static int key = -1;
    if (key != finishIdx * 3 + fallMode) { key = finishIdx * 3 + fallMode;
        for (int i = 0; i < 256; i++) lut[i] = fallMode == 1 ? ramp(HEAT, 5, i / 255.f) : fallMode == 2 ? ramp(GRAY_RAMP, 3, i / 255.f) : ramp(S.fall, 6, i / 255.f); }
    Color row[PLOT_W]; for (int i = 0; i < PLOT_W; i++) row[i] = lut[(int)(level[i] * 255)];
    fallRow = (fallRow + FALL_H - 1) % FALL_H;          // ring buffer: one row uploaded, nothing copied
    UpdateTextureRec(fallTex, {0, (float)fallRow, PLOT_W, 1}, row);
}

// ---------- Panels ----------
void PlayerSkin::button(int x, int y, int w, int h, int id, const char* text, int ic, int lamp) {
    bool down = hot == id || lamp == 1; int d = down;
    plate(x, y, w, h, down);
    if (ic) icon(ic, x + (w - 12) / 2 + d, y + (h - 9) / 2 + d, S.ink);
    else if (lamp >= 0) {
        box(x + 4, y + h / 2 - 2, 4, 4, lamp ? S.led : S.dim); edge(x + 3, y + h / 2 - 3, 6, 6, S.lo, S.hi);
        dots(text, x + 10 + (w - 12 - dotsW(text)) / 2 + d, y + (h - 7) / 2 + d, S.ink);
    } else tiny(text, x + (w - tinyW(text)) / 2 + d, y + (h - 5) / 2 + d, S.ink);
    hit(x, y, w, h, id);
}
void PlayerSkin::windowButton(int x, int id, bool close) {
    plate(x, 3, 10, 9, hot == id);
    if (close) for (int i = 0; i < 4; i++) { box(x + 3 + i, 5 + i, 1, 1, S.ink); box(x + 6 - i, 5 + i, 1, 1, S.ink); }
    else box(x + 3, 5, 4, 2, S.ink);
    hit(x, 3, 10, 9, id);
}
void PlayerSkin::buildChrome(Panel p, int h) {
    int key = p * 1000 + h; if (chrome.count(key)) return;
    RenderTexture2D rt = LoadRenderTexture(W, h); SetTextureFilter(rt.texture, TEXTURE_FILTER_POINT);
    BeginTextureMode(rt);
    metal(0, 0, W, h, S.m1, S.m2); edge(0, 0, W, h, S.lo, S.lo); edge(1, 1, W - 2, h - 2, S.hi, mix(S.m2, S.lo, .6f));
    int tw = dotsW(PANEL_NAME[p]), tx = (W - tw) / 2, l = p == Main ? 16 : 8;
    for (int y : {4, 7, 10}) { box(l, y, tx - 6 - l, 1, S.hi); box(l, y + 1, tx - 6 - l, 1, S.lo); int r = tx + tw + 6; box(r, y, W - 30 - r, 1, S.hi); box(r, y + 1, W - 30 - r, 1, S.lo); }
    dots(PANEL_NAME[p], tx + 1, 4, S.shade); dots(PANEL_NAME[p], tx, 3, S.ink);
    if (p == Main) for (int y : {4, 6, 8}) box(6, y, 6, 1, S.accent);
    if (h > TITLE) {
        box(3, TITLE, W - 6, 1, mix(S.m2, S.lo, .5f)); box(3, TITLE + 1, W - 6, 1, mix(S.m1, S.hi, .4f));
        if (p == Main) {
            for (auto& r : {TIME, TRACK, RATE, KHZ, SEEK}) well(r);
            for (auto& r : {VOL, BAL}) well({r.x, r.y + 3, r.width, 5});
            tiny("KBPS", 147, 39, S.ink); tiny("KHZ", 189, 39, S.ink);
        } else well(VIEW[p]);
        if (p == Spec || p == Fall) {
            static const struct { float f; const char* s; } T[] = {{50, "50"}, {100, "100"}, {200, "200"}, {500, "500"}, {1000, "1K"}, {2000, "2K"}, {5000, "5K"}, {10000, "10K"}};
            for (auto& t : T) { float x = PLOT_X + std::lround(posOf(t.f) * PLOT_W); tiny(t.s, x - tinyW(t.s) / 2, h - 9, S.ink); box(x, h - 12, 1, 2, S.ink); }
            tiny("HZ", 9, h - 9, S.ink);
        }
    }
    EndTextureMode(); chrome[key] = rt;
}
void PlayerSkin::drawMain(const AnalysisFrame& f) {
    bool stopped = wanted == PlayState::Stopped; double len = audio.duration(), pos = pendingSeek >= 0 ? pendingSeek : audio.position();
    float tx = TIME.x, ty = TIME.y;
    if (wanted == PlayState::Playing) for (int i = 0; i < 4; i++) box(tx + 6 + i, ty + 6 + i, 1, 7 - 2 * i, S.led);
    if (wanted == PlayState::Paused) { box(tx + 6, ty + 6, 2, 7, S.led); box(tx + 10, ty + 6, 2, 7, S.led); }
    if (stopped) box(tx + 6, ty + 6, 6, 6, S.led);
    bool back = remain && len > 0 && !stopped;
    if (back) box(tx + 20, ty + 13, 7, 2, S.led);
    std::string t = mmss(back ? len - pos : pos); if (t.size() > 5) t = t.substr(t.size() - 5);
    bool blank = wanted == PlayState::Paused && std::fmod(blink, 1.f) > .5f;
    const int X[] = {28, 41, 59, 72}, K[] = {0, 1, 3, 4};
    for (int i = 0; i < 4; i++) digit(stopped ? '-' : blank ? ' ' : t[K[i]], tx + X[i], ty + 5);
    box(tx + 55, ty + 10, 2, 2, S.led); box(tx + 55, ty + 17, 2, 2, S.led);
    for (int i = 0; i < 23; i++) {
        float v = 0; for (int k = i * PLOT_W / 23; k < (i + 1) * PLOT_W / 23; k++) v = std::max(v, level[k]);
        int n = (int)std::lround(v * 13);
        for (int j = 0; j < 13; j++) if (j % 2 == 0 || j < n) box(tx + 5 + i * 4, ty + 42 - j, 3, 1, j < n ? ramp(S.bars, 3, j / 13.f) : j % 4 ? S.well : S.grid);
    }
    hit(TIME.x, TIME.y, TIME.width, TIME.height, Clock);

    float x0 = TRACK.x + 2, x1 = TRACK.x + TRACK.width - 2;
    if (noteTime > 0) dots(note, TRACK.x + 5, TRACK.y + 3, S.note, x0, x1);
    else if (current < 0 && audio.source() != Source::None) dots(audio.title(), TRACK.x + 5, TRACK.y + 3, S.led, x0, x1);
    else if (current < 0) dots(tracks.empty() ? "Press eject or drop files" : "Press play to start", TRACK.x + 5, TRACK.y + 3, S.led, x0, x1);
    else {
        std::string s = std::to_string(current + 1) + ". " + tracks[current].name + " (" + mmss(tracks[current].length) + ")";
        if (dotsW(s) > TRACK.width - 10) { s += "  ***  "; float off = std::fmod(std::floor(marquee * 22), s.size() * 6.f); dots(s + s, TRACK.x + 5 - off, TRACK.y + 3, S.led, x0, x1); }
        else dots(s, TRACK.x + 5, TRACK.y + 3, S.led, x0, x1);
    }
    bool loaded = current >= 0;
    if (loaded) { std::string k = std::to_string(std::min(9999, tracks[current].kbps)), h = std::to_string(tracks[current].khz);
        dots(k, RATE.x + RATE.width - 2 - 6 * k.size(), RATE.y + 2, S.led); dots(h, KHZ.x + KHZ.width - 3 - 6 * h.size(), KHZ.y + 2, S.led); }
    bool stereo = loaded && tracks[current].channels == 2, mono = loaded && tracks[current].channels == 1; (void)f;
    Color off = mix(S.ink, S.m2, .55f);
    box(206, 39, 4, 4, mono ? S.led : S.dim); edge(205, 38, 6, 6, S.lo, S.hi); tiny("MONO", 214, 39, mono ? S.ink : off);
    box(247, 39, 4, 4, stereo ? S.led : S.dim); edge(246, 38, 6, 6, S.lo, S.hi); tiny("STEREO", 256, 39, stereo ? S.ink : off);

    { float n = std::lround(audio.volume() * (VOL.width - 14)); for (int i = 0; i < n + 4; i += 3) box(VOL.x + 1 + i, VOL.y + 4, 2, 3, ramp(S.bars, 3, i / VOL.width));
      thumb(VOL.x + n, VOL.y, 14, 11, hot == Volume); hit(VOL.x, VOL.y - 1, VOL.width, 13, Volume); }
    { float m = (BAL.width - 14) / 2, mid = BAL.x + BAL.width / 2, n = std::lround(m + audio.balance() * m), k = BAL.x + n + 7;
      for (float i = std::min(mid, k); i < std::max(mid, k); i += 3) box(i, BAL.y + 4, 2, 3, ramp(S.bars, 3, std::fabs(audio.balance())));
      box(mid - 1, BAL.y + 1, 2, 1, S.ink); thumb(BAL.x + n, BAL.y, 14, 11, hot == Balance); hit(BAL.x, BAL.y - 1, BAL.width, 13, Balance); }
    { float n = len > 0 ? std::clamp(pos / len, 0.0, 1.0) * (SEEK.width - 24) : 0;
      for (int i = 4; i < SEEK.width - 3; i += 4) box(SEEK.x + i, SEEK.y + 4, 2, 2, i < n + 8 && loaded ? S.led : S.grid);
      if (len > 0) { thumb(SEEK.x + n, SEEK.y, 24, SEEK.height, hot == Seek); hit(SEEK.x, SEEK.y, SEEK.width, SEEK.height, Seek); } }

    for (int i = 0; i < 5; i++) button(8 + i * 25, 87, 25, 18, Prev + i, "", IPrev + i, -1);
    button(138, 87, 24, 18, Eject, "", IEject, -1);
    button(168, 87, 64, 18, Shuffle, "SHUFFLE", 0, shuffle); button(234, 87, 58, 18, Repeat, "REPEAT", 0, repeat);
    static const struct { int p, w; const char* s; } B[] = {{Spec, 61, "SPECTRUM"}, {Wave, 37, "WAVE"}, {Fall, 67, "WATERFALL"}, {List, 37, "LIST"}};
    int x = 8; for (auto& b : B) { button(x, 110, b.w, 14, ToggleBase + b.p, b.s, 0, shown((Panel)b.p)); x += b.w + 4; }
    int d = menu || hot == ToggleBase + Visual;         // the dropdown: lamp, name, arrow
    plate(x, 110, 292 - x, 14, d); box(x + 4, 115, 4, 4, open[Visual] ? S.led : S.dim); edge(x + 3, 114, 6, 6, S.lo, S.hi);
    dots("VISUAL", x + 12 + d, 113 + d, S.ink); for (int i = 0; i < 4; i++) box(x + 51 + i + d, 115 + i + d, 7 - 2 * i, 1, S.ink);
    hit(x, 110, 292 - x, 14, ToggleBase + Visual);
}
void PlayerSkin::drawList() {
    Rectangle v = VIEW[List]; hit(v.x, v.y, v.width, v.height, ViewBase + List);
    if (tracks.empty()) { dots("Playlist is empty.", v.x + 8, v.y + 40, S.led); dots("Press ADD, or drop MP3 or WAV files.", v.x + 8, v.y + 54, label()); }
       int n = (int)tracks.size(); scroll = std::clamp(scroll, 0, std::max(0, n - ROWS));
    for (int r = 0; r < ROWS && scroll + r < n; r++) {
        int i = scroll + r; float y = v.y + 3 + r * 10; const Track& t = tracks[i];
        if (i == selected) box(v.x + 2, y - 1, v.width - 4 - (n > ROWS ? 5 : 0), 10, mix(S.dim, S.led, .12f));
        Color c = i == current ? WHITE : S.led; std::string num = std::to_string(i + 1) + ".", len = t.length > 0 ? mmss(t.length) : ""; if (len[0] == '0') len.erase(0, 1);
        dots(num, v.x + 22 - 6 * (float)num.size(), y + 1, c); dots(t.name, v.x + 26, y + 1, c, 0, v.x + v.width - 44);
        dots(len, v.x + v.width - 8 - 6 * (float)len.size(), y + 1, c); hit(v.x, y - 1, v.width, 10, RowBase + i);
    }
    if (n > ROWS) { float h = 100.f * ROWS / n, y = v.y + 3 + (100 - h) * scroll / (n - ROWS); box(v.x + v.width - 5, v.y + 3, 3, 100, S.grid); box(v.x + v.width - 5, y, 3, std::max(6.f, h), S.led); }
    button(8, 130, 34, 13, Add, "ADD", 0, -1); button(44, 130, 34, 13, PlaySel, "PLAY", 0, -1); button(80, 130, 34, 13, Clear, "CLEAR", 0, -1);
    char b[64]; snprintf(b, sizeof b, "%d TRACK%s", n, n == 1 ? "" : "S"); tiny(b, W - 9 - tinyW(b), 134, S.ink);
}
void PlayerSkin::drawSpec(float dt) {
    Rectangle v = VIEW[Spec]; constexpr int H = 60; float base = v.y + v.height - 2;
    for (int i = 0; i < 4; i++) { float y = v.y + 2 + i * H / 4; for (int q = 0; q < PLOT_W; q += 4) box(PLOT_X + q, y, 1, 1, mix(S.grid, S.led, .3f));
        char b[8]; snprintf(b, sizeof b, "%d", i * 20); tiny(b, v.x + 3, std::max(v.y + 2, y - 2), label()); }
    if (specMode < 2) for (int i = 0; i < 67; i++) {
        float x = PLOT_X + i * 4, l = *std::max_element(level + i * 4, level + i * 4 + 4); peaks[i] = std::max(l, peaks[i] - dt * .35f);
        float b = std::lround(l * H), k = std::lround(peaks[i] * H);
        if (b > 0) DrawTexturePro(barTex[specMode], {0, H - b, 1, b}, {x, base - b, 3, b}, {0, 0}, 0, WHITE);
        if (k > 1) box(x, base - k, 3, 1, S.led);
    } else { float last = -1; Color fill = mix(S.well, S.bars[0], .45f);
        for (int i = 0; i < PLOT_W; i++) { float h = std::lround(level[i] * H), y = base - h, q = last < 0 ? y : last; box(PLOT_X + i, y, 1, h, fill); box(PLOT_X + i, std::min(q, y), 1, std::fabs(q - y) + 1, S.led); last = y; } }
    hit(v.x, v.y, v.width, v.height, ViewBase + Spec);
}
void PlayerSkin::drawWave() {
    Rectangle v = VIEW[Wave]; constexpr float A = 20; float m = v.y + v.height / 2;
    const char* T[] = {"+1", "+.5", "0", "-.5", "-1"};
    for (int i = 0; i < 5; i++) { float y = m - A + i * A / 2; tiny(T[i], PLOT_X - 4 - tinyW(T[i]), y - 2, label()); box(PLOT_X - 2, y, 2, 1, label());
        for (int q = 2; q < PLOT_W; q += 4) box(PLOT_X + q, y, 1, 1, mix(S.grid, S.led, i == 2 ? .4f : .15f)); }
    for (int q = 28; q < PLOT_W; q += 28) for (int r = 3; r < v.height; r += 4) box(PLOT_X + q, v.y + r, 1, 1, mix(S.grid, S.led, .15f));
    const Color line[] = {S.led, S.led, S.bars[2]}; float pt = m, pb = m;
    for (int i = 0; i < PLOT_W; i++) {
        float x = PLOT_X + i, t = m - std::lround(trace[1][i] * A), b = m - std::lround(trace[0][i] * A), amp = std::max(std::fabs(trace[0][i]), std::fabs(trace[1][i]));
        if (!i) { pt = t; pb = b; }
        if (waveMode == 1) box(x, std::floor((t + b) / 2), 1, 1, S.led);
        else if (waveMode == 2) { float a = std::min(m, t), z = std::max(m, b); box(x, a, 1, z - a + 1, ramp(S.bars, 3, amp * 1.3f)); }
        else { float a = std::min(t, pb), z = std::max(b, pt); box(x, a, 1, z - a + 1, ramp(line, 3, amp)); }   // joined to the previous column
        pt = t; pb = b;
    }
    hit(v.x, v.y, v.width, v.height, ViewBase + Wave);
}
void PlayerSkin::drawFall() {
    Rectangle v = VIEW[Fall]; float top = FALL_H - fallRow;
    DrawTextureRec(fallTex, {0, (float)fallRow, PLOT_W, top}, {PLOT_X, v.y + 2}, WHITE);
    if (fallRow) DrawTextureRec(fallTex, {0, 0, PLOT_W, (float)fallRow}, {PLOT_X, v.y + 2 + top}, WHITE);
    for (int j = 0; j < FALL_H; j++) { float t = (float)j / FALL_H; box(v.x + 4, v.y + v.height - 3 - j, 8, 1, fallMode == 1 ? ramp(HEAT, 5, t) : fallMode == 2 ? ramp(GRAY_RAMP, 3, t) : ramp(S.fall, 6, t)); }
    hit(v.x, v.y, v.width, v.height, ViewBase + Fall);
}

// Drops down from the VISUAL button, or up when the window is too short below it.
void PlayerSkin::drawMenu() {
    int rows = (int)visuals.size() + 1, h = rows * MENU_ROW + 6, x = 292 - MENU_W, y = 125; ox = origin[Main].x; oy = origin[Main].y;
    if (y + h > height) y = 109 - h;
    box(x + 2, y + 2, MENU_W, h, S.lo); metal(x, y, MENU_W, h, S.m1, S.m2); edge(x, y, MENU_W, h, S.lo, S.lo); edge(x + 1, y + 1, MENU_W - 2, h - 2, S.hi, mix(S.m2, S.lo, .6f));
    for (int i = 0; i < rows; i++) {
        int ry = y + 3 + i * MENU_ROW; bool on = i ? open[Visual] && visual == i - 1 : !open[Visual], lit = menuAt == i;
        if (lit) box(x + 3, ry, MENU_W - 6, MENU_ROW, S.well);
        box(x + 7, ry + 4, 4, 4, on ? S.led : S.dim); edge(x + 6, ry + 3, 6, 6, S.lo, S.hi);
        dots(i ? visuals[i - 1]->name() : "Analysis panels", x + 17, ry + 3, lit ? S.led : S.ink, 0, x + MENU_W - 4);
        hit(x, ry, MENU_W, MENU_ROW, MenuBase + i);
    }
}
void PlayerSkin::chooseMenu(int row) { menu = false; showVisual(row - 1); if (!row) say("Analysis panels"); }

// ---------- Frame ----------
void PlayerSkin::update(const AnalysisFrame& f, float dt) {
    handleInput(dt);
    if (IsFileDropped()) { FilePathList l = LoadDroppedFiles(); std::vector<std::string> p(l.paths, l.paths + l.count); UnloadDroppedFiles(l); addFiles(p, wanted != PlayState::Playing); }
    if (dialog && dialog->done) { auto p = std::move(dialog->files); dialog.reset(); addFiles(p, dialogPlays); }
    if (wanted == PlayState::Playing && audio.state() != PlayState::Playing) {   // the track ran out
        if (!tracks.empty() && (current + 1 < (int)tracks.size() || repeat || shuffle)) step(1); else stopPressed();
    }
    if (wanted == PlayState::Stopped && audio.state() == PlayState::Playing) wanted = PlayState::Playing;   // started from outside
    noteTime -= dt; blink += dt; if (wanted != PlayState::Paused) marquee += dt;
    if (wanted != PlayState::Paused) analyse(f, dt);
    pushFall(f, dt);
    if (dirtyLayout) layout();
    for (int p = 0; p < PanelCount; p++) if (shown((Panel)p)) buildChrome((Panel)p, panelHeight((Panel)p));

    hits.clear();
    BeginTextureMode(canvas); ClearBackground(BLANK);
    for (int p = 0; p < PanelCount; p++) if (shown((Panel)p)) {
        ox = origin[p].x; oy = origin[p].y; int h = panelHeight((Panel)p);
        Camera2D cam{{ox, oy}, {0, 0}, 0, 1}; BeginMode2D(cam);
        DrawTextureRec(chrome[p * 1000 + h].texture, {0, 0, W, -(float)h}, {0, 0}, WHITE);
        hit(0, 0, W, TITLE, BarBase + p); if (p == Main) hit(4, 2, 10, 10, Finish);
        windowButton(W - 25, RollBase + p, false); windowButton(W - 14, CloseBase + p, true);
        if (h > TITLE) switch (p) { case Main: drawMain(f); break; case List: drawList(); break; case Spec: drawSpec(dt); break; case Wave: drawWave(); break; case Fall: drawFall(); break;
            case Visual: { Rectangle v = VIEW[Visual]; hit(v.x, v.y, v.width, v.height, ViewBase + Visual); break; } }
        EndMode2D();
    }
    if (menu && !rolled[Main]) drawMenu();
    EndTextureMode();
    if (open[Visual] && !rolled[Visual]) visuals[visual]->update(f, dt, visualArea());
}
void PlayerSkin::draw(const AnalysisFrame& f) {
    ClearBackground(full ? BLACK : BLANK);
    if (!full) DrawTexturePro(canvas.texture, {0, 0, (float)width, -(float)height}, {0, 0, (float)width * scale, (float)height * scale}, {0, 0}, 0, WHITE);
    if (open[Visual] && !rolled[Visual]) visuals[visual]->draw(f, visualArea());
}

} // namespace av
