# Verification

Run the CMake build and CTest commands in README.md. The test runner uses native C++ assertions that also run in Release mode. The editor smoke test uses the Qt offscreen platform, opens the ten-scene example, checks that a frame rendered, changes a portal scale and verifies undo and redo against the project JSON.

For integration tests install Python 3, FFmpeg with PNG, JPEG, WebP and VP9 support, and FFprobe. Run from the repository root. Replace the executable path on Windows.

```sh
python tests/integration.py build/release/omegazoom
python tests/alignment.py build/release/omegazoom
python tests/advanced.py build/release/omegazoom
python tests/export.py build/release/omegazoom build/export-qualification
```

The advanced suite requires libopus, AAC and libopenh264 or libx264 support in FFmpeg. It verifies H.264/AAC, fast start, portrait MP4 and refusal to overwrite a completed video. It tests key ordering, caption timing, WAV packaging, decoded audio duration and cooperative export controls. Use a fresh qualification destination. Integration tests use temporary files, kill their own worker, damage a saved PNG, reject a changed snapshot, resume the unchanged job, count the resulting frames, test portable packages, try path traversal entries and check missing asset errors. Export qualification takes several minutes and needs scratch space.

Before a release, repeat on clean Windows x64 installations. Include disconnected install, 4 GB and 8 GB machines, Unicode paths, missing codecs, long projects, disk exhaustion, forced termination during autosave, locked output, corrupt image and SVG files, upgrade/repair/uninstall and non-admin operation. Check resource peaks and frame timing. Review all transitions in motion and by frame stepping. Have a new operator complete the ten-image workflow without CLI help. Record platform, build ID, test results, and reproduction steps for each failure.

## Offline installer check

See [Windows packaging](packaging/windows/README.md) for the native PowerShell test. Run it only on a disposable clean profile. The distribution workflow runs against the published MSI on the windows-x64 branch. The independent main branch workflow checks MSVC compatibility and does not create the distribution package.

## Installed export qualification

Run **Windows installed export qualification** from GitHub Actions. The workflow uses two disposable Windows Server 2025 runners. It pins the 6.0.0 distribution commit and MSI digest independently of the development branch. Update both pins and the installation path together when qualifying a new MSI.

Each runner installs the MSI, packages and reopens a demo in a Unicode path, exercises the editor at 150% Qt scale, renders Journey as 1080p H.264 MP4 or InfiniteBook as 1080p VP9 WebM to another Unicode path and probes its frame count, frame rate and duration. InfiniteBook also checks the two frames on either side of the loop with the installed decoder. The workflow saves an editor screenshot, frame progress and a JSON report, then removes the installation. The reports measure peak committed memory for the Python harness and all its descendants in a 4 GiB Windows Job Object. This limit excludes Windows itself. It does not reproduce a physical 4 GB PC or a disconnected network.

For a local run with the same MSI already installed on a disposable Windows x64 system, use 64-bit Python 3.11+ from a directory without an existing evidence folder. Run one demo per fresh working directory.

```powershell
python tests/installed.py "$env:LOCALAPPDATA\Programs\OmegaInfiniteZoom\6.0.0" Journey
```

## Narration monitoring

CTest exercises delayed, trimmed and looped stereo audio, 8 to 48 kHz conversion, waveform peaks, gain, clipping, mute, fades, changed files and a virtual device clock. A smoke test on a project with a WAV starts the editor transport from one third of the project, toggles mute and checks that the timeline and audio advance together without changing project data. The test explicitly selects miniaudio's null output. For listening tests on a desktop, use speakers or headphones and check pause, replay, sync after seeking, long clips, device loss, and a second play after restoring a device. Compare exports at different preview volumes.

## Portal alignment

Core tests use seeded raster textures and four known crop locations with a tolerance of two pixels on a 960-square grid. Repeated, unrelated and flat inputs must not produce an accepted placement. The editor test uses the Canal SVG pair to run the background matcher, review, midpoint render, difference view, feather proposal and undo/redo. The Python integration test also covers Unicode paths, exposure changes, final loop steps, altered source checksums and preservation of project files. Regenerate the vector fixture with python examples/canal.py. Real photographic calibration remains a release check.

## Perspective and edge colors

Core tests recover an interior four-point correspondence, reject invalid geometry and unreliable colors, check the handoff in both orientations, measure corrected and uncorrected pixels and exercise migration and archive round trips. The perspective CTest opens Window, changes a corner, estimates RGB gains, adjusts strength, renders a preview and verifies undo and redo. The installed Windows test also verifies that the original manifest is unchanged. For manual review, drag each parent and child marker, cross two corners to check rejection, restore and preview at 0%, 50% and 100%. Check a saved copy after reopening it.

