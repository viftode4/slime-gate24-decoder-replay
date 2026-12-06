#!/usr/bin/env bash
set -euo pipefail

src=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
here=$(cd "$(dirname "$0")" && pwd)
test "$(git -C "$src" rev-parse HEAD)" = f6aabe7fbbc5e33bcb5ad84b5d268576e8a495f4
test "$(git -C "$src/lib/MIPP" rev-parse HEAD)" = 9582f844b2b111829d3aa52f97ebd1efcec66ac7
test "$(git -C "$src/lib/streampu" rev-parse HEAD)" = 305785a8158cc59e64b28f261b201d2112569d2b
cmake -S "$src/lib/streampu" -B "$out/spu" -DCMAKE_BUILD_TYPE=Release \
    -DSPU_BENCHMARK=OFF -DSPU_TESTS=OFF -DSPU_STACKTRACE=OFF -DSPU_COLORS=OFF
cmake --build "$out/spu" --target spu-static-lib -j "${BUILD_JOBS:-2}"
args=(-std=c++17 -O3 -march=native -pthread
      -I"$src/include" -I"$src/lib/MIPP/include" -I"$src/lib/streampu/include"
      -I"$src/lib/streampu/lib/rang/include" -I"$src/lib/streampu/lib/json/include"
      "$src/src/Module/Decoder/Decoder.cpp"
      "$src/src/Tools/Code/Polar/Pattern_polar_parser.cpp"
      "$src/src/Tools/Code/Polar/fb_assert.cpp")
for name in proof uci_stream; do
    "${CXX:-g++}" "${args[@]}" "$here/$name.cpp" "$out/spu/lib/libstreampu.a" -o "$out/$name"
done
