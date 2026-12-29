// The three analysis views.
#pragma once
#include "view.h"
#include <vector>

namespace av {

// Look of the views. A skin fills one in and calls setViewStyle at any time.
struct ViewStyle {
    bool  labels = true;              // axis text and grid lines
    bool  readouts = true;            // peak and mouse readouts in the spectrum
    float lowHz = 20, highHz = 20000; // log axis shared by spectrum and waterfall
    Color back{8, 11, 14, 255}, grid{34, 44, 52, 255}, text{140, 160, 170, 255};
    Color waveL{90, 230, 140, 255}, waveR{90, 180, 255, 255};
    Color ramp[7] = {{6, 8, 16, 255}, {24, 24, 92, 255}, {20, 92, 150, 255}, {24, 170, 120, 255},
                     {190, 210, 50, 255}, {250, 150, 40, 255}, {255, 245, 220, 255}};  // quiet to loud
};
void setViewStyle(const ViewStyle& s);
const ViewStyle& viewStyle();

float axisHz(float x01);              // 0..1 across a view -> Hz
float axisX(float hz);                // Hz -> 0..1 across a view
Color levelColor(float v01);

class SpectrumView : public View {
public:
    const char* name() const override { return "Spectrum"; }
    void update(const AnalysisFrame& f, float dt, Rectangle area) override;
    void draw(const AnalysisFrame& f, Rectangle area) override;
private:
    std::vector<float> level, hold;   // one per pixel column, 0..1
};

class WaveformView : public View {
public:
    const char* name() const override { return "Waveform"; }
    void update(const AnalysisFrame&, float, Rectangle) override {}
    void draw(const AnalysisFrame& f, Rectangle area) override;
};

class WaterfallView : public View {
public:
    static constexpr int kCols = 1024, kRows = 1024;
    static constexpr float kRowsPerSecond = 60;
    ~WaterfallView() override;
    const char* name() const override { return "Waterfall"; }
    void update(const AnalysisFrame& f, float dt, Rectangle area) override;
    void draw(const AnalysisFrame& f, Rectangle area) override;
private:
    Texture2D tex{};
    int head = 0;                     // row that holds the newest line
    float due = 0;
};

} // namespace av