## Feature registration

Core tests use a known nonrectangular projection and require corner residuals below 0.007 normalized units. They check unrelated artwork, border coverage and corrected pixel differences. The registration CTest starts from Canal's offset placement, fits detected points, enables the edge map, previews and checks the upper-left corner, undo and redo. The Windows installer workflow repeats it and verifies the original manifest hash.

## Playback and OpenGL

Core tests cover cache eviction, size mismatch and replacement of a nested overlay. The playback test visits two full-resolution Canal frames, returns to the first using the cache, changes resolution, plays at least ten frames and checks that the project is unchanged. The Windows installer workflow repeats this test. The offscreen platform exercises the CPU fallback.

With a graphical desktop and OpenGL driver, run `omegazoom examples/Canal.ozm --gl-test preview.png` using a fresh filename. This additionally requires a valid OpenGL surface and checks a rendered framebuffer before disabling acceleration. Check the driver separately before attributing results to hardware. Compare export PNGs with the previous build on the same platform. Sustained throughput still requires representative target machines.

## Creation workflow

Run `python tests/automation.py build/release/omegazoom` from the repository root. The test exercises portable journey and expansion outputs, non-overwrite behavior, a route with path separators, invalid profiles, MP4 and PNG for two routes, and cancellation of a paused batch. CTest includes the Canal journey dialog, undo and redo. Windows installer CI exercises package round trips and verifies 48 frames from two routes.

## Motion and templates

Run `python tests/motion.py build/release/omegazoom` to check all five caption modes, frame boundaries, invalid effects and template portability. The motion CTest loads a preset, drags a key, renders the selected frame and verifies undo/redo. The installer test repeats the interaction and applies and re-exports Harbor.ozt. Use Window as the source and a new destination for each test.

## 1.9 color and preview

The core suite checks schema 5 upgrades and backups, invalid grades, template preservation, monochrome pixel values, JPEG draft reuse and a full-quality comparison. The OpenGL test also checks that adding a caption changes the framebuffer. For visual review set a scene to saturation 0 and scrub through a portal. Its child should retain its own grade. Reset color, undo, save, reopen and check a full-resolution export. Run tests/integration.py and tests/advanced.py for checkpoint repair and pause/cancel/resume.

## Version 2 timeline and media checks

Run python tests/mix.py build/release/omegazoom from the repository root with FFmpeg on PATH. This packages separate stereo fixtures, reopens the package, decodes AAC, checks delayed channel onset, overlap and final silence, then removes the second WAV to verify rejection. The motion smoke test exercises shape generation, caption edge and body drags, and undo. The GL test compares sampled RGB channels at frame 1 against CPU artwork with captions disabled, then checks the caption pass separately. A mean absolute channel error above 5 fails the test.

## Version 2.1 video and export

Run python tests/video.py build/release/omegazoom with a development FFmpeg supporting testsrc2, libx264 and libvpx-vp9. It exercises two codec/container pairs, source trim, exact placement boundaries, invalid timing and version rejection, portable packages, missing assets and blur. On a graphical desktop render a PNG sequence with --gpu and look for the OpenGL backend message. Compare with an ordinary render at matching dimensions. Without a display, check for cpu-fallback and complete output. Use F6, F7 and F8 to switch panel layouts and check the video lane.

## Version 2.2 layered video

Run `python tests/layers.py build/release/omegazoom` with the same FFmpeg setup. It compares rendered frames across stack orders and effects, round-trips four layers with repeated sources, rejects invalid manifests and exercises file drop, move, trim, undo and gallery capture. The installed Windows suite combines locally rendered MP4 and WebM sources.

## Version 2.3 motion

Run the layered video suite above. It compares the initial, intermediate and fully transparent frames, verifies a schema 9 package round trip, checks malformed keys and rejects motion in schema 8. The editor smoke test zooms the timeline to 4× and drags a transition tab to one frame, then undoes the edit. The installed test includes motion on its VP9 clip.

## Version 2.4 video editing

The layered suite verifies five distinct curve samples, common endpoints, invalid curves, schema rejection and portable round trips. The editor test waits for both timeline thumbnails, drags a key, moves and resizes its pose using mouse events, then undoes all three changes and compares the manifest to the original. To capture an editor image, run an animated two-clip project with `--layers-test path.png` and use a fresh output path.

