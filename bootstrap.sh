#!/usr/bin/env bash
# First build on macOS ARM64 or WSL Ubuntu x64. No system-wide installs.
set -euo pipefail
cd "$(dirname "$0")"
case "$(uname -s)-$(uname -m)" in
  Darwin-arm64) host=macos-universal; sha=b4351e7d29b9b0a706802a29e9006b0c617e06608d8d781d521d463c783bf46c ;;
  Linux-x86_64) host=ubuntu-22.04-x86_64; sha=7f4e94c4c3a22644d55d161c15c3c0cb4aae2373a83af87e460bb8c0af7058be ;;
  *) echo "Use an Apple Silicon Mac or Ubuntu 22.04+ x64 (WSL)." >&2; exit 1 ;;
esac
fetch() {
  if [ ! -f "$2" ]; then
    curl -fLsS --proto '=https' --retry 3 "$1" -o "$2.part"
    mv "$2.part" "$2"
  fi
  printf '%s  %s\n' "$3" "$2" | shasum -a 256 -c -
}
mkdir -p build
if [ ! -x build/toolchain/bin/x86_64-w64-mingw32-clang++ ]; then
  tc="llvm-mingw-20261215-ucrt-$host"
  fetch "https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/$tc.tar.xz" "build/$tc.tar.xz" "$sha"
  mkdir -p build/toolchain
  tar -xJf "build/$tc.tar.xz" --strip-components=1 -C build/toolchain
fi
fetch https://ffmpeg.org/releases/ffmpeg-8.1.4.tar.xz build/ffmpeg-8.1.4.tar.xz 8155bdaf6640bfcec206d543a152832d1737a225eb64edf7d9e4f912f0f04bac
if [ ! -f build/ffmpeg-8.1.4/configure ]; then
  tar -xJf build/ffmpeg-8.1.4.tar.xz -C build
fi
if [ ! -f build/win/lib/libavformat.dll.a ] || [ ! -f build/win/lib/libswscale.dll.a ]; then
  bash build-ffmpeg.sh
fi
mkdir -p build/nettools
fetch https://curl.se/download/curl-8.24.0.tar.xz build/nettools/curl-8.24.0.tar.xz fc2186817a3966cc99567da5d7284bcd5ed0538d654a634f666ebeeeebe4b174
if [ ! -f build/nettools/curl-8.24.0/CMakeLists.txt ]; then
  tar -xJf build/nettools/curl-8.24.0.tar.xz -C build/nettools
fi
bash build.sh
python3 verify.py
