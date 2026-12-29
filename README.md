# Omega Infinite Zoom Studio

Native C++20 / Qt 6 development build. Create a finite camera journey through nested artwork, preview the result and render offline. This repository contains the editor, command-line worker, tests, original examples, Windows CI configuration and Windows installer source. It is pre-release software. See [verification](BENCHMARKS.md) and [remaining release work](ROADMAP.md).

## Install on Windows x64

[Download the offline MSI](https://github.com/pastemedia/Infinite-Zoom-Video/raw/refs/heads/windows-x64/OmegaZoom-0.2.0-Windows-x64.msi) and [its SHA-256 checksum](https://github.com/pastemedia/Infinite-Zoom-Video/blob/windows-x64/OmegaZoom-0.2.0-Windows-x64.msi.sha256). Verify with Get-FileHash in PowerShell. Double-click the MSI and open **Omega Infinite Zoom Studio** from Start. The installer is per-user and unsigned. Windows may show an unknown publisher warning. It includes Qt, image codecs, runtime DLLs, FFmpeg, FFprobe and three demo projects. No additional downloads or setup are required.

For a silent install use `msiexec /i OmegaZoom-0.2.0-Windows-x64.msi /qn`. Personal projects should be saved outside the installation folder. For an upgrade, uninstall any earlier development build first.

## Try the editor

Launch `omegazoom` in the repository root or pass a project directory as the first argument. Choose **Open demo → Journey**, then **Play**. For a recursive project open **InfiniteBook** and select **Check loop**.

1. Select **New**, choose the canvas and use **Import artwork**. The route follows the file dialog order. Move selections up or down as needed.
2. Select a parent in the left list. Drag the cyan box to position the following scene. Drag the lower-right corner to resize, or drag right from outside the box to replace it. The width and height use the same fraction of their respective canvas dimensions. The final scene has no outgoing portal in forward mode.
3. Use **Mid X**, **Mid Y** and **Rotation** to change the midpoint of a camera move. Choose a transition. Feather is in project pixels. Polygon points are normalized inside the portal and must enclose its center. Use `[]` to reset a mask.
4. Set duration and fps. Weight zero assigns time by log magnification. A positive weight replaces that segment's automatic weight. Hold is in seconds at the start of a step. A ping-pong journey spends half its duration on each leg.
5. Press **Space** for playback. Click the segment strip or scrub below it to seek. Press **F** to return to placement. **Branch** duplicates the current sequence with independent placements. Reused artwork shares fit, overlays, exposure and warmth across routes. Double-click a child in **Route connections** to jump to it.
6. Save with **Ctrl+S**. Open the resulting folder's project.json to edit. Use **Package** to embed assets in a new .ozmp file before moving to another PC. Opening a package extracts it alongside the archive into a new .ozm folder.
7. **Ctrl+E** starts a separate worker. Use a fresh output filename for WebM or a fresh directory name for PNG. Leave the scratch folder beside the output while exporting. Cancel preserves committed checkpoints. Reselect the same destination to resume a matching job.

Other shortcuts include Ctrl+N, Ctrl+O, Ctrl+I, Ctrl+Shift+S, Ctrl+Z, Ctrl+Shift+Z and Delete. The right inspector scrolls.

## Build on Windows x64

Use a Visual Studio 2022 x64 Developer PowerShell with the C++ workload, Qt 6.8.2 MSVC x64, Git, CMake 3.22+ and Ninja. Set CMAKE_PREFIX_PATH to the Qt installation and VCPKG_ROOT to a bootstrapped vcpkg checkout. The CI workflow shows the pinned checkout. Qt is installed separately from the manifest dependencies.

```powershell
cmake --preset windows
cmake --build --preset windows
ctest --preset windows
build/windows/omegazoom.exe examples/Journey.ozm
```

Ensure the Qt bin directory is on PATH for development tests. The MSVC CI artifact is for source compatibility and excludes the encoder. For the complete offline MSI, use the [Windows packaging guide](packaging/windows/README.md). The cross-build ships a dedicated FFmpeg configuration with its own VP9 encoder and probe.

## Build on Linux

Install a C++20 compiler, CMake, Ninja, Qt 6.5+ base and SVG development packages, libarchive with ZIP support, libwebp, and FFmpeg with ffprobe on PATH. On Debian 13 the development packages include qt6-base-dev, qt6-svg-dev, libarchive-dev and libwebp-dev.

```sh
cmake --preset release
cmake --build --preset release
ctest --preset release
build/release/omegazoom examples/Journey.ozm
```

## Headless operations

```sh
omegazoom inspect --project examples/Journey.ozm --json
omegazoom validate --project examples/InfiniteBook.ozm
omegazoom render --project examples/Journey.ozm --route main --preset 1080p-webm --out journey.webm
omegazoom render --project examples/Five.ozm --preset 720p-webm --out small.webm
omegazoom render --project examples/Five.ozm --preset png-sequence --out frames --resume
omegazoom package --project examples/InfiniteBook.ozm --out book.ozmp
omegazoom unpack --project book.ozmp --out restored.ozm
```

The CLI emits JSON lines on stdout and errors on stderr. Exit codes are 0 success, 2 project/arguments, 3 asset, 4 preset, 5 cooperative cancellation, 6 storage/package, 7 rendering/encoding. A forced process kill returns the OS termination status.

## Projects and recovery

The project folder stores version 1 JSON and a previous-save backup. Relative source references resolve from the JSON file's directory. External files stay in place. Autosaves run every minute while dirty, retaining ten. A saved project offers a newer recovery snapshot on reopen. Before first save, recovery files are under the application's local data folder in a project-specific autosave directory. Open an autosave JSON manually and use Save as. For manual recovery of project.json.bak, copy it over a damaged project.json after preserving both files.

A job stores a snapshot, hashes and a checksum per committed PNG. A checkpoint commits every 60 frames and at the end. A video becomes visible at the destination after FFprobe checks and first/last seek tests. If settings, sources or the renderer change, start a new destination. Keep backups and use trusted local projects. The editor decodes assets in process.

## Limits of this build

- 32 million source pixels per raster. WebP files and portable assets have a 128 MiB limit. SVG uses a constrained 2 MiB subset with shapes, groups, paths and gradients. Convert text to paths. Scripts, embedded images, stylesheets and external references are rejected.
- Canvas presets are 1920×1080, 1080×1920 and 1080 square. WebM profiles fit the long edge to 1920 or 1280 with even dimensions. PNG sequences use project pixels. Frame rates are 24, 25 or 30 fps. No soundtrack is generated.
- A route has up to 4096 steps. Each frame draws up to 16 visible levels. An illustrated loop works best with nested portals well below full size. Large rotation can reveal the backdrop. Review the rendered transition visually.
- This is a developer build. Installation, commercial redistribution, accessibility and low-memory targets still require qualification.
