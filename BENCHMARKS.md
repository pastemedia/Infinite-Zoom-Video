# Development results

Local Linux x86-64 cloud host, Debian 13, GCC 14.2, Qt 6.8.2, four CPU quota cores and 16 GiB container memory limit. Matching Debian development headers were extracted to temporary storage. The CMake run used a local dependency provider for split Qt headers and runtime libraries. The normal Windows dependency and installation paths were not exercised.

All three release CTest cases passed. The separate integration suite passed for raster, SVG, bundle validation, worker termination, corrupt checkpoint repair, stale snapshot rejection and missing files. Core tests include a 1,000-step route, affine handoff below 0.1 px, and a 3,072 × 1,728 uniform tile fixture with every scaled output pixel checked.

| WebM/VP9 fixture | Dimensions | Frames at 30 fps | Duration | Worker elapsed |
|---|---|---:|---:|---:|
| Journey, ten SVG scenes | 1920 × 1080 | 900 | 30 s | 153.7 s |
| InfiniteBook, three recurring SVG scenes | 1920 × 1080 | 300 | 10 s | 54.0 s |
| Five, five SVG scenes | 1920 × 1080 | 300 | 10 s | 59.7 s |
| Five with 15-second duration | 1280 × 720 | 450 | 15 s | 46.3 s |

The first pair used an earlier development build of the same camera/renderer. The latter pair ran after the tile and interface changes. Jobs overlapped with other work. Times include checkpoint rendering, encoding and output checks. These are observations from one machine, not performance guarantees.

A separate FFprobe pass confirmed each frame count, codec, rate, duration and dimensions. Decoding InfiniteBook to 320 × 180 RGB yielded a mean absolute channel difference of 8.02 across the seam, compared with 7.03 and 7.98 across the two adjacent intervals on a 0–255 scale. The synthetic unencoded loop test also verifies equivalent endpoint poses and different first and last frames. Human review is still required for release.

No measurements yet establish peak RAM, 4 GB compatibility, sustained interactive preview fps on reference Windows hardware, 4K readiness or novice usability.

## Windows 0.2.0 offline MSI

[Native installer test on Windows Server 2022](https://github.com/pastemedia/Infinite-Zoom-Video/actions/runs/52588759478) passed for the [distribution commit](https://github.com/pastemedia/Infinite-Zoom-Video/tree/0961adca65b1af64898224c8e5ea58879299eb6f).

- MSI SHA-256 was `3da6c7737f79f65062f0e057210cab2f8e4f6df8bac0a52a2a5f96074379da3c`. The x64 embedded cabinet matched the 160 staged files. A recursive import scan found 35 bundled runtime DLLs at the root, plus three Qt plugins in subdirectories.
- The runner limited PATH to Windows system folders, removed Qt environment overrides, installed per user, verified file hashes and the Start menu shortcut, opened the native GUI, edited portal scale, checked undo/redo, packaged and unpacked the demo and verified a 300-frame 1280 × 720 VP9 export. The render worker reported 30.951 seconds for this 10-second project.
- The Windows Installer repair test restored a missing executable. Uninstall removed the app and shortcut and preserved the separate user project.
- A separate Wine 10 check on Linux verified install, hashes, offscreen Qt UI and WebM export. Its default Windows display driver does not implement the WcsCreateIccProfile call used by Qt. Use real Windows for normal interactive use.
- No test required a network service at application runtime. The GitHub runner itself had network connectivity. Fully disconnected retail Windows desktop testing remains outstanding.

## 1.9.0 color and output comparison

On the Linux cloud host, the release worker exported a two-second copy of Window at 1920 × 1080 and 30 fps with exposure 0.7 and warmth 0.2 on the Window scene. The last progress message for png-sequence reported 18,884 ms for 1.8.1 and 7,315 ms for 1.9.0. All 60 PNG files were byte-identical. The manifest differs because the renderer version changed. This single pair of runs measures rendering and PNG writing on this fixture. It excludes video encoding and does not predict speeds on other machines.

The OpenGL preview test passed on a virtual X display using software Mesa. The test verifies caption compositing in the framebuffer and does not establish hardware acceleration performance.

## 2.0.0 preview and mixing checks

On the Linux cloud host with Xvfb and software Mesa the masked Window demo at frame 1 had a sampled mean absolute RGB difference of 0.43 on an 8-bit scale between GL and CPU. The playback probe showed 10 frames and skipped 10 under concurrent integration load. This exercises graphics functionality and provides no evidence of a hardware speedup.

A two-second stereo fixture was packaged by the installed Windows app under Wine and exported to H.264/AAC. The decoded channel check passed left-only, overlapping, right-only and silent intervals. The mix test uses deterministic noise for measurement.

## 2.1.0 video and OpenGL checks

Using software Mesa and a virtual display, a 384 × 216 Window project with a silent H.264 layer and 180° shutter exported 24 PNGs through the OpenGL worker. A second run without display access logged CPU fallback and completed 24 PNGs. The preview check measured a sampled mean absolute error of 0.96 per 8-bit RGB channel. Proxy playback displayed 10 frames and skipped 8 before the check stopped. The proxy bypasses shutter sampling during playback. These results do not measure a physical GPU.

The installed Windows app under Wine imported the packaged video layer and produced a 72-frame 1080p H.264 export with motion blur and captions. FFprobe reported 3.0 seconds.

## 6.1.0 parallel CPU renderer and multi-worker streaming export

Measured on a 4-core Linux x86-64 VM (Ubuntu 24.04, GCC 13, Qt 6.4.2, Release build, software libx264/AAC via FFmpeg). These are single-machine observations, not cross-platform performance guarantees or release targets.

### Interactive CPU preview (`tests/preview_bench.py`, 960 × 540, 12 warm frames, median of 3 runs)

| Fixture | Baseline (single-thread) | Parallel CPU pool | Speedup | Frame SHA-256 parity |
|---|---:|---:|---:|---|
| Focus (aperture blur + optics) | 114.74 ms | 75.42 ms | 1.52× (−34.3%) | Bit-exact match |
| Endless | 65.10 ms | 64.73 ms | 1.01× | Bit-exact match |
| Orbit | 128.58 ms | 128.10 ms | 1.00× | Bit-exact match |
| Feather | 62.51 ms | 62.88 ms | 0.99× | Bit-exact match |
| Perspective | 36.32 ms | 38.62 ms | 0.94× | Bit-exact match |

### 720p H.264 `--stream` export (baseline single-worker vs. default 4-worker `FramePool`)

| Fixture | Frames | Baseline (`--jobs 1` / pre-pool) | Parallel (`--jobs 4`) | Speedup |
|---|---:|---:|---:|---:|
| Orbit (`examples/Orbit.ozm`) | 300 | 42.15 s | 18.11 s | 2.33× (−57.0%) |
| Endless (`examples/Endless.ozm`) | 300 | 27.33 s | 17.58 s | 1.55× (−35.7%) |
| Journey (`examples/Journey.ozm`) | 900 | 37.69 s (`--jobs 1`) | 31.74 s | 1.19× (−15.8%) |

PNG sequence parity check on `examples/Window.ozm` (150 frames): 150/150 PNG files were byte-identical between `--jobs 1` and `--jobs 4` (including sRGB color-space chunks). Hardware GPU drivers, physical Windows 4 GB machines, and 4K/8K sustained throughput remain separate qualification targets.

