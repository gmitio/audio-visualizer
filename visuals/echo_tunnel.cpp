// Echo Tunnel: the last few seconds of spectrum line the walls and rush past, with drifting sparks.
// Low notes run along the floor, high notes along the ceiling. Each beat sends a bright ring outward.
#include "kit.h"
#include "visuals.h"

namespace av {
using namespace kit;
namespace {
constexpr int kCols = kBandCount + 2, kRows = 256, kSparks = 420;   // bands, a spare column, then the beat
const char* kFragment = R"GLSL(uniform sampler2D past; uniform float time, bass, beat, aspect, row, travel;
uniform float cx, cy;
const float FAR=3.2;
void main(){
  vec2 p=(uv-.5)*vec2(aspect,1.)-vec2(cx,cy);
  float r=length(p), z=.3/max(r,.001);
  float near=clamp(z/FAR,0.,1.);
  float age=max(FAR-z,0.)*42.;
  float a=abs(atan(p.x,-p.y))/3.14159;
  float t=(row-age+.5)/256.;
  float v=texture(past,vec2((a*63.+.5)/66.,t)).r;
  float ring=texture(past,vec2(65.5/66.,t)).r;
  float cell=a*32., gap=smoothstep(.5,.42,abs(fract(cell)-.5));
  float wz=fract(age/7.-0.), slat=smoothstep(0.,.1,wz)*smoothstep(1.,.9,wz);
  vec3 tint=hue(.58+a*.42+time*.015+age*.0016);
  float fog=exp(-near*1.5)*1.25;
  vec3 c=tint*(.035+1.25*v*v)*mix(1.,gap*(.6+.4*slat),1.-near*.7)*fog;
  c+=(tint*.4+.35)*ring*ring*.55*fog;
  c+=mix(vec3(.15,.4,.9),vec3(.9,.5,.8),.5+.5*sin(time*.2))*exp(-r*(15.-6.*bass))*(.5+bass*.7+beat*.7);
  o=vec4(1.-exp(-c*1.4),1.);
})GLSL";

float hash(float n) { const float x = sinf(n * 12.9898f) * 43758.5453f; return x - floorf(x); }
float ramp(float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.f, 1.f); return x * x * (3 - 2 * x); }

class EchoTunnel : public View {
public:
    ~EchoTunnel() override { if (ready) { UnloadShader(shader); past.unload(); glow.unload(); } }
    const char* name() const override { return "Echo Tunnel"; }

    void update(const AnalysisFrame& f, float dt, Rectangle) override {
        if (!ready) { shader = loadShader(kFragment); past.load(kCols, kRows, TEXTURE_WRAP_REPEAT); glow.load(); ready = true; }
        levels.update(f, dt); beat = f.beat; time += dt;
        float line[kCols] = {};
        std::copy(levels.bands, levels.bands + kBandCount, line);
        line[kCols - 1] = beat;
        clock = std::min(clock + dt, kStep * 8);
        while (clock >= kStep) { clock -= kStep; row = (row + 1) % kRows; past.row(row, line); }
        travel += dt * (.1f + .25f * levels.bass + .35f * beat);
    }

    void draw(const AnalysisFrame&, Rectangle area) override {
        if (!ready) return;
        const float cx = .07f * sinf(time * .43f), cy = .05f * sinf(time * .61f);
        set(shader, "time", time); set(shader, "bass", levels.bass); set(shader, "beat", beat);
        set(shader, "aspect", area.width / area.height); set(shader, "row", row + clock / kStep - 1);
        set(shader, "cx", cx); set(shader, "cy", cy);
        BeginShaderMode(shader);
        SetShaderValueTexture(shader, GetShaderLocation(shader, "past"), past.tex);
        quad(area);
        EndShaderMode();

        BeginBlendMode(BLEND_ADDITIVE);
        for (int n = 1; n <= kSparks; n++) {
            const float i = float(n), p = hash(i) - travel * (.6f + .4f * hash(i + 7));
            const float z = (p - floorf(p)) * 3 + .25f, a = kTau * hash(i + 3) + travel * .15f, r = (.08f + .2f * hash(i + 5)) / z;
            const float x = area.x + area.width * .5f + area.height * (r * cosf(a) + cx);
            const float y = area.y + area.height * (.5f - r * sinf(a) - cy);
            const float shine = ramp(3.25f, 1.8f, z) * ramp(.25f, .45f, z) * (.12f + 1.5f * levels.treble);
            const Rgb h = hue(.5f + hash(i + 11) * .35f);
            glow.draw(x, y, std::clamp(area.height * .007f / z * (1 + beat * .8f), 1.5f, 40.f),
                      toColor({ h.r * .6f + .4f, h.g * .6f + .4f, h.b * .6f + .4f }, shine), area);
        }
        EndBlendMode();
    }

private:
    bool ready = false;
    Shader shader{};
    DataTexture past;
    Glow glow;
    Levels levels;
    float time = 0, beat = 0, clock = 0, travel = 0;
    int row = 0;
};
} // namespace
std::unique_ptr<View> makeEchoTunnel() { return std::make_unique<EchoTunnel>(); }
} // namespace av
