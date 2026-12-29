// Inkwhirl: a waveform ring and spectrum sparks that smear into swirling feedback trails.
#include "kit.h"
#include "visuals.h"

namespace av {
using namespace kit;
namespace {
const char* kWarp = R"GLSL(uniform sampler2D prev; uniform float time, bass, mid, beat, aspect;
void main(){
  vec2 p=(uv-.5)*vec2(aspect,1.);
  float r=length(p), turn=.011*sin(time*.23)+.02*mid*cos(time*.11)*exp(-r*1.5);
  float zoom=.988-.012*bass-.012*beat*exp(-r*2.);
  p=mat2(cos(turn),-sin(turn),sin(turn),cos(turn))*p*zoom;
  p+=.0016*vec2(sin(p.y*9.+time*.9),cos(p.x*8.-time*.7))*(1.+mid);
  vec3 c=texture(prev,p/vec2(aspect,1.)+.5).rgb;
  c=mix(c,c.gbr,.006);
  o=vec4(max(c*.974-.0025,0.),1.);
})GLSL";
const char* kShow = R"GLSL(uniform sampler2D prev; uniform float beat;
void main(){
  vec3 c=texture(prev,uv).rgb; vec2 e=vec2(.006,.01);
  vec3 g=texture(prev,uv+e).rgb+texture(prev,uv-e).rgb+texture(prev,uv+e*vec2(1,-1)).rgb+texture(prev,uv+e*vec2(-1,1)).rgb;
  c=c*1.15+g*.13*(1.+beat*.6);
  c+=vec3(.012,.008,.035);
  o=vec4((1.-exp(-c*1.5))*(1.-.5*pow(length(uv-.5)*1.2,3.)),1.);
})GLSL";

class Inkwhirl : public View {
public:
    ~Inkwhirl() override {
        if (!ready) return;
        UnloadShader(warp); UnloadShader(show); glow.unload(); freeBuffers();
    }
    const char* name() const override { return "Inkwhirl"; }

    void update(const AnalysisFrame& f, float dt, Rectangle area) override {
        if (!ready) { warp = loadShader(kWarp); show = loadShader(kShow); glow.load(); ready = true; }
        // Trails are soft, so they are kept at 540 lines or fewer and scaled up.
        const float s = std::min(1.f, 540.f / std::max(1.f, area.height));
        const int w = std::max(1, int(area.width * s + .5f)), h = std::max(1, int(area.height * s + .5f));
        if (w != width || h != height) {
            freeBuffers(); width = w; height = h;
            for (auto& b : buffer) {
                b = LoadRenderTexture(w, h);
                SetTextureFilter(b.texture, TEXTURE_FILTER_BILINEAR); SetTextureWrap(b.texture, TEXTURE_WRAP_CLAMP);
                BeginTextureMode(b); ClearBackground(BLACK); EndTextureMode();
            }
        }
        levels.update(f, dt); beat = f.beat;
        clock = std::min(clock + dt, kStep * 3);
        while (clock >= kStep * .99f) { step(); clock -= kStep; }
    }

    void draw(const AnalysisFrame&, Rectangle area) override {
        if (!ready) return;
        set(show, "beat", beat);
        BeginShaderMode(show);
        SetShaderValueTexture(show, GetShaderLocation(show, "prev"), buffer[0].texture);
        quad(area);
        EndShaderMode();
    }

private:
    void freeBuffers() { for (auto& b : buffer) { if (b.id) UnloadRenderTexture(b); b = {}; } }

    void step() {
        time += kStep;
        const Rectangle all{ 0, 0, float(width), float(height) };
        set(warp, "time", time); set(warp, "bass", levels.bass); set(warp, "mid", levels.mid);
        set(warp, "beat", beat); set(warp, "aspect", all.width / all.height);
        BeginTextureMode(buffer[1]);
        BeginShaderMode(warp);
        SetShaderValueTexture(warp, GetShaderLocation(warp, "prev"), buffer[0].texture);
        quad(all);
        EndShaderMode();
        BeginBlendMode(BLEND_ADDITIVE);
        ring(); sparks(all);
        EndBlendMode();
        EndTextureMode();
        std::swap(buffer[0], buffer[1]);
    }

    void ring() {
        constexpr int n = 256;
        const float H = float(height), thick = (.007f + .006f * beat) * H, k = .25f + .75f * std::min(1.f, levels.level * 1.4f);
        Vector2 p[n];
        for (int i = 0; i < n; i++) {
            const float t = i / float(n), seam = std::clamp(std::min(t, 1 - t) / .08f, 0.f, 1.f);
            const float a = kTau * t + time * .35f, r = .17f + .1f * levels.bass + .04f * beat + levels.wave[i] * .2f * seam * seam * (3 - 2 * seam);
            p[i] = { width * .5f + H * r * cosf(a), H * .5f - H * r * sinf(a) };
        }
        Vector2 side[n];
        for (int i = 0; i < n; i++) {
            const Vector2 a = p[(i + n - 1) % n], b = p[(i + 1) % n];
            const float dx = b.x - a.x, dy = b.y - a.y, l = std::max(1e-4f, hypotf(dx, dy));
            side[i] = { -dy / l * thick, dx / l * thick };
        }
        rlDrawRenderBatchActive(); rlDisableBackfaceCulling();
        rlSetTexture(0);
        rlBegin(RL_TRIANGLES);
        for (int i = 0; i < n; i++) {
            const int j = (i + 1) % n;
            const Color ci = toColor(hue(i / float(n) + time * .05f), k), cj = toColor(hue(j / float(n) + time * .05f), k);
            for (float s : { -1.f, 1.f }) {   // bright along the middle, black at both edges
                const Vector2 ei{ p[i].x + side[i].x * s, p[i].y + side[i].y * s }, ej{ p[j].x + side[j].x * s, p[j].y + side[j].y * s };
                auto mid = [](Color c, Vector2 v) { rlColor4ub(c.r, c.g, c.b, 255); rlVertex2f(v.x, v.y); };
                mid(ci, p[i]); mid(cj, p[j]); mid(BLACK, ei);
                mid(BLACK, ei); mid(cj, p[j]); mid(BLACK, ej);
            }
        }
        rlEnd();
        rlDrawRenderBatchActive(); rlEnableBackfaceCulling();
    }

    void sparks(Rectangle all) {
        for (int i = 0; i < kBandCount; i++) {
            const float v = levels.bands[i], band = i / float(kBandCount), r = (.2f + .24f * v) * all.height;
            const Color c = toColor(hue(.05f + band * .7f + time * .03f), v * v * .75f);
            for (float m : { -1.f, 1.f }) {
                const float a = m * band * kTau * .5f - kTau / 4 - time * .12f;
                glow.draw(all.width / 2 + r * cosf(a), all.height / 2 - r * sinf(a), all.height * (.006f + .03f * v * v + .012f * beat * v), c, all);
            }
        }
    }

    bool ready = false;
    Shader warp{}, show{};
    RenderTexture2D buffer[2]{};
    Glow glow;
    Levels levels;
    int width = 0, height = 0;
    float time = 0, beat = 0, clock = 0;
};
} // namespace
std::unique_ptr<View> makeInkwhirl() { return std::make_unique<Inkwhirl>(); }
} // namespace av
