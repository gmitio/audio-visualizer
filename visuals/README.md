# Visualizations for the desktop app

`#include "visuals.h"`, compile the three .cpp files, and call `av::makeVisuals()` for all three views.

- Include paths needed: this folder, `../interface`, raylib (including rlgl.h). C++17.
- GPU data loads on the first `update()`, so the window must exist by then. Destroy the views before `CloseWindow()`.
- Offscreen passes happen in `update()`. `draw()` stays inside its area.
- `kit.h` evens out loudness, so quiet recordings still fill the picture. It reads `bands`, `waveL/R` and `beat` from the frame.
- Built and run on Linux x64 with raylib 6.2. Windows and Raspberry Pi are not tested yet.
