// The three full-window visualizations. Each is an av::View.
// Create them any time; they load their GPU data on the first update(),
// so a window must exist by then. Destroy them before CloseWindow().
#pragma once
#include <memory>
#include <vector>
#include "view.h"

namespace av {
std::unique_ptr<View> makeGlassSkyline();
std::unique_ptr<View> makeInkwhirl();
std::unique_ptr<View> makeEchoTunnel();

inline std::vector<std::unique_ptr<View>> makeVisuals() {
    std::vector<std::unique_ptr<View>> v;
    v.push_back(makeGlassSkyline());
    v.push_back(makeInkwhirl());
    v.push_back(makeEchoTunnel());
    return v;
}
} // namespace av
