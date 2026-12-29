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
