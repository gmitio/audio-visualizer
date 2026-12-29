# Audio Visualizer 0.4

A skinned MP3, WAV and FLAC player with live spectrum, waveform and waterfall panels and
three visualizations. C++17, raylib 6.2 (drawing), miniaudio 0.11.26 (sound).

## Run
- Windows x64: `audio-visualizer.exe`. It is not code signed, so Windows may warn the first time.
- Linux x64: `./audio-visualizer` (glibc 2.27 or newer, X11 or XWayland). Eject and Add use
  zenity or kdialog; dropping files on the window always works.

Mouse: drag a title bar to move the window, double-click it to roll the panel up. Click the three
lines at the top left to change the finish, a view to change how it draws, the clock for time remaining.
Pick a visualization from the VISUAL menu, and double-click the picture for full screen. The wheel changes volume.

The playlist and the current track come back the next time you start the app. They are saved in
`~/.config/audio-visualizer/playlist.m3u8` on Linux and `%APPDATA%\audio-visualizer\playlist.m3u8` on Windows.

| Key | Action | Key | Action |
|---|---|---|---|
| Z X C V B | previous, play, pause, stop, next | O | open files |
| Space | play / pause | Left / Right | seek 5 s |
| Up / Down | volume | Ctrl+D | window size |
| 1 | analysis panels | 2 3 4 | visualizations |
| M | visualization menu | F11 | full screen visualization |
| T, W | test tone, test sweep | | |

Command line: files, `--view 0-3`, `--scale 1-6`, `--finish 0-2`, `--tone`, `--sweep`, `--no-sound`, `--shot OUT.png --after SECONDS`.

## Build
    cmake -B build && cmake --build build -j && ctest --test-dir build
- Linux packages: `libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev`
- Windows from Linux: add `-DCMAKE_TOOLCHAIN_FILE=mingw.cmake` (needs `g++-mingw-w64-x86-64`)
- Raspberry Pi: add `-DOPENGL_VERSION="ES 3.0"` (needs `libgles-dev`). Not yet tried on a real Pi.

## How it fits together
    AudioEngine -> Analyzer -> AnalysisFrame -> View (spectrum, waterfall, waveform, visuals/...)
- `src/audio_engine.*` playback; decoding on its own thread. `src/analyzer.*` numbers only.
- `src/view.h` the interface for anything drawn. `src/views.h` has `ViewStyle`: a skin sets colors,
  frequency range and whether views draw their own labels with `setViewStyle`.
- `skin/` the player window (`PlayerSkin`), its layout, playlist and file dialogs. `skin/main.cpp` starts the app.
- `src/main.cpp` a plain test window for the bigger, more detailed views. Build it with `--target av_plain`.
- `visuals/` Glass Skyline, Inkwhirl, Echo Tunnel.

Analysis: 4096-point FFT, Hann window, 0 dB = full-scale sine. Views see the sound before the volume control.

## License
MIT, see `LICENSE`. The libraries in `third_party/` keep their own licenses:
`third_party/raylib/LICENSE` and `third_party/miniaudio/LICENSE`.
