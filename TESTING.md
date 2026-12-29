# Verification

Run the CMake build and CTest commands in README.md. The test runner uses native C++ assertions that also run in Release mode. The editor smoke test uses the Qt offscreen platform, opens the ten-scene example, checks that a frame rendered, changes a portal scale and verifies undo and redo against the project JSON.

For integration tests install Python 3, FFmpeg with PNG, JPEG, WebP and VP9 support, and FFprobe. Run from the repository root. Replace the executable path on Windows.

```sh
python tests/integration.py build/release/omegazoom
python tests/advanced.py build/release/omegazoom
python tests/export.py build/release/omegazoom build/export-qualification
```

The advanced suite requires libopus support in FFmpeg. It tests key ordering, caption timing, WAV packaging, decoded audio duration and cooperative export controls. Use a fresh qualification destination. Integration tests use temporary files, kill their own worker, damage a saved PNG, reject a changed snapshot, resume the unchanged job, count the resulting frames, test portable packages, try path traversal entries and check missing asset errors. Export qualification takes several minutes and needs scratch space.

Before a release, repeat on clean Windows x64 installations. Include disconnected install, 4 GB and 8 GB machines, Unicode paths, missing codecs, long projects, disk exhaustion, forced termination during autosave, locked output, corrupt image and SVG files, upgrade/repair/uninstall and non-admin operation. Check resource peaks and frame timing. Review all transitions in motion and by frame stepping. Have a new operator complete the ten-image workflow without CLI help. Record platform, build ID, test results, and reproduction steps for each failure.

## Offline installer check

See [Windows packaging](packaging/windows/README.md) for the native PowerShell test. Run it only on a disposable clean profile. The distribution workflow runs against the published MSI on the windows-x64 branch. The independent main branch workflow checks MSVC compatibility and does not create the distribution package.
