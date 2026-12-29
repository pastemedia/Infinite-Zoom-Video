# Third-party inventory for development

| Component | Local development version or source | Use |
|---|---|---|
| Qt Base and SVG | 6.8.2, dynamically linked | UI, geometry, images, SVG, processes |
| libwebp | Debian 1.5.0 | WebP decode |
| libarchive | Debian 3.7.4 | Portable ZIP files |
| FFmpeg and FFprobe | Host command-line tools | VP9 encoding, output validation |
| vcpkg | ef7dbf94b9198bc58f45951adcf1f041fcbc5ea0 | Windows manifest baseline |
| Inno Setup | 6 series, script only | Installer candidate |

No third-party library binaries, fonts or music are bundled in the source archive. Artwork under examples was generated specifically for this project by examples/generate.py using geometry and seeded random values. It contains no downloaded imagery.

Before distributing binaries, audit the exact shipped Qt modules and applicable LGPL or commercial terms, WebP and libarchive notices, transitive dependencies, the chosen encoder configuration and patents, runtime redistribution, tool terms, and source/relink obligations. Record exact build flags, releases, binary hashes, licenses, patches, security scan results and SBOM. The development inventory is incomplete for distribution.
