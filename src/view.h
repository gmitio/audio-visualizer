// Anything that draws from audio implements View. Uses raylib for drawing.
#pragma once
#include "analysis_frame.h"
#include "raylib.h"

namespace av {

class View {
public:
    virtual ~View() = default;
    virtual const char* name() const = 0;
    // Once per drawn frame, BEFORE BeginDrawing. Do simulation and any
    // offscreen work (BeginTextureMode, UpdateTexture) here, because raylib
    // cannot nest render targets. `area` is where draw() will be asked to paint;
    // it can change at any time (window resize, skin change).
    virtual void update(const AnalysisFrame& f, float dt, Rectangle area) = 0;
    // Inside BeginDrawing. Paint only inside `area`.
    virtual void draw(const AnalysisFrame& f, Rectangle area) = 0;
};

} // namespace av
