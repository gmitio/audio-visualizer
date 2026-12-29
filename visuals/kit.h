// Small helpers shared by the visualizations.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include "analysis_frame.h"
#include "raylib.h"
#include "rlgl.h"

namespace av::kit {

constexpr float kStep = 1.0f / 60.0f;   // trails and echoes advance at a fixed rate
constexpr float kTau = 6.2831853f;

struct Rgb { float r, g, b; };
inline Rgb hue(float h) {
    return { .5f + .5f * cosf(kTau * h), .5f + .5f * cosf(kTau * (h + .33f)), .5f + .5f * cosf(kTau * (h + .67f)) };
}
inline Color toColor(Rgb c, float k) {
    auto b = [&](float v) { return (unsigned char)(std::clamp(v * k, 0.f, 1.f) * 255.f + .5f); };
    return { b(c.r), b(c.g), b(c.b), 255 };
}

inline Shader loadShader(const char* fragmentBody) {
    const bool es = rlGetVersion() == RL_OPENGL_ES_30;
    const std::string head = es ? "#version 300 es\nprecision highp float; precision highp sampler2D;\n" : "#version 330\n";
    const std::string vs = head +
        "in vec3 vertexPosition; in vec2 vertexTexCoord; in vec4 vertexColor; uniform mat4 mvp; out vec2 uv;\n"
        "void main(){ uv=vertexTexCoord; gl_Position=mvp*vec4(vertexPosition,1.); }";
    const std::string fs = head +
        "in vec2 uv; out vec4 o;\n"
        "vec3 hue(float h){ return .5+.5*cos(6.28318*(h+vec3(0.,.33,.67))); }\n" + fragmentBody;
    return LoadShaderFromMemory(vs.c_str(), fs.c_str());
}
inline void set(const Shader& s, const char* name, float v) {
    const int at = GetShaderLocation(s, name);
    if (at >= 0) SetShaderValue(s, at, &v, SHADER_UNIFORM_FLOAT);
}
// Call between BeginShaderMode and EndShaderMode. uv is (0,0) at the bottom left.
inline void quad(Rectangle a) {
    rlSetTexture(rlGetTextureIdDefault());
    rlBegin(RL_QUADS);
    rlColor4ub(255, 255, 255, 255);
    rlTexCoord2f(0, 1); rlVertex2f(a.x, a.y);
    rlTexCoord2f(0, 0); rlVertex2f(a.x, a.y + a.height);
    rlTexCoord2f(1, 0); rlVertex2f(a.x + a.width, a.y + a.height);
    rlTexCoord2f(1, 1); rlVertex2f(a.x + a.width, a.y);
    rlEnd();
    rlSetTexture(0);
}

inline uint16_t toHalf(float f) {   // enough for the small values used here
    uint32_t x; std::memcpy(&x, &f, 4);
    const uint32_t sign = (x >> 16) & 0x8000u;
    const int e = int((x >> 23) & 255) - 112;
    if (e <= 0) return uint16_t(sign);
    if (e >= 31) return uint16_t(sign | 0x7bffu);
    return uint16_t(sign | (uint32_t(e) << 10) | ((x >> 13) & 0x3ffu));
}

// A grid of half floats that the shaders read with smooth filtering.
class DataTexture {
public:
    void load(int w, int h, int wrap = TEXTURE_WRAP_CLAMP) {
        std::vector<uint16_t> zero(size_t(w) * h, 0);
        tex = { rlLoadTexture(zero.data(), w, h, RL_PIXELFORMAT_UNCOMPRESSED_R16, 1), w, h, 1, PIXELFORMAT_UNCOMPRESSED_R16 };
        SetTextureFilter(tex, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(tex, wrap);
        half.resize(w);
    }
    void row(int y, const float* v) {
        for (int i = 0; i < tex.width; i++) half[i] = toHalf(v[i]);
        rlUpdateTexture(tex.id, 0, y, tex.width, 1, RL_PIXELFORMAT_UNCOMPRESSED_R16, half.data());
    }
    void unload() { if (tex.id) UnloadTexture(tex); tex = {}; }
    Texture2D tex{};
private:
    std::vector<uint16_t> half;
};

// A soft round dot, tinted and added to the picture.
class Glow {
public:
    void load() {
        Image im = GenImageColor(64, 64, BLACK);
        for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
            const float d = hypotf(x - 31.5f, y - 31.5f) / 31.5f, g = powf(std::max(0.f, 1 - d), 2);
            const unsigned char c = (unsigned char)(g * 255);
            ImageDrawPixel(&im, x, y, { c, c, c, 255 });
        }
        tex = LoadTextureFromImage(im); UnloadImage(im);
        SetTextureFilter(tex, TEXTURE_FILTER_BILINEAR);
    }
    void draw(float x, float y, float size, Color c, Rectangle clip) const {
        const float l = std::max(x - size / 2, clip.x), t = std::max(y - size / 2, clip.y);
        const float r = std::min(x + size / 2, clip.x + clip.width), b = std::min(y + size / 2, clip.y + clip.height);
        if (r <= l || b <= t) return;
        const float k = 64 / size;
        DrawTexturePro(tex, { (l - x + size / 2) * k, (t - y + size / 2) * k, (r - l) * k, (b - t) * k }, { l, t, r - l, b - t }, { 0, 0 }, 0, c);
    }
    void unload() { if (tex.id) UnloadTexture(tex); tex = {}; }
    Texture2D tex{};
};

// Levels the shared frame so quiet and loud recordings both fill the picture,
// lifts high notes a little, and prepares a steady, smoothed waveform.
struct Levels {
    float bands[kBandCount] = {}, wave[256] = {};
    float bass = 0, mid = 0, treble = 0, level = 0;

    void update(const AnalysisFrame& f, float dt) {
        const float range = .69f, tilt = .006f;   // 48 dB, 3 dB per octave
        float top = 0, v[kBandCount];
        for (int i = 0; i < kBandCount; i++) {
            v[i] = f.bands[i] > .01f ? std::max(0.f, f.bands[i] + tilt * (i - 32)) : 0;
            top = std::max(top, v[i]);
        }
        ref = std::max({ top, ref - .06f * dt, .4f });
        const float base = std::max(0.f, ref - range);
        for (int i = 0; i < kBandCount; i++) bands[i] = std::clamp((v[i] - base) / (ref - base), 0.f, 1.f);
        auto mean = [&](int a, int b) { float s = 0; for (int i = a; i < b; i++) s += bands[i]; return s / (b - a); };
        bass = mean(0, 16); mid = mean(16, 44); treble = mean(44, kBandCount);

        float m[kWaveSize], peak = 0, sum = 0;
        for (int i = 0; i < kWaveSize; i++) { m[i] = (f.waveL[i] + f.waveR[i]) * .5f; peak = std::max(peak, fabsf(m[i])); }
        loud = std::max({ peak, loud * expf(-dt * .25f), .05f });
        int s = kWaveSize - 1025;                  // newest full window that starts on a rising crossing
        while (s > 0 && !(m[s] <= 0 && m[s + 1] > 0)) s--;
        for (int i = 0; i < 256; i++) {
            float a = 0;
            for (int k = 0; k < 8; k++) a += m[std::min(kWaveSize - 1, s + i * 4 + k)];
            wave[i] = std::clamp(a / 8 / loud * 1.3f, -1.f, 1.f);
        }
        for (int i = s; i < s + 1024; i++) sum += m[i] * m[i];
        level = std::min(1.f, sqrtf(sum / 1024) / loud * 2.2f);
    }
private:
    float ref = .7f, loud = .3f;
};

} // namespace av::kit