## Version 2.5 video appearance

The layered suite compares the output of all three masks, rotation, cropping, desaturation, Screen and Multiply against the original. It rejects malformed appearance fields and older schemas with appearance, checks rotated handle gestures and compares all settings after a package round trip. For a manual check open a two-layer project, edit Appearance, set a rotation and mask and click Preview midpoint. Reset and Cancel should leave the saved project unchanged. Confirm both dialogs, reopen and compare the rotated outlines with the image away from transitions.

## Version 2.6 video masks and rotation

Core tests check signed multi-turn interpolation, .ozlook persistence and malformed preset rejection. The layered suite checks a keyed source against the underlying layer, hard and feathered polygon output, rotation samples, invalid fields, schema gating and package round trips. In Appearance draw a polygon, enable the key and verify Preview midpoint, Reset, Cancel and Save. Reopen the project and load its preset onto a second clip.

## Version 2.7 animated masks

Core tests check mask interpolation, endpoint hold and animated preset persistence. The layered suite exercises schema rejection, vertex count mismatch, crossed polygons, spill strength, animated frames and package round trips. For an editor check sample a source pixel, draw a base polygon, add a 100% key and move a point. Save a named preset, reapply it, save and reopen. Compare the new mask and sampled color with the original settings.

## Motion tracking and mask controls

With FFmpeg, FFprobe and libvpx-vp9 installed, Linux core tests track a pattern moving 94 pixels, cancel analysis and reject a uniform selection. Run tests/layers.py against the release executable to check inverted compositing, intermediate and endpoint feather values, validation and package round trips.

In Draw polygon, track a moving textured subject, correct a generated point and cancel a second tracking attempt. Verify the corrected point survives. Save and reopen the clip. Check both Key buttons at the start, at overlapping motion and feather keys and at the end. Verify frame stepping stops at project boundaries.

The Linux tracker test also follows a 24-degree rotation with 24% growth and a sudden 24-pixel horizontal jump. It checks endpoint geometry, restarts from the midpoint, verifies preservation of earlier keys and rejects a restart at the final frame. In the editor, correct a middle pose with Shrink and Rotate, restart tracking, accept replacement of later keys and verify the corrected pose after reopening.

## Multiple masks

Run tests/layers.py to exercise all three operations, order dependence, independent key interpolation, schema 15 rejection cases and four-mask package round trips. The Windows installer test renders an inverted animated polygon with three additional shapes. For an editor check, add three masks, change the last operation, move it earlier and later, then remove and replace it. Add a polygon key on the last mask, switch to the base and preview. Verify that saving and reopening preserves both sets of keys.

## Curved masks

Exercise Smooth all, Straight edges, Ctrl-click and dragging both gold controls on a polygon. Switch poses and check that anchor keys are unchanged. Try positive and negative expansion on an additional mask and inspect the combined preview. Core tests check coverage and preset persistence. tests/layers.py checks rendered differences, malformed handles, schema gates and animated package round trips. The Windows installer test exercises a curved base and contracted secondary mask.

## Independent controls and mask opacity

Check the incoming control on one key while keeping the outgoing control and another pose unchanged. Toggle sharing and decline the confirmation to retain keys. Preview masks with zero and full opacity, and compare horizontal and vertical feather ramps. The core tests check interpolation and preset round trips. tests/layers.py covers frame comparisons, invalid controls and nested mask persistence.

## Endless camera

Core tests cover project and template round trips, invalid camera fields, reverse phase, repeated shutter samples, parallax and all three gateway transitions. The Windows installer test packages and reopens the installed Endless demo, then compares PNG hashes across two outward cycles. To check the panel manually, open Endless, press Ctrl+Shift+K, choose Spiral out, set two cycles and preview. Cancel should leave the project untouched. Apply should reverse travel and repeat at six seconds.

At 640×360 with the draft worker, mean absolute byte differences across frames 0, 96 and 192 were 6.09, 6.87 and 5.82 against adjacent averages of 6.17, 6.84 and 5.83. Frame 288 matched frame zero exactly. These measurements describe the bundled example only.

## Visual editor

The demos CTest opens the six example thumbnails through the image worker and checks the Endless timeline rows and artwork icons. The installer test captures demos.png using the installed examples. For a manual check, start a new project and drop several supported artwork files onto the canvas. Confirm the scene order, search and clear the filter, reorder scenes and verify matching timeline images. Switch to outward travel for two cycles and zoom the timeline. Verify the sequence repeats in reverse order. Hover over icon buttons and use Tab to check focus.

