#!/bin/bash
set -eu
cd "$(dirname "$0")"
export PATH="$PWD/build/toolchain/bin:$PATH"
python3 - <<'PY'
import hashlib, pathlib, ssl
der = ssl.PEM_cert_to_DER_cert(pathlib.Path('src/apple-root.pem').read_text())
if hashlib.sha256(der).hexdigest() != 'b0b1730ecbc7ff4505142c49f1295e6eda6bcaed7e2c68c5be91b5a11001f024':
    raise SystemExit('Unexpected Apple root fingerprint')
PY
curl_src=build/nettools/curl-8.24.0
curl_build=build/nettools/cross
cmake -S "$curl_src" -B "$curl_build" -G "Unix Makefiles" -C curl-options.cmake \
  -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=x86_64 \
  -DCMAKE_C_COMPILER=x86_64-w64-mingw32-clang -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres \
  -DCMAKE_AR="$PWD/build/toolchain/bin/llvm-ar" -DCMAKE_RANLIB="$PWD/build/toolchain/bin/llvm-ranlib" \
  '-DCMAKE_C_FLAGS_MINSIZEREL=-Oz -DNDEBUG -ffunction-sections -fdata-sections'
cmake --build "$curl_build" --target libcurl_static --parallel 4
out=dist/BreezeWall
mkdir -p "$out/Licenses"
cp docs/Licenses/*.txt "$out/Licenses/"
cp docs/使用说明.txt "$out/"
cp build/win/bin/*.dll "$out/"
(cd src && x86_64-w64-mingw32-windres -I. -O coff app.rc ../build/app.res)
x86_64-w64-mingw32-clang++ -std=c++20 -Wall -Wextra -Wno-missing-field-initializers -Os -fvisibility=hidden -ffunction-sections -fdata-sections -Ibuild/win/include -I"$curl_src/include" -Lbuild/win/lib -Wl,--gc-sections -static -s -municode -mwindows -o "$out/BreezeWall.exe" src/main.cpp build/app.res build/win/lib/*.dll.a \
  -ld3d11 -ldxgi -lgdi32 -lshell32 -lcomdlg32 -lole32 -lwtsapi32 -ldwmapi -lshlwapi -lgdiplus -ladvapi32 -luuid -lwinhttp -lwindowscodecs \
  "$curl_build/lib/libcurl.a" -lbcrypt -lcrypt32 -lsecur32 -lws2_32 -liphlpapi
