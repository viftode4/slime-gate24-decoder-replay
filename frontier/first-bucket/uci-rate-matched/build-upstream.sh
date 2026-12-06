#!/usr/bin/env bash
set -euo pipefail

src=$(realpath "$1")
lib=$(realpath "$2")
output=$3
here=$(dirname "$(realpath "$0")")
g++ -std=c++20 -O3 -march=native -pthread \
    -I"$src/include" -I"$src/lib/MIPP/include" -I"$src/lib/streampu/include" \
    -I"$src/lib/streampu/lib/rang/include" -I"$src/lib/streampu/lib/json/include" \
    "$src/src/Tools/Code/Polar/Pattern_polar_parser.cpp" \
    "$src/src/Tools/Code/Polar/fb_assert.cpp" \
    "$src/src/Module/Decoder/Decoder.cpp" \
    "$here/upstream.cpp" "$lib" -o "$output"
