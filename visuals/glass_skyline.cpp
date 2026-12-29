// Glass Skyline: glowing spectrum bars over a rippling reflection, with waveform ribbons above.
#include "kit.h"
#include "visuals.h"

namespace av {
using namespace kit;
namespace {
constexpr int kRows = 32;   // recent waveforms kept for the trailing ribbons
const char* kFragment = R"GLSL(uniform sampler2D bands, peaks, waves;
uniform float time, bass, beat, row;
const float N=64., H=.27;
vec3 sky(vec2 p){
  vec3 c=vec3(0.);
  float x=p.x*N, b0=floor(x), y=p.y;
  for(int k=-2;k<=2;k++){
    float b=b0+float(k); if(b<0.||b>=N) continue;
    float v=texelFetch(bands,ivec2(int(b),0),0).r*.5;
    float q=texelFetch(peaks,ivec2(int(b),0),0).r*.5;
    float dx=max(abs(x-b-.5)-.32,0.);
    float dy=max(y-v,0.)*N*.6;
    if(dy>2.6&&abs(y-q-.008)>.0045) continue;   // too far from this bar to matter
    vec3 tint=hue(.52+b/N*.38+time*.012);
    float d=length(vec2(dx,dy));
    c+=tint*exp(-d*2.4)*.32*smoothstep(0.,.06,v);
    if(dx<=0.&&y<v){
      float edge=abs(x-b-.5)/.32, shine=1.-abs(edge-.35); shine*=shine*shine;
      c+=tint*(.28+.95*y/max(v,.02))+vec3(.25)*shine*shine;
    }
    float cap=smoothstep(.0045,.0015,abs(y-q-.008))*step(dx,0.);
    c+=(tint*.5+.6)*cap*smoothstep(.01,.04,q);
  }
  return c;
}
void main(){
  vec2 p=uv; float below=step(p.y,H);
  float y=p.y-H, depth=0.;
  if(below>.5){ depth=-y/H; y=-y*1.25; p.x+=sin(depth*38.-time*3.)*.0035*(1.+4.*bass)*depth; }
  vec3 c=mix(vec3(.01,.02,.07),vec3(.05,.02,.13),uv.y);
  c+=vec3(.05,.2,.38)*exp(-abs(uv.y-H)*9.)*(.35+bass*.6+beat*.45);
  vec3 s=y<.6 ? sky(vec2(p.x,y)) : vec3(0.);
  c+=below>.5 ? s*.42*(1.-depth) : s;
  float lift=smoothstep(.5,.6,uv.y);
  if(lift>0.) for(int i=0;i<4;i++){
    float a=float(i), r=(row-a*6.+.5)/32.;
    float e=1.5/256., w=texture(waves,vec2(uv.x,r)).r;
    if(abs(uv.y-.76-a*.012-w*.16)>.2) continue;
    float slope=(texture(waves,vec2(uv.x+e,r)).r-texture(waves,vec2(uv.x-e,r)).r)/(2.*e)*.16;
    float d=abs(uv.y-(.76+a*.012)-w*.16*(1.-a*.09))/sqrt(1.+slope*slope);
    vec3 tint=hue(.9+a*.05+uv.x*.25+time*.02);
    float ends=smoothstep(0.,.12,uv.x)*smoothstep(1.,.88,uv.x);
    c+=tint*max(.0022/(d+.0016)-.011,0.)*pow(.62,a)*(.7+beat*.6)*ends*lift;
  }
  c*=1.-.35*pow(length(uv-.5)*1.25,3.);
  o=vec4(1.-exp(-c*1.35),1.);
})GLSL";

class GlassSkyline : public View {
public:
    ~GlassSkyline() override {
        if (!ready) return;
        UnloadShader(shader); bands.unload(); peaks.unload(); waves.unload();
    }
    const char* name() const override { return "Glass Skyline"; }

    void update(const AnalysisFrame& f, float dt, Rectangle) override {
        if (!ready) {
            shader = loadShader(kFragment);
            bands.load(kBandCount, 1); peaks.load(kBandCount, 1); waves.load(256, kRows, TEXTURE_WRAP_REPEAT);
            ready = true;
        }
        levels.update(f, dt);
        time += dt; beat = f.beat;
        for (int i = 0; i < kBandCount; i++) {
            fall[i] += dt * 1.4f; peak[i] -= fall[i] * dt;
            if (levels.bands[i] >= peak[i]) { peak[i] = levels.bands[i]; fall[i] = 0; }
        }
        bands.row(0, levels.bands); peaks.row(0, peak);
        clock += dt;
        if (clock >= kStep) { clock = fmodf(clock, kStep); row = (row + 1) % kRows; }
        waves.row(row, levels.wave);
    }

    void draw(const AnalysisFrame&, Rectangle area) override {
        if (!ready) return;
        set(shader, "time", time); set(shader, "bass", levels.bass);
        set(shader, "beat", beat); set(shader, "row", float(row));
        BeginShaderMode(shader);
        SetShaderValueTexture(shader, GetShaderLocation(shader, "bands"), bands.tex);
        SetShaderValueTexture(shader, GetShaderLocation(shader, "peaks"), peaks.tex);
        SetShaderValueTexture(shader, GetShaderLocation(shader, "waves"), waves.tex);
        quad(area);
        EndShaderMode();
    }

private:
    bool ready = false;
    Shader shader{};
    DataTexture bands, peaks, waves;
    Levels levels;
    float peak[kBandCount] = {}, fall[kBandCount] = {}, time = 0, beat = 0, clock = 0;
    int row = 0;
};
} // namespace
std::unique_ptr<View> makeGlassSkyline() { return std::make_unique<GlassSkyline>(); }
} // namespace av
