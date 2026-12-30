# Third-party inventory for development

## Windows offline MSI 6.0.0

The MSI is a separate distribution from the Linux test build. It embeds Qt Base (including OpenGL and OpenGL Widgets) and Qt SVG 6.12.1, the MinGW runtime, libarchive 3.8.12, WebP 1.6.0, libvpx 1.17.0, Opus 1.6.1 and the transitive DLLs selected by the PE import scan. FFmpeg and FFprobe are built from unmodified FFmpeg 7.1.2 source with networking disabled. The sources.sha256 manifest in packaging/windows identifies the exact SDK packages and FFmpeg archive. The installed licenses folder, NOTICE.txt and SHA256SUMS.txt describe the binary payload.

### Caption font

The editor and export worker load the unmodified [DejaVu Sans Bold](https://dejavu-fonts.github.io/) font from the installed fonts directory. The Bitstream Vera license and notices are distributed alongside it in fonts/LICENSE.txt. Characters outside this font depend on system font coverage.

### Audio preview

[miniaudio 0.11.26](https://github.com/mackron/miniaudio) is compiled into the editor under MIT-0. The unmodified header and license in third_party/miniaudio come from the [MSYS2 UCRT64 package](https://github.com/msys2/msys2-autobuild/actions/runs/45495252276/job/138803909411) mingw-w64-ucrt-x86_64-miniaudio-0.11.26-2-any.pkg.tar.zst. Package SHA-256 is `e7c4d37ab07e09043f894343bcd164c66adae73627fbd382422d57e5c80c3317`. Header SHA-256 is `6b376c7fbb1352ba1e0e432ab66069b335ea9405e45cb6c30b97ef0f3c9c3e0e`. The device layer uses playback only. The editor reads PCM data with its own bounded WAV reader.

### H.264 and AAC

The installed FFmpeg uses [OpenH264 2.7.0](https://github.com/cisco/openh264/tree/v2.7.0) from the [MSYS2 UCRT64 2.7.0-1 build](https://github.com/msys2/msys2-autobuild/actions/runs/40131125852/job/120982871037). This is a third-party build. The package is pinned in sources.sha256. No local patches were applied. The BSD-2-Clause notice is installed in licenses/openh264/LICENSE. The SHA-256 of libopenh264-8.dll is `f0b0390827ca093d8dba38910f196b1bf1bc5b16abba0931de86dd040f233da3`. AAC uses FFmpeg's native encoder. The MSI excludes libx264.

Codec patent rights are separate from the software licenses. Do not assume coverage under Cisco's binary distribution arrangement. Review H.264 and AAC licensing for intended markets and distribution before commercial release.

## Linux development host

| Component | Local development version or source | Use |
|---|---|---|
| Qt Base and SVG | 6.8.2, dynamically linked | UI, geometry, images, SVG, processes |
| libwebp | Debian 1.5.0 | WebP decode |
| libarchive | Debian 3.7.4 | Portable ZIP files |
| FFmpeg and FFprobe | Host command-line tools | H.264, AAC, VP9 and Opus encoding, output validation |
| vcpkg | ef7dbf94b9198bc58f45951adcf1f041fcbc5ea0 | Windows manifest baseline |
| Inno Setup | 6 series, script only | Installer candidate |

No third-party library binaries, fonts or music are bundled in the source archive. Artwork under examples was generated specifically for this project by examples/generate.py using geometry and seeded random values. It contains no downloaded imagery.

Before distributing binaries, audit the exact shipped Qt modules and applicable LGPL or commercial terms, WebP and libarchive notices, transitive dependencies, the chosen encoder configuration and patents, runtime redistribution, tool terms, and source/relink obligations. Record exact build flags, releases, binary hashes, licenses, patches, security scan results and SBOM. The development inventory is incomplete for distribution.

## Local inference and video encoding

- [Depth Anything V2 Small](https://huggingface.co/onnx-community/depth-anything-v2-small) by the Depth Anything authors, ONNX quantization by onnx-community, Apache 2.0. The Windows build includes the quantized model unchanged.
- Microsoft ONNX Runtime 1.20.1 from NuGet, MIT. The vendored C API header is under third_party/ort. The MSI includes its license and third-party notices. Microsoft Visual C++ 14 app-local runtimes come from the pinned Microsoft x64 redistributable under Microsoft terms. Review redistribution rights before production distribution.
- FFmpeg nv-codec-headers n12.2.72.0, NVIDIA permissive header license. A supported NVIDIA driver provides the optional hardware interface. No driver is included.

See packaging/windows/extras.py for pinned downloads and SHA-256 values. Editing, inference and exports use local files.

The 4.0 Windows build uses MSYS2 UCRT64 libvpl 2.15.0 (Intel dispatcher) and amf-headers 1.4.36.0 (AMD). The installer includes the dispatcher and license files in licenses/libvpl and licenses/amf-headers. The vendor hardware interfaces depend on the user's display driver. The software fallback requires no additional vendor software.

## Semantic selection

The offline package includes an ONNX export of [TorchVision LRASPP MobileNetV3 Large](https://pytorch.org/vision/stable/models/generated/torchvision.models.segmentation.lraspp_mobilenet_v3_large.html). The code license is in third_party/semantic/LICENSE. Source weights [COCO_WITH_VOC_LABELS_V1](https://download.pytorch.org/models/lraspp_mobilenet_v3_large-d234d4ea.pth) have SHA-256 d234d4eae9d55d5f76de18b77cf0dc62c66fe5c5482758209d00f950c92bb280. The graph includes class selection and outputs a byte map at 384 × 384. See packaging/windows/semantic.py for export details. TorchVision code licensing and rights for the pretrained weights and training data are separate matters. Review these before commercial distribution.
