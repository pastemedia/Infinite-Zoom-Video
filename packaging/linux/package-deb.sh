#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD_DIR="${1:-$ROOT/build/release}"
OUT_DIR="${2:-$ROOT/dist}"
VERSION="$(sed -n 's/^project(OmegaZoom VERSION \([^ ]*\).*/\1/p' "$ROOT/CMakeLists.txt")"
ARCH="$(dpkg --print-architecture)"
PKG_NAME="omegazoom_${VERSION}_${ARCH}.deb"
STAGE="$(mktemp -d)"
chmod 0755 "$STAGE"
trap 'rm -rf "$STAGE"' EXIT

if [[ ! -x "$BUILD_DIR/omegazoom" ]]; then
  echo "Build $BUILD_DIR/omegazoom first (e.g. cmake --preset release && cmake --build --preset release)" >&2
  exit 1
fi

cmake --install "$BUILD_DIR" --prefix "$STAGE/usr/lib/omegazoom"
install -d "$STAGE/usr/bin" \
           "$STAGE/usr/share/applications" \
           "$STAGE/usr/share/icons/hicolor/scalable/apps" \
           "$STAGE/usr/share/metainfo" \
           "$STAGE/DEBIAN"

cat >"$STAGE/usr/bin/omegazoom" <<'EOF'
#!/usr/bin/env bash
exec /usr/lib/omegazoom/omegazoom "$@"
EOF
chmod 0755 "$STAGE/usr/bin/omegazoom"

install -m 0644 "$ROOT/packaging/linux/omegazoom.desktop" \
  "$STAGE/usr/share/applications/omegazoom.desktop"
install -m 0644 "$ROOT/assets/omegazoom.svg" \
  "$STAGE/usr/share/icons/hicolor/scalable/apps/omegazoom.svg"
install -m 0644 "$ROOT/packaging/linux/org.pastemedia.OmegaZoom.metainfo.xml" \
  "$STAGE/usr/share/metainfo/org.pastemedia.OmegaZoom.metainfo.xml"

INSTALLED_KB="$(du -sk "$STAGE/usr" | awk '{print $1}')"
cat >"$STAGE/DEBIAN/control" <<EOF
Package: omegazoom
Version: ${VERSION}
Section: video
Priority: optional
Architecture: ${ARCH}
Installed-Size: ${INSTALLED_KB}
Depends: libqt6core6 | libqt6core6t64, libqt6gui6 | libqt6gui6t64, libqt6widgets6 | libqt6widgets6t64, libqt6svg6, libqt6opengl6 | libqt6opengl6t64, libqt6openglwidgets6 | libqt6openglwidgets6t64, libarchive13 | libarchive13t64, libwebp7, ffmpeg
Maintainer: PasteMedia <https://github.com/pastemedia/Infinite-Zoom-Video>
Homepage: https://github.com/pastemedia/Infinite-Zoom-Video
Description: Omega Infinite Zoom Studio
 Offline desktop studio and CLI render engine for continuous infinite-zoom
 videos with nested scenes, motion blur, captions, audio mixing, and direct
 FFmpeg streaming export.
EOF

mkdir -p "$OUT_DIR"
dpkg-deb --root-owner-group --build "$STAGE" "$OUT_DIR/$PKG_NAME"
echo "Built $OUT_DIR/$PKG_NAME"
