# Omega 6.0.1 maintenance audit

The review covered CPU preview and export composition, source invalidation during motion blur, snapshot retention, recovery and Windows packaging. This is a focused code and regression review.

## Findings and changes

- **File preservation.** The editor pruned every JSON file in the autosave directory when it exceeded 30 files. The new rotation policy only considers regular, non-symlink files matching Omega's prefixed timestamp and UUID format. Existing timestamp-only snapshots remain readable. Other files and older snapshots may still occupy space.
- **Recovery.** Manual pre-save copies formerly competed with autosaves as recovery candidates. New manual copies are excluded from automatic recovery. Saving and timed backup now use one bounded writer, compact JSON and duplicate suppression. Restoring a copy invalidates pending imports from the previous project. Legacy numeric snapshots cannot be distinguished by type.
- **Preview correctness.** The frame cache previously checked the scene at the nominal frame time. A motion-blurred frame can also depend on a previous scene. The cache now visits all shutter sample origins, includes split routes, and avoids repeated file checks for shared sources. As before, replacing a source while preserving both byte length and modification time can escape preview invalidation. Export independently checks file digests.
- **Rendering.** Horizontal sliding sums replace repeated disk sampling. Integer accumulation preserves clamped borders and rounding. Feathering computes edge geometry once per frame and limits distance checks to the active edge band. Both changes use the shared CPU renderer.

## Measured CPU preview latency

Linux x64 cloud host, Qt 6.8.2 release builds. Baseline commit 0741083. Median of three alternating run means. Each run starts a worker, warms it with one frame, then measures twelve evenly spaced frames at 960 × 540. Times include request processing and image transfer, exclude startup and hashing, and do not measure interactive frame rate.

| Scene | 6.0.0 ms/frame | Optimized ms/frame | Reduction |
|---|---:|---:|---:|
| Disk focus | 279.23 | 51.05 | 81.7% |
| 24-edge feather | 47.35 | 24.81 | 47.6% |
| Endless | 26.33 | 23.24 | 11.7% |
| Window perspective | 15.34 | 14.79 | 3.6% |
| Orbit | 45.71 | 44.79 | 2.0% |

All 60 sampled frames matched byte for byte across builds. Small differences in timing may reflect host load. Focus-heavy frames still exceed the 41.7 ms budget for 24 fps. These figures describe the worker after the renderer changes. The subsequent editor cache and history changes are outside the worker benchmark.

To reproduce, place both binaries beside their normal dependencies and run from the repository root.

```sh
python tests/preview_bench.py /path/to/baseline/omegazoom /path/to/updated/omegazoom
```

The benchmark exits with a failure if any sequence digest differs. For higher resolution, add --width 1920. Use the same Qt version, fonts and platform on both sides.

## Final verification

- All 12 release CTest cases passed, including source invalidation across a motion-blurred cut, snapshot retention, legacy recovery and protection of unrelated JSON files.
- Integration, flight, Orbit, spatial, alignment, motion and video suites passed. Software OpenGL passed the preview comparison. This does not qualify physical graphics hardware.
- A separate 1920 × 1080 pass matched the 60 reference frames exactly. The first Orbit timing overlapped other export work and was slower. An isolated four-run repeat measured 135.98 ms before and 128.68 ms after per frame. Use proxy playback when working with this scene.
- The unsigned Windows x64 MSI passed staging verification for 216 files and 45 runtime DLLs. Wine upgraded the disposable 6.0.0 installation to 6.0.1. The installed application passed UI smoke checks, depth separation, semantic masking, a motion recipe and offline export. Decoded frame hashes for 24-frame 4K H.264, project-size ProRes 422 and ProRes 4444 alpha outputs each matched the 6.0.0 reference.
- No native Windows CI run, physical GPU qualification or independent user study was performed for this local build. The MSI includes the earlier measurement section of this report. This final verification was recorded after packaging.
