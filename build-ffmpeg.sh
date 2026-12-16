#!/bin/bash
set -eu
cd "$(dirname "$0")"
ROOT="$PWD"
export PATH="$ROOT/build/toolchain/bin:$PATH"
cd build/ffmpeg-8.1.4
./configure --prefix="$ROOT/build/win" --arch=x86_64 --target-os=mingw32 --enable-cross-compile --cross-prefix=x86_64-w64-mingw32- --cc=x86_64-w64-mingw32-clang --cxx=x86_64-w64-mingw32-clang++ --disable-static --enable-shared --disable-programs --disable-doc --disable-debug --disable-autodetect --disable-network --disable-everything --disable-x86asm --disable-avfilter --disable-avdevice --disable-swresample --enable-small --enable-d3d11va --enable-hwaccel=hevc_d3d11va,hevc_d3d11va2,h264_d3d11va,h264_d3d11va2 --enable-decoder=hevc,h264 --enable-parser=hevc,h264 --enable-demuxer=mov --enable-protocol=file --enable-swscale
make -j8
make install