## Scene search and usability

Run the scene-search CTest against Endless. With Lagoon selected, type Ember without pressing Enter. Only Ember should be visible and selected. Remove must name step 2 and Ember.svg and default to No. Confirm removal in a disposable project. No matches should remain, and Remove must be disabled. Undo should restore Ember under the same filter. Move it up, clear the filter and verify all three steps. See [the participant guide](docs/USER_TESTING.md) for moderated sessions.

## Compare parallax

The camera-preview test uses Endless with a custom hold and weight. It sets three cycles and depth 1.76, selects Spiral out and inspects frame 71. It compares divider endpoints below the labels, verifies timing, direction, parallax strength and playhead on Apply, exercises undo and redo, then cancels a second draft. The installer runs this check against its bundled editor and captures camera.png. On a flat route the depth and comparison controls should be disabled.

## Camera studio release checks

Run `omegazoom examples/Endless.ozm --studio-test studio.png -platform offscreen` with a fresh output path. Verify a midpoint preset, changed pan, a 63% key and a 65% speed ramp. Core tests exercise ramp inversion, validation, template reuse and old projects.

Run `python tests/cinematic.py build/release/omegazoom` after placing the pinned depth.onnx and libonnxruntime.so beside the Linux executable. The runtime comes from runtimes/linux-x64/native in the NuGet archive listed in packaging/windows/extras.py. Inspect the final encoder name. Repeat on a Windows PC with an NVENC-capable driver and confirm h264_nvenc. Record GPU, driver, proxy size, frame skips and export duration. Use docs/Moderator.html for consented human sessions.

For schema 20, run `python tests/spatial.py build/release/omegazoom` with the deployed depth assets. It compares 144 rendered frames across three runs and checks a saved portal package, depth mask reuse and lens endpoint identity. For a visual check use `omegazoom examples/Endless.ozm --optics-test optics.png -platform offscreen`. Check NVIDIA, AMD and Intel separately on supported PCs. Confirm the actual encoder name in the final JSON result. A successful software retry only verifies fallback.

## Spatial animation release checks

Run python tests/flight.py build/release/omegazoom --8k after deploying the inference runtime. Allow at least 4 GiB free scratch disk. This exercises schema 21, a split-screen 60-frame sequence, bridge factoring, removal, three-plane packaging and a full 24-frame 8K sequence. For semantic testing copy third_party/semantic/semantic.onnx beside the executable. Use depth --category 15 --map-only on a project with a person and check the mask before editing. Use --flight-test with a new screenshot path for the spatial panel. Check the installed GUI at multiple display scales and measure sustained fps and GPU utilization on physical Windows devices.

## Orbit checks

Run python tests/orbit.py build/release/omegazoom --8k with local inference assets installed. It checks motion recipes, malformed inputs, depth planes, perspective bridge geometry, 24-frame ProRes exports and a decoded alpha plane. The optional 8K pass needs at least 5 GiB scratch space. Use the Orbit demo to check all four camera views and the application benchmark. Compare the same project at the same preview size on each target adapter, reporting the driver, hardware, cold launch, frame time and any fallback. A software OpenGL run does not qualify a physical adapter.

## Direct streaming export, CLI flags, and parallel workers

Run `python3 tests/stream.py build/release/omegazoom` from the repository root with FFmpeg (`libx264`/`libopenh264`, `libvpx-vp9`, `prores_ks`, `aac`, `libopus`) and FFprobe on PATH. It verifies `--version` and `--help`, flag rejections (`--stream` with PNG sequences or `--resume`, out-of-range `--jobs`), byte-exact PNG parity between `--jobs 1` and `--jobs 4`, pixel parity (`MAE < 1.0`) between streamed and PNG-checkpointed MP4 outputs, WebM and ProRes 4444 alpha streaming, mid-stream pause/cancel cleanup and retry, and mixed-preset `--stream` batches.

## Sanitizers and cross-platform CI

- **Linux ASan + UBSan:** Configure and build `--preset linux-asan`, then run `ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ctest --preset linux-asan -R '^(core|validate)$'` plus a streamed multi-worker CLI render.
- **GitHub Actions:** `.github/workflows/linux.yml` runs Release builds, all 12 CTest targets, 9 Python integration suites, `.deb` packaging, and ASan/UBSan checks on Ubuntu 24.04. `.github/workflows/macos.yml` builds with Homebrew Qt 6 on Apple Silicon and runs CTest plus `tests/integration.py` and `tests/stream.py`.
