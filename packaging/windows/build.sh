#!/bin/bash
# Run in the repository root on Debian 13. Downloads are only for the build host.
set -euo pipefail
export base="${OMEGA_CACHE:-$PWD/build/windows-sdk}"
export win="$base/ucrt64"
export trip=x86_64-w64-mingw32ucrt
export PKG_CONFIG_LIBDIR="$win/lib/pkgconfig"
build=packaging/windows
mkdir -p "$base"
if test -e build/win/payload; then
    echo 'Move the existing build/win/payload aside before staging a fresh installer.' >&2
    exit 1
fi
while read -r hash file; do
    case "$file" in
        ffmpeg.tar.xz) url=https://ffmpeg.org/releases/ffmpeg-7.1.2.tar.xz ;;
        *.pkg.tar.zst) url="https://repo.msys2.org/mingw/ucrt64/$file" ;;
        *) echo "Unknown archive $file" >&2; exit 1 ;;
    esac
    if ! test -f "$base/$file"; then
        curl -fLsS --retry 3 -o "$base/$file.part" "$url"
        mv "$base/$file.part" "$base/$file"
    fi
    echo "$hash  $base/$file" | sha256sum -c -
    if [[ $file == *.zst ]]; then
        tar -xf "$base/$file" -C "$base" ucrt64
    else
        tar -xf "$base/$file" -C "$base"
    fi
done < "$build/sources.sha256"
python3 "$build/extras.py"
bash "$build/cross.sh"
bash "$build/media.sh"
bash "$build/sign.sh" build/win/omegazoom.exe
python3 "$build/stage.py"
python3 "$build/msi.py"
bash "$build/sign.sh" build/win/OmegaZoom-5.0.0-Windows-x64.msi
LC_ALL=C python3 "$build/verify.py"
(cd build/win && for msi in OmegaZoom-*-Windows-x64.msi; do
    sha256sum "$msi" > "$msi.sha256"
done)
