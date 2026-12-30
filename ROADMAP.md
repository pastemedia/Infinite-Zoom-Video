# V1 scope and remaining checks

The 1.4.0 installer is an unsigned release candidate for the still-image and SVG workflow. The implementation now includes camera keys, direct mask editing, a route map, project review, keyboard navigation, isolated preview workers, background import, adaptive preview, regional JPEG reads, cache limits and migration backups. See [usage](README.md) and [tests](TESTING.md).

## Qualification before production distribution

- Test disconnected Windows 10 and 11 desktops, low-memory machines, high DPI, screen readers and real operator workflows. Collect playback, cache, crash recovery and long export measurements on target hardware.
- Review photographic seams, orientation, color profiles and font fallback on licensed real-world examples. A Manipur photo journey and staff pilot require licensed material and participants.
- Finish independent security, dependency licensing and redistribution review and sign the binaries and installer. Decoder workers run as the current user.
- Regional reads above 32 MP currently require a normal-orientation JPEG. Full ICC workflow, wider regional format support and hardware acceleration remain future work.

## Optional media

The candidate includes 720p and 1080p H.264/AAC MP4, 4K WebM, caption overlays and a synchronized single WAV track with waveform and preview controls. The manual editor fits four point pairs and can match edge colors. Automatic alignment supports upright crops with uniform scale and translation. Multi-track audio, video layers, automatic rotation and perspective detection remain outside the guaranteed still-image and SVG scope.
