#include "views.h"
#include "analyzer.h"
#include <algorithm>
#include <cmath>

namespace av {
namespace {

ViewStyle style;
bool rampStale = true;
constexpr float kFloorDb = -90.0f;

float unit(float db) { return std::clamp((db - kFloorDb) / -kFloorDb, 0.0f, 1.0f); }

// Loudest level between two frequencies, so narrow peaks never fall between columns.
float dbBetween(const AnalysisFrame& f, float lo, float hi) {
    float db = dbAt(f, std::sqrt(lo * hi));
    const float k = kFftSize / f.sampleRate;
    const int last = std::min(int(hi * k), kBinCount - 1);
    for (int i = int(std::ceil(lo * k)); i <= last; ++i) db = std::max(db, f.spectrumDb[i]);
    return db;
}

void label(const char* t, float x, float y) { DrawText(t, int(x), int(y), 10, style.text); }

} // namespace

void setViewStyle(const ViewStyle& s) { style = s; rampStale = true; }
const ViewStyle& viewStyle() { return style; }

float axisHz(float x) { return style.lowHz * std::pow(style.highHz / style.lowHz, x); }
float axisX(float hz) { return std::log(hz / style.lowHz) / std::log(style.highHz / style.lowHz); }

Color levelColor(float v) {
    static Color lut[256];
    if (rampStale) {
        for (int i = 0; i < 256; ++i) {
            const float x = i / 255.0f * 6;
            const int k = std::min(int(x), 5);
            lut[i] = ColorLerp(style.ramp[k], style.ramp[k + 1], x - k);
        }
        rampStale = false;
    }
    return lut[int(std::clamp(v, 0.0f, 1.0f) * 255)];
}

// ---- Spectrum ----

void SpectrumView::update(const AnalysisFrame& f, float dt, Rectangle a) {
    const int w = std::max(1, int(a.width));
    if (int(level.size()) != w) { level.assign(w, 0); hold.assign(w, 0); }
    const float fall = 1 - std::exp(-dt / 0.09f);
    for (int x = 0; x < w; ++x) {
        const float v = unit(dbBetween(f, axisHz(float(x) / w), axisHz(float(x + 1) / w)));
        level[x] = v > level[x] ? v : level[x] + (v - level[x]) * fall;
        hold[x] = std::max(level[x], hold[x] - 0.18f * dt);
    }
}

void SpectrumView::draw(const AnalysisFrame& f, Rectangle a) {
    DrawRectangleRec(a, style.back);
    for (int db = -80; style.labels && db < 0; db += 20) {
        const float y = a.y + a.height * (1 - unit(float(db)));
        DrawLineV({a.x, y}, {a.x + a.width, y}, style.grid);
        label(TextFormat("%d dB", db), a.x + 4, y - 11);
    }
    const float base = a.y + a.height;
    if (style.labels) for (float hz : {50, 100, 200, 500, 1000, 2000, 5000, 10000}) {
        const float x = a.x + a.width * axisX(hz);
        DrawLineV({x, a.y}, {x, base}, style.grid);
    }
    const int w = std::min(int(level.size()), int(a.width));
    for (int x = 0; x < w; ++x) {
        const float h = level[x] * a.height;
        Color c = levelColor(0.25f + 0.7f * level[x]);
        DrawRectangleRec({a.x + x, base - h, 1, h}, ColorAlpha(c, 0.55f));
        DrawRectangleRec({a.x + x, base - h, 1, 2}, c);
    }
    for (int x = 1; x < w; ++x)
        if (hold[x] > 0.01f)
            DrawLineV({a.x + x - 1, base - hold[x - 1] * a.height}, {a.x + x, base - hold[x] * a.height},
                      {150, 170, 180, 130});
    if (style.labels) for (float hz : {50, 100, 200, 500, 1000, 2000, 5000, 10000}) {
        const float x = a.x + a.width * axisX(hz);
        label(hz < 1000 ? TextFormat("%.0f", hz) : TextFormat("%.0fk", hz / 1000), x + 3, base - 12);
    }
    if (!style.readouts) return;
    const Peak p = strongestPeak(f);
    if (p.db > -70) {
        const char* t = TextFormat("Peak %.1f Hz  %.1f dB", p.hz, p.db);
        DrawText(t, int(a.x + a.width) - MeasureText(t, 20) - 8, int(a.y) + 6, 20, RAYWHITE);
    }
    const Vector2 m = GetMousePosition();
    if (CheckCollisionPointRec(m, a)) {
        const float hz = axisHz((m.x - a.x) / a.width);
        DrawLineV({m.x, a.y}, {m.x, base}, {200, 210, 220, 110});
        const char* t = TextFormat("%.0f Hz  %.1f dB", hz, dbAt(f, hz));
        const float tx = std::min(m.x + 6, a.x + a.width - MeasureText(t, 10) - 4);
        DrawText(t, int(tx), int(a.y) + 32, 10, RAYWHITE);
    }
}

// ---- Waveform ----

void WaveformView::draw(const AnalysisFrame& f, Rectangle a) {
    DrawRectangleRec(a, style.back);
    constexpr int kSpan = 1024;
    // Start on a rising zero crossing, so a steady tone stands still.
    // The dead band ignores small wiggles around zero.
    int start = kWaveSize - kSpan;
    const float band = 0.1f * std::max(f.peakL, f.peakR);
    auto mono = [&](int i) { return 0.5f * (f.waveL[i] + f.waveR[i]); };
    bool above = false;
    for (int i = kWaveSize - kSpan; i > 0; --i) {
        if (mono(i) > band) above = true;
        if (above && mono(i) >= 0 && mono(i - 1) < 0) { start = i; break; }
        if (mono(i) < -band) above = false;
    }
    // Sub-sample offset, or high tones would jitter by one sample.
    float frac = 0;
    if (start > 0) {
        const float p = mono(start - 1), q = mono(start);
        if (p < 0 && q >= 0) frac = q / (q - p);
    }
    // Amplitude scale on the left, one per channel: -1..1 is digital full scale.
    const float margin = style.labels ? 34.0f : 0.0f;
    const Rectangle g{a.x + margin, a.y, a.width - margin, a.height};
    const float half = g.height / 4, step = g.width / (kSpan - 1), reach = half - 6;
    const Color cols[2] = {style.waveL, style.waveR};
    for (int ch = 0; ch < 2; ++ch) {
        const float* w = ch ? f.waveR : f.waveL;
        const float cy = g.y + half * (ch ? 3 : 1);
        if (style.labels) {
            const bool fine = reach > 34;                 // room for the half steps
            for (int k = -2; k <= 2; ++k) {
                if (!fine && (k & 1)) continue;
                const float y = cy - k * 0.5f * reach;
                DrawLineV({g.x, y}, {g.x + g.width, y}, style.grid);
                const char* t = k == 0 ? "0" : TextFormat("%+.1f", k * 0.5f);
                label(t, g.x - MeasureText(t, 10) - 5, y - 5);
            }
        } else DrawLineV({g.x, cy}, {g.x + g.width, cy}, style.grid);
        auto y = [&](int i) { return cy - std::clamp(w[start + i], -1.0f, 1.0f) * reach; };
        for (int i = 1; i < kSpan && start + i < kWaveSize; ++i) {
            const float x0 = std::max(g.x, g.x + (i - 1 + frac) * step);
            const float x1 = std::min(g.x + g.width, g.x + (i + frac) * step);
            DrawLineEx({x0, y(i - 1)}, {x1, y(i)}, 1.6f, cols[ch]);
        }
        if (style.labels) DrawText(ch ? "R" : "L", int(a.x + 4), int(cy - 5), 10, cols[ch]);
    }
    if (!style.labels) return;
    const char* t = TextFormat("%.1f ms", 1000.0f * kSpan / f.sampleRate);
    label(t, g.x + g.width - MeasureText(t, 10) - 4, g.y + g.height - 14);
}

// ---- Waterfall ----
// The texture is a ring of rows. Each new line overwrites one row, so scrolling
// costs one small upload per line, whatever the window size.

WaterfallView::~WaterfallView() { if (tex.id) UnloadTexture(tex); }

void WaterfallView::update(const AnalysisFrame& f, float dt, Rectangle) {
    if (!tex.id) {
        Image im = GenImageColor(kCols, kRows, levelColor(0));
        tex = LoadTextureFromImage(im);
        UnloadImage(im);
        SetTextureFilter(tex, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(tex, TEXTURE_WRAP_REPEAT);
    }
    due = std::min(due + dt * kRowsPerSecond, 8.0f);
    if (due < 1) return;
    Color row[kCols];
    for (int x = 0; x < kCols; ++x)
        row[x] = levelColor(unit(dbBetween(f, axisHz(float(x) / kCols), axisHz(float(x + 1) / kCols))));
    for (; due >= 1; due -= 1) {
        head = (head + kRows - 1) % kRows;
        UpdateTextureRec(tex, {0, float(head), float(kCols), 1}, row);
    }
}

void WaterfallView::draw(const AnalysisFrame&, Rectangle a) {
    // Newest at the top, one row per pixel. Texture wrapping joins the ring.
    const float rows = std::min(a.height, float(kRows - 1));
    DrawRectangleRec(a, levelColor(0));
    DrawTexturePro(tex, {0, float(head), float(kCols), rows}, {a.x, a.y, a.width, rows}, {0, 0}, 0, WHITE);
    for (int s = 2; style.labels && s * kRowsPerSecond < rows; s += 2) {
        const float y = a.y + s * kRowsPerSecond;
        DrawLineV({a.x, y}, {a.x + 6, y}, style.text);
        const char* t = TextFormat("%d s", s);
        DrawRectangleRec({a.x + 7, y - 7, MeasureText(t, 10) + 5.0f, 14}, ColorAlpha(style.back, 0.7f));
        label(t, a.x + 9, y - 5);
    }
}

} // namespace av
