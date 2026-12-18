#!/bin/bash
set -eu
cd "$(dirname "$0")"
export PATH="$PWD/build/toolchain/bin:$PATH"
out=dist/BreezeWall
mkdir -p "$out/Licenses"
cp docs/Licenses/*.txt "$out/Licenses/"
cp docs/使用说明.txt "$out/"
cp build/win/bin/*.dll "$out/"
(cd src && x86_64-w64-mingw32-windres -I. -O coff app.rc ../build/app.res)
x86_64-w64-mingw32-clang++ -std=c++20 -Wall -Wextra -Wno-missing-field-initializers -Os -fvisibility=hidden -ffunction-sections -fdata-sections -Ibuild/win/include -Lbuild/win/lib -Wl,--gc-sections -static -s -municode -mwindows -o "$out/BreezeWall.exe" src/main.cpp build/app.res build/win/lib/*.dll.a -ld3d11 -ldxgi -lgdi32 -lshell32 -lcomdlg32 -lole32 -lwtsapi32 -ldwmapi -lshlwapi -lgdiplus -ladvapi32 -luuid -lwinhttp -lwindowscodecs
