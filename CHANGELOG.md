# 6.1.0 • Direct streaming, parallel rendering, and cross-platform studio

- Add direct FFmpeg streaming export (`--stream`) for MP4, WebM, ProRes 422, 8K ProRes, and ProRes 4444 alpha with zero PNG scratch I/O and clean cancellation recovery.
- Parallelize deterministic CPU pixel stages (`render/parallel.h`, aperture focus blur, lens distortion, linear-light blending, grading, motion blur) and add a multi-process CPU export worker pool (`--jobs 1..8`) with bit-exact PNG parity.
- Replace the multi-step export popups with a unified Export dialog, live status-bar progress/fps/ETA indicator, searchable Command Palette (`Ctrl+P`), and instant CLI `--help` / `--version` flags.
- Modularize the desktop frontend into separate compiled translation units with zero Release compiler warnings, refactor project schema handling (preserving full schema 1–22 compatibility), and add a GNU GPLv3 `LICENSE`.
- Add Linux (Ubuntu 24.04 + ASan/UBSan + `.deb` packaging) and macOS (Apple Silicon) CI workflows, CMake presets, and FreeDesktop/AppStream metadata.

# 6.0.1 • Preview performance and project history

- Reuse overlapping samples in aperture blur and skip distant polygon edges while feathering.
- Check all shutter samples when invalidating cached frames. Check each source path only once per entry.
- Limit history cleanup to Omega snapshots and distinguish recovery copies from manual save history. Old timestamped snapshots stay available.

# 6.0.0 • Orbit

- Edit camera and target paths in four synchronized views, use target focus and dolly zoom, and compare all four motion channels.
- Create up to nine depth planes, transform and bend individual overlays, or insert a perspective-aware intermediate scene.
- Blend eligible layers with OpenGL and export ProRes 422, 8K ProRes or a transparent 4444 overlay pass.
- Restore prior snapshots, benchmark previews, apply reusable motion recipes and open the illustrated handbook offline.

# 5.0.0 • Spatial paths and effects

- Author camera and target paths, move groups of keys, audition 59 motion presets and compare the result.
- Create loop and split-screen routes, connect scene nodes and reorder artwork overlays.
- Process subjects locally, synthesize a transition image, build three depth planes or reconstruct a background.
- Render 60 fps projects and export 8K PNG sequences. Use OpenGL for the final media composite where supported.

# 4.0.0 • Perspective camera and portal branches

- Animate a camera over layered artwork, compare before and after, fine-tune Bézier tangents and preview twelve motion choices.
- Choose additional portal destinations, connect route nodes, paint depth corrections and suggest a portal from local depth.
- Dock panels, adjust lane sizes, edit shortcuts, preview full screen and queue renders.
- Cache GPU render targets and add Intel Quick Sync and AMD AMF to the offline FFmpeg build.

# 3.0.0 • Camera studio

- Edit local camera paths and synced animation lanes. Audition animated presets and adjust speed ramps.
- Try OpenGL on first playback and score loop transitions before applying a timing change.
- Generate a layered depth package or extend artwork with a local neural border predictor.
- Export 4K H.264 with optional NVIDIA encoding and software fallback.

# 2.15.0 • Compare endless camera depth

- Drag a divider over a single frame to compare the base camera with parallax. The preview shows the active overlay filename, frame, scene and cycle.
- Keep repeat count, depth and scene timing choices when auditioning motion presets. Restore the original draft with Current settings.
- Return to the preview position on Apply. Avoid creating undo entries for unchanged camera settings.

# 2.14.1 • Scene search and removal

- Keep the selected scene visible while filtering and refresh matches after reorder and undo.
- Name the route step and file before removal, default to No and disable removal for empty results.
- Explain how to begin when Export is clicked in an empty project.

# 2.14.0 • Visual editor

- Start with drag-and-drop artwork import or browse six illustrated demo projects.
- Navigate with scalable icons, numbered scene cards, layer counts and timeline thumbnails in playback order.
- Preview camera preset directions with distinct icons and find the endless camera beside playback controls.

# 2.13.0 • Endless camera

- Preview and apply looping pan, zoom pulse, roll and layered parallax with Ctrl+Shift+K.
- Travel inward or outward for up to twelve cycles per export. Preserve camera settings in projects, templates and portable packages.
- Explore the three nested gateways in the new Endless SVG demo.

# 2.12.0 • Animated Bézier controls and mask opacity

