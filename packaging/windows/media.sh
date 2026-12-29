#!/bin/bash
set -eu
cd "$base/ffmpeg-7.1.2"
./configure --arch=x86_64 --target-os=mingw32 --cross-prefix="$trip-" \
    --enable-cross-compile --pkg-config=pkg-config --extra-cflags="-I$win/include" \
    --extra-ldflags="-L$win/lib" --disable-everything --disable-autodetect \
    --disable-network --disable-doc --disable-debug --disable-ffplay --disable-avdevice \
    --disable-postproc --enable-zlib --enable-libvpx --enable-libopus --extra-cflags="-I$win/include/opus" --enable-protocol=file,pipe \
    --enable-demuxer=image2,matroska,wav --enable-bsf=vp9_superframe,vp9_superframe_split \
    --enable-muxer=webm,rawvideo --enable-decoder=png,vp9,opus,pcm_s16le,pcm_s24le,pcm_s32le,pcm_f32le,pcm_u8 --enable-encoder=libvpx_vp9,rawvideo,libopus \
    --enable-parser=png,vp9 --enable-filter=scale,format,null,buffer,buffersink,atrim,asetpts,volume,afade,apad,aresample,aformat,anull,adelay --enable-swscale
make -j"${JOBS:-4}" ffmpeg.exe ffprobe.exe
