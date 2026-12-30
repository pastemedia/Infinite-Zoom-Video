# V1 scope and remaining checks

The 2.14.1 installer is an unsigned release candidate for the still-image and SVG workflow. Endless camera travel now supports both directions, repeat counts, cyclic pan, zoom pulse, roll and parallax across eight overlay positions. The implementation also includes four timed video layers with animated rotation, cropping, independent animated Bézier controls, mask opacity keys, directional feathering, mask expansion and up to four independently animated masks per clip with union, subtraction and intersection, animated feathering, inverted shapes and position, rotation and scale tracking for polygon masks with recovery from a selected key, chroma key with an eyedropper and spill suppression, a local appearance library, blend modes, color correction, on-canvas placement, draggable keys, easing presets and timeline thumbnails, draggable clip transitions, timeline zoom, timeline trimming, a recent project gallery, motion blur, OpenGL export rendering, scene color grading, reduced JPEG previews, animated captions, motion curves, presets, route templates, automatic journeys, offline texture extension, batch export, camera keys, direct mask editing, a route map, project review, keyboard navigation, isolated preview workers, background import, adaptive preview, optional OpenGL scene rasterization, timeline caching, regional JPEG reads, cache limits and migration backups. See [usage](README.md) and [tests](TESTING.md).

## Qualification before production distribution

- Test disconnected Windows 10 and 11 desktops, low-memory machines, high DPI, screen readers and real operator workflows. Collect playback, cache, crash recovery and long export measurements on target hardware.
- Review photographic seams, orientation, color profiles and font fallback on licensed real-world examples. A Manipur photo journey and staff pilot require licensed material and participants.
- Finish independent security, dependency licensing and redistribution review and sign the binaries and installer. Decoder workers run as the current user.
- Regional reads above 32 MP currently require a normal-orientation JPEG. Full ICC workflow, wider regional format support and GPU blending and hardware video encoding remain future work.

## Optional media

The candidate includes 720p and 1080p H.264/AAC MP4, 4K WebM, caption overlays and two synchronized WAV tracks with waveform and preview controls. The editor detects upright crops, refines approximate perspective placements from shared points and displays edge differences. More than two audio tracks, more than four video layers, unconstrained rotation and perspective searches remain outside the guaranteed still-image and SVG scope.