- Unlink incoming and outgoing controls and animate their shape at polygon keys.
- Set and animate opacity independently for each mask. Jump to opacity keys on the timeline.
- Vary feather width horizontally or vertically across the cropped footage.

# 2.11.0 • Bézier masks and expansion

- Smooth a polygon, drag mirrored controls, toggle individual corners and return to straight edges.
- Expand or contract each mask independently before inversion and feathering.
- Preserve handles and expansion in project packages and appearance presets.

# 2.10.0 • Multiple video masks

- Combine up to four masks per video layer using Add, Subtract and Intersect.
- Animate, track, invert and feather each mask independently. Reorder additional masks or remove a mask.
- Show the combined outline on the canvas and navigate keys from all masks.
- Save the complete mask stack in projects, packages and appearance presets.

# 2.9.0 • Rotation, scale and tracking recovery

- Track uniform size changes and rotation alongside translation, with wider searches for sudden jumps.
- Resume from a corrected pose without replacing earlier keys.
- Shift-drag a whole polygon, rotate it by five degrees or resize it in place.

# 2.8.1 • Windows startup fix

- Use 2.8.1 in place of 2.8.0 on Windows. The previous tracking worker imported two missing runtime symbols at startup.
- Check editor imports against the bundled DLL exports during MSI verification.

# 2.8.0 • Motion tracking and mask controls

- Follow a textured region locally and review up to 16 editable polygon keys.
- Invert masks and animate feathering in projects and appearance presets.
- Step one frame or jump between video keys and boundaries on the timeline.

# 2.7.0 • Animated masks and appearance library

- Animate matching polygon vertices over up to 16 keys with source frames at each pose.
- Sample the key color from the footage and suppress residual color spill.
- Apply four built-in looks and manage named local appearances. Share animated presets as .ozlook files.

# 2.6.0 • Animated rotation and video masks

- Animate signed turns with per-key easing.
- Draw polygon masks on a cropped source frame and feather the edges.
- Key a color before grading, with adjustable tolerance and softness.
- Save and load appearance presets across projects.

# 2.5.0 • Video appearance

- Crop and rotate individual clips, apply a shape mask and select a blend mode.
- Adjust exposure, warmth, contrast, saturation and gamma. Preview the midpoint before saving.
- Select and resize rotated layers with matching canvas guides. Keep older project formats when appearance stays at its defaults.

# 2.4.0 • Direct video editing

- Select a strip or diamond to move or resize its pose on the canvas.
- Drag video keys between adjacent keys. Choose Smooth, Linear, Ease in, Ease out or Hold for each incoming segment.
- Identify video clips by their first trimmed frame on the timeline.

# 2.3.0 • Video motion and timeline zoom

- Animate layer center, fit and opacity with eased keys at percentages of the clip duration.
- Adjust entrance and exit timing with gold timeline tabs. Zoom the tracks and follow the playhead.
- Prepare up to six future frames at smaller preview sizes while keeping the audio clock in control.

# 2.2.0 • Layered video and project gallery

- Stack four silent clips with independent timing, placement and entrance and exit effects.
- Drop a file onto the timeline. Move or trim a clip and undo changes.
- Browse recent projects with locally rendered thumbnails.
- Reuse decoded frames on short reverse seeks in preview workers.

# 2.1.0 • Video, motion blur and export rendering

- Add a timed MP4 or WebM overlay with trim, size, position and opacity. Support portable packages.
- Add four-sample camera blur with three shutter angles.
- Offer OpenGL scene rendering for individual and batch exports, with initial CPU fallback.
- Add three workspace layouts, a timeline ruler and a video lane.

# 2.0.0 • Timeline, masks and two-track audio

- Drag and trim caption bars with optional playhead and scene snapping.
- Create editable ellipse, rounded rectangle and hexagon masks or smooth a polygon.
- Add a second WAV with independent timing and gain. Package both tracks and mix them into MP4 or WebM.
- Rasterize preview layers through an optional isolated OpenGL worker with CPU fallback.

# 1.9.0 • Color and playback

- Add scene contrast, saturation, gamma and undoable color reset. Keep legacy formats until the first non-neutral grade.
- Composite animated captions on the preview canvas with OpenGL or CPU drawing. Use reduced JPEG decoding for eligible draft frames.
- Tabulate tone adjustments and overlap one lossless PNG write with rendering. Use fast compression for intermediate movie frames. Restart older export jobs.

# 1.8.1 • Caption rendering

