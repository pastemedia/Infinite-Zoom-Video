# Omega Infinite Zoom Studio

Native C++20 / Qt 6 studio for creating endless infinite-zoom loops and one-way camera journeys through nested raster and SVG artwork, previewing locally, and rendering offline.

> **Status:** Release `6.1.0` (pre-release qualification notes below). Licensed under the [GNU General Public License v3.0](LICENSE). See [ARCHITECTURE.md](ARCHITECTURE.md), [BENCHMARKS.md](BENCHMARKS.md), [TESTING.md](TESTING.md), [ROADMAP.md](ROADMAP.md), [THIRD_PARTY.md](THIRD_PARTY.md), [CHANGELOG.md](CHANGELOG.md), and the [6.0.1 audit](docs/AUDIT-6.0.1.md). An offline illustrated guide is available in [docs/Handbook.html](docs/Handbook.html) (and from **Help** in the editor).

---

## Quick Start

### Windows x64 (Offline Installer)

Download the unsigned per-user [OmegaZoom-6.0.1-Windows-x64.msi](https://github.com/pastemedia/Infinite-Zoom-Video/raw/refs/heads/windows-x64/OmegaZoom-6.0.1-Windows-x64.msi) and verify [its SHA-256 checksum](https://github.com/pastemedia/Infinite-Zoom-Video/blob/windows-x64/OmegaZoom-6.0.1-Windows-x64.msi.sha256) with `Get-FileHash` in PowerShell.

- Includes Qt, image codecs, runtime DLLs, FFmpeg, FFprobe, DejaVu Sans Bold, and seven demo projects. No network access or extra setup is required.
- Silent install: `msiexec /i OmegaZoom-6.0.1-Windows-x64.msi /qn`.
- Save personal projects outside the installation directory and back up existing projects before upgrading. (Install 6.0.1 directly over 2.8.0 if an earlier build failed to launch.)

### Build on Linux

Install a C++20 compiler, CMake 3.22+, Ninja, Qt 6.4+ (`Core`, `Gui`, `Widgets`, `Svg`, `OpenGLWidgets`), `libarchive` with ZIP support, `libwebp`, and `ffmpeg`/`ffprobe` on `PATH`. On Debian/Ubuntu:

```sh
sudo apt-get install qt6-base-dev libqt6opengl6-dev libgl-dev qt6-svg-dev libarchive-dev libwebp-dev ffmpeg
cmake --preset release
cmake --build --preset release
ctest --preset release
build/release/omegazoom examples/Journey.ozm
```

- **Sanitizer build (ASan + UBSan):** `cmake --preset linux-asan && cmake --build --preset linux-asan && ASAN_OPTIONS=detect_leaks=0 ctest --preset linux-asan -R '^(core|validate)$'`.
- **Debian/Ubuntu `.deb` package:** `packaging/linux/package-deb.sh build/release dist` (includes desktop launcher, vector icon, and AppStream metadata).

### Build on macOS (Apple Silicon)

```sh
brew install cmake ninja qt@6 libarchive webp ffmpeg
cmake --preset macos -DCMAKE_PREFIX_PATH="$(brew --prefix qt@6);$(brew --prefix libarchive);$(brew --prefix webp)"
cmake --build --preset macos
ctest --preset macos
```

### Build on Windows x64

Use a Visual Studio 2022 x64 Developer PowerShell with the C++ workload, Qt 6.8+ MSVC x64, Git, CMake 3.22+, and Ninja. Set `CMAKE_PREFIX_PATH` to Qt and `VCPKG_ROOT` to a bootstrapped vcpkg checkout:

```powershell
cmake --preset windows
cmake --build --preset windows
ctest --preset windows
build/windows/omegazoom.exe examples/Journey.ozm
```

For the full offline MSI with bundled encoders, see [packaging/windows/README.md](packaging/windows/README.md).

---

## Core Workflows

### 1. Projects, Scenes, and Portals

- **Start:** Press `Ctrl+N` for a new project, drag local PNG, JPEG, WebP, or SVG artwork onto the canvas, or open a bundled demo (**Open demo**, or browse recent projects with `Ctrl+Shift+O`).
- **Command Palette (`Ctrl+P`):** Open **View → Command palette…** to search and trigger any editor action or shortcut from the keyboard.
- **Scene browser:** Search scenes by name or step number, reorder with the up/down arrows, and remove route steps after confirmation. Reused artwork shares fit, overlays, exposure, warmth, contrast, gamma, and saturation across routes.
- **Portal placement:** Select a parent scene and drag the cyan box to position the next scene, drag its lower-right corner to resize, or press arrow keys to nudge. Press `F` to return to placement mode. Use **Shape / smooth mask** or double-click/right-click gold vertices to edit polygon masks (3–64 points enclosing the portal center).
- **Automatic portal alignment (`Ctrl+Shift+A`):** Compares isolated parent/child scenes (8–95% upright crop) with Overlay and Difference views, optional feather suggestion, and midpoint blend preview.
- **Perspective quads & edge color matching (`Ctrl+Shift+P`):** Fit tilted four-corner openings, run guided feature registration (**Show points → Fit matched points**), inspect per-border RGB differences (**Edge map**), and apply linear-light RGB seam gains.
- **Automatic journeys & branching (`Ctrl+Shift+J`, `Ctrl+G`):** Build an automatic route from ordered artwork, branch sequences with independent placements, add up to 8 leaf side-portals (**Journey → Portal destinations**), splice routes in **Route map**, or combine two routes side-by-side (**Journey → Split-screen cameras**).

### 2. Camera Motion, Spatial Paths, and Depth Planes

- **Endless camera loops (`Ctrl+Shift+K`):** Configure 1–12 inward or outward loop cycles with cyclic pan, zoom pulse, roll, and per-overlay parallax depths. Use **Compare parallax** for an interactive split-divider preview and **Journey → Optimize loop** to score boundary continuity.
- **Camera studio & Bézier graphs (`Ctrl+Shift+D`, `Ctrl+K`):** Keyframe pan, zoom stops, and roll with editable incoming/outgoing Bézier handles, speed ramps, and presets. Seek keys with `Alt+Left`/`Alt+Right`.
- **Spatial paths, 3D rig, & weather (`Ctrl+Shift+L`):** Author independent Camera and Target 3D paths across four synchronized views (Front, Top, Side, Perspective) with Bézier flow, autofocus, dolly zoom, 59 animated motion presets, aperture/focus blur, lens distortion, anamorphic stretch, handheld damping, and weather effects (fog, rain, snow, dust, shafts of light, shade).
- **Layered depth & relief planes:** Open **Layer stack → Plane & mesh** to position, tilt, drift, shadow, and deform overlays on a 3×3 relief grid (2–9 total planes, occlusion ordered by stack).

### 3. Timed Video Overlays, Masks, Captions, and Audio

- **Video layers (`Ctrl+Shift+V`):** Add up to 4 silent H.264 MP4 or VP9 WebM overlays (up to 30 s, 128 MiB, 4K each) on the timeline. Drag to move, drag edges to trim (hold `Shift` to snap), drag gold tabs for Cut/Fade/Slide/Wipe/Zoom transitions, or double-click to edit.
- **Video motion & appearance:** Animate position, fit, opacity, and multi-turn spin (`±1440°`) with Smooth, Linear, Ease in, Ease out, and Hold curves. Crop, rotate, color-grade, blend (Normal, Multiply, Screen, Overlay, Darken, Lighten, Difference), chroma-key with eyedropper and spill suppression, and save/load local `.ozlook` presets.
- **Multi-mask rotoscoping & tracking:** Combine up to 4 masks per clip (Add, Subtract, Intersect) using Ellipse, Rounded, Diamond, or cubic Bézier polygons with independent animated handles, expansion (`±25%`), inversion, animated opacity, directional feather ramps, and built-in position/rotation/scale motion tracking.
- **Captions (`Ctrl+T`):** Add Static, Fade, Rise, Pop, or Reveal timed captions. Move or trim purple caption bars directly on the timeline.
- **Dual-track WAV narration (`Ctrl+M`, `Ctrl+Shift+M`):** Mix up to two local mono/stereo PCM WAV tracks (8–192 kHz, up to 128 MiB) with trim, delay, gain, fades, peak/clipping waveform display, and audio-clocked preview.

### 4. Local AI & Offline Synthesis

All inference runs offline in isolated worker processes using hash-verified local models:

- **Estimate photo depth / Three-plane photo:** Separates artwork into 2–9 depth planes with feathered cutouts and texture-reconstructed backgrounds.
- **Select or remove subject:** Semantic segmentation across 20 categories (plus any detected foreground) with interactive mask editing and patch-based background reconstruction.
- **Generate intermediate scene / Expand artwork:** Synthesizes perspective-aware bridge frames or outward border expansions while preserving source artwork.

### 5. Preview, Performance, and Workspaces

- **Workspaces:** Switch layouts via `F6` (Edit), `F7` (Arrange), `F8` (Preview), or save custom layouts under **View → Workspaces**. Press `F11` for full-screen preview.
- **Adaptive preview & parallel CPU rendering:** Choose **Auto**, fixed proxy, or **Full** resolution. Pure-C++ pixel stages (aperture focus blur, lens distortion, linear-light blending, grading, motion-blur accumulation) run across a deterministic thread pool (`OZ_RENDER_THREADS` overrides thread count) with bit-identical output. Draft JPEG decoding accelerates large upright photos up to 32 MP. Timeline caching holds up to 96 MiB (**View → Clear preview frames**).
- **OpenGL acceleration:** Toggle **View → OpenGL preview** (session-only) or **Journey → Render exports with OpenGL**. OpenGL composites eligible artwork layers in linear light via a shared texture stack; wide blur, shadows, grading, and video encoding remain on CPU. Inspect diagnostics under **Help → Performance report** and **Help → Benchmark preview**.
- **Motion blur:** Choose **Blur 90°**, **180°**, or **360°** (4-sample linear-light temporal averaging; skipped during proxy playback for smoother scrubbing).

---

## Export, Batch Delivery, and CLI

### Output Profiles

- **Video:** `720p-mp4`, `1080p-mp4`, `2160p-mp4` (H.264/AAC), `720p-webm`, `1080p-webm`, `2160p-webm` (VP9/Opus), `prores-422`, `8k-prores` (ProRes 422 10-bit MOV), `alpha-4444` (ProRes 4444 with alpha, timed video/captions only).
- **Image sequences:** `png-sequence` (project resolution), `8k-png` (up to 7680×4320 or 5760×5760 square).
- **Unified Export dialog & live status bar:** Press `Ctrl+E` to pick profile, destination, direct FFmpeg streaming vs. resumable PNG checkpoints (with live disk estimate), CPU worker count (`1–8`), OpenGL rendering, and MP4 encoder in one dialog, or enqueue in-memory snapshots with **Queue render**. Active exports show live progress, fps, and ETA in the status bar. Use `Ctrl+Shift+E` for multi-route/multi-profile batch folders with `batch.json` reports.
- **Encoders, streaming, & parallel workers:** Automatic 4K MP4 tries NVIDIA NVENC, Intel Quick Sync, and AMD AMF before software fallback; override in the Export dialog or via `--nvenc`, `--qsv`, `--amf`, `--cpu-encode`. Pass `--stream` to pipe raw frames straight to FFmpeg stdin with zero PNG scratch I/O (not resumable). CPU exports automatically dispatch frames across up to 4 isolated worker processes (`--jobs 1..8`) with bit-exact output parity.

### Headless CLI

```sh
omegazoom --version
omegazoom --help
omegazoom validate --project examples/InfiniteBook.ozm
omegazoom inspect --project examples/Journey.ozm --json
omegazoom align --project examples/Canal.ozm --step 1
omegazoom journey --project examples/Canal.ozm --out Automatic.ozmp
omegazoom expand --project examples/Window.ozm --step 2 --out Expanded.ozmp
omegazoom template --project examples/Window.ozm --out Window.ozt
omegazoom apply-template --project examples/Window.ozm --template examples/Harbor.ozt --out Harbor.ozmp
omegazoom render --project examples/Journey.ozm --preset 1080p-mp4 --out journey.mp4
omegazoom render --project examples/Journey.ozm --preset 1080p-mp4 --out journey.mp4 --stream --jobs 4
omegazoom render --project examples/Five.ozm --preset png-sequence --out frames --resume
omegazoom batch --project examples/Five.ozm --presets 720p-mp4,1080p-webm --all-routes --out deliveries --stream
omegazoom package --project examples/InfiniteBook.ozm --out book.ozmp
omegazoom unpack --project book.ozmp --out restored.ozm
```

- Pass `--gpu` to enable OpenGL artwork rasterization during CLI renders, `--stream` to pipe video presets directly into FFmpeg without PNG checkpoints, `--jobs N` (`1..8`) to control parallel CPU worker processes, and `--control path.txt` (`pause`, `run`, or `cancel`) for cooperative job control.
- Outputs JSON lines on stdout and errors on stderr. Exit codes: `0` success, `2` project/arguments, `3` asset, `4` preset, `5` cancelled, `6` storage/package, `7` render/encode.
- See [sdk/README.md](sdk/README.md) for `.ozfx` motion recipes and the optional Python wrapper (`sdk/omega.py`).

---

## Recovery, Packaging, and Limits

- **Project files & recovery:** Projects live in `project.json` with relative asset links. Saves are atomic (`QSaveFile`) and preserve `project.json.bak` plus versioned backups on schema upgrades. Autosaves and pre-save snapshots share a rolling 30-file history under Omega's prefixed naming; interrupted GUI sessions prompt recovery on relaunch. Use **Package** (`.ozmp`) to bundle all assets into a content-hashed archive before moving machines.
- **Asset limits:** Up to 32 MP per raster (up to 256 MP for normal-orientation JPEGs via regional decoding); 128 MiB per WebP, WAV, video clip, or portable asset; constrained 2 MiB SVG subset (shapes, groups, paths, gradients only—scripts, styles, embedded images, and external references are rejected; convert text to paths).
- **Project limits:** Canvas presets `1920×1080`, `1080×1920`, `1080×1080` (up to 3840 per side, 8.29 MP); 24, 25, 30, or 60 fps; up to 4096 steps per route; up to 4 video layers and 2 WAV tracks. Uncompressed 8K PNG sequences require ~7.5 GiB/s at 60 fps—budget scratch space accordingly.
- **Pre-release notice:** Commercial redistribution, code signing, third-party codec/weight clearance, physical GPU qualification, accessibility, and low-memory targets still require qualification (see [ROADMAP.md](ROADMAP.md) and [THIRD_PARTY.md](THIRD_PARTY.md)).
