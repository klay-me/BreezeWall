#!/bin/bash
set -eu
cd "$(dirname "$0")"
F=/opt/homebrew/opt/ffmpeg
for test in check compare modes;do
clang++ -isysroot /Library/Developer/CommandLineTools/SDKs/MacOSX26.5.sdk -O2 -std=c++20 -I$F/include src/$test.cpp -L$F/lib -lavformat -lavcodec -lavutil -o build/$test
build/$test "$HOME/Library/Application Support/com.apple.wallpaper/aerials/videos/"{B13D40,0FA98C,AA5E82,52ACB9,4E9FE5,097CA8,127186,94DAB4,B6461E,15A8BC,9C77AC}*.mov
done