- Bundle DejaVu Sans Bold for offline caption rendering on machines with bitmap default fonts. Rebuild cached frames on first export.
- Check for visible white lettering at 1080p during the motion editor test.

# 1.8.0 • Motion and templates

- Animate captions with Fade, Rise, Pop and Reveal. Preserve existing static captions and keep versioned migration backups.
- Drag camera keys on four curves, load editable motion presets and preview selected frames.
- Save and apply media-free route templates. Added Harbor.ozt, portable round-trip tests and installer upgrade coverage from 1.7.0.

# 1.7.0 • Automatic journeys and batch export

- Build an editable route from shared details and visual focus areas. Review the first frame and retain the original route.
- Extend artwork with locally fitted gradients and texture patches. Save the result as a new outer scene.
- Queue multiple profiles and routes, monitor job status and retain completed exports on interruption.
- Added portable creation commands and Windows upgrade checks from 1.6.0.

# 1.6.0 • Playback and preview

- Added an optional OpenGL canvas for preview scaling and guides with CPU fallback.
- Added a 96 MiB timeline frame cache, up to two frames of read-ahead and reuse of recently parsed SVGs.
- Tied automatic proxy resolution to project fps. Playback reports cache hits and skipped frames.
- Added playback, source invalidation and installation checks including upgrades from 1.5.0.

# 1.5.0 • Guided perspective alignment

- Detect shared corners on the device, review matching points and fit a perspective placement in a single undoable edit.
- Inspect color differences along the aperture with an edge map and compare the original and corrected values.
- Keep the existing schema and renderer. Added synthetic skew tests, installed Canal registration checks and upgrade coverage from 1.4.0.

# 1.4.0 • Perspective portals

- Fit a child to a tilted opening with four corners or four pairs of corresponding landmarks.
- Match edge colors with adjustable strength and preview a selected point in the transition. The incoming scene returns to its original grade at handoff.
- Added the Window demo, schema 3 migration backups, geometry, color and packaging tests, and installer upgrade coverage from 1.3.0.

# 1.3.0 • Portal alignment

- Added offline crop detection, a comparison dialog with overlay and difference views, manual refinement, suggested feather width and an isolated midpoint render.
- Added the Canal demo, a read-only align command and checks for repeated content, unrelated images, exposure changes, cancellation, loop placement and undo/redo.
- Kept the existing project schema. Saving a reviewed placement uses the standard transform and transition fields.

# 1.2.0 • Narration preview

- Added playback synchronized to the audio device, waveform seeking, track peak and clipping warnings, preview mute and volume, and a Start at playhead control.
- Kept the existing project format and export settings. Visual playback remains available without a working audio device.
- Added deterministic mixer checks and a virtual device test for the installed editor.

# 1.1.0 • Offline MP4 export

- Added 720p and 1080p H.264 MP4 with optional 48 kHz AAC, fast start and seek verification. WebM remains the default.
- Shared output sizing between the editor and worker. Existing projects and PNG checkpoints retain their format.
- Added MP4 tests for portrait, narration, output preservation and installed Windows codecs.

# 1.0.1 • Inspector layout

- Install into a version-specific directory to preserve runtime DLLs during major upgrades.
- Reserve space for the right inspector at startup and check the scale control in the editor smoke test.

# 1.0.0 • Unsigned Windows release candidate

- Added camera keys, route map, mask handles, keyboard controls, high contrast, safe guides and project checks.
- Moved preview and thumbnail decoding into worker processes. Added adaptive preview resolution, background import, linear-light blending and regional reads for large JPEGs.
- Added schema 2 migration with backups, timed captions, single-track WAV packaging, 48 kHz Opus, 4K WebM and export pause/resume.
- Extended the offline installer and regression tests to cover Opus and upgrades from 0.2.0.

# 0.2.0 • Windows offline development build

- Added a self-contained, per-user x64 MSI with the Qt runtime, image support, WebM encoder, FFprobe, notices, Start menu shortcut, portable-project Open With entry and examples.
- Replaced std::async preview dispatch with a bounded Qt thread pool. The earlier combination of the cross compiler and newer runtime could abort during preview.
- Preserved LF in the illustrative SVG files to prevent Windows checkouts from invalidating source hashes.
- Added SDK checksums, import and embedded-file checks, and native Windows installation tests. See [the packaging guide](packaging/windows/README.md).

# 0.1.0 development

Initial C++20 application, CPU portal rendering, named routes and loop sampling, editor and timeline, project recovery, portable archives, separate export worker, original examples, test harness, Windows workflow and installer template.
