#!/bin/bash
set -eu
sed -i "s|^prefix=/ucrt64|prefix=$win|" "$win/lib/pkgconfig/vpl.pc"
cd "$base/ffmpeg-7.1.2"
./configure --arch=x86_64 --target-os=mingw32 --cross-prefix="$trip-" \
    --enable-cross-compile --pkg-config=pkg-config --extra-cflags="-I$win/include" \
    --extra-ldflags="-L$win/lib" --disable-everything --disable-autodetect \
    --disable-network --disable-doc --disable-debug --disable-ffplay --disable-avdevice \
    --disable-postproc --enable-zlib --enable-libvpx --enable-libopus --enable-libopenh264 --extra-cflags="-I$win/include/opus" --enable-protocol=file,pipe \
    --enable-demuxer=image2,matroska,wav,mov --enable-bsf=vp9_superframe,vp9_superframe_split,h264_mp4toannexb,aac_adtstoasc \
    --enable-muxer=mov,mp4,webm,rawvideo --enable-decoder=prores,h264,aac,png,vp9,opus,pcm_s16le,pcm_s24le,pcm_s32le,pcm_f32le,pcm_u8 --enable-amf --enable-libvpl --enable-ffnvcodec --enable-nvenc --enable-encoder=prores_ks,h264_nvenc,h264_amf,h264_qsv,libopenh264,aac,libvpx_vp9,rawvideo,libopus \
    --enable-parser=h264,aac,png,vp9 --enable-filter=scale,format,null,buffer,buffersink,atrim,asetpts,volume,afade,apad,aresample,aformat,anull,adelay --enable-swscale
make -j"${JOBS:-4}" ffmpeg.exe ffprobe.exe
