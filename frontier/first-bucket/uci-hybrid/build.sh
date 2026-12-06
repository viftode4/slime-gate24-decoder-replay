#!/usr/bin/env bash
set -euo pipefail

src=$(realpath "$1")
lib=$(realpath "$2")
output=$3
here=$(dirname "$(realpath "$0")")
generated=$(mktemp -d)
trap 'rm -rf "$generated"' EXIT
base="$here/../uci-rate-matched"
python3 "$base/derive-ordered.py" "$generated"
g++ -std=c++20 -O3 -march=native -pthread \
    -I"$generated" -I"$here/../production-comparator/signed-zero" \
    -I"$src/include" -I"$src/lib/MIPP/include" -I"$src/lib/streampu/include" \
    -I"$src/lib/streampu/lib/rang/include" -I"$src/lib/streampu/lib/json/include" \
    "$src/src/Tools/Code/Polar/Pattern_polar_parser.cpp" \
    "$src/src/Tools/Code/Polar/fb_assert.cpp" \
    "$src/src/Module/Decoder/Decoder.cpp" \
    "$here/hybrid.cpp" "$lib" -o "$output"
