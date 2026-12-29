#!/bin/bash
set -eu
cd "$base/ffmpeg-7.1.2"
./configure --arch=x86_64 --target-os=mingw32 --cross-prefix="$trip-" \
    --enable-cross-compile --pkg-config=pkg-config --extra-cflags="-I$win/include" \
    --extra-ldflags="-L$win/lib" --disable-everything --disable-autodetect \
    --disable-network --disable-doc --disable-debug --disable-ffplay --disable-avdevice \
    --disable-postproc --enable-zlib --enable-libvpx --enable-protocol=file,pipe \
    --enable-demuxer=image2,matroska --enable-bsf=vp9_superframe,vp9_superframe_split \
    --enable-muxer=webm,rawvideo --enable-decoder=png,vp9 --enable-encoder=libvpx_vp9,rawvideo \
    --enable-parser=png,vp9 --enable-filter=scale,format,null,buffer,buffersink --enable-swscale
make -j"${JOBS:-4}" ffmpeg.exe ffprobe.exe
