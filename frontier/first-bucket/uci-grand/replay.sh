#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 4 ]]; then
    echo "Usage: $0 AFF3CT_SOURCE LIBSTREAMPU CPU OUTPUT" >&2
    exit 2
fi
src=$(realpath "$1")
lib=$(realpath "$2")
cpu=$3
out=$(realpath "$4")
cd -- "$(dirname -- "$0")"
sha256sum -c PROTOCOL.sha256
sha256sum -c REPLAY-INPUTS.sha256
(cd ../uci-shortened && sha256sum -c PROTOCOL.sha256)
mkdir -- "$out"
{
    hostname
    g++ --version | head -n 1
    taskset -c "$cpu" bash build.sh "$src" "$lib" "$out/hybrid"
    taskset -c "$cpu" g++ -std=c++20 -O3 controls.cpp -o "$out/controls"
    taskset -c "$cpu" "$out/controls"
    sha256sum "$out/hybrid"
    for fixture in repetition shortened; do
        args=()
        if [[ $fixture == shortened ]]; then
            args=(--shortened ../uci-shortened/fixture.py)
        fi
        for panel in matched upper full; do
            result="$out/$fixture-$panel"
            taskset -c "$cpu" python3 benchmark-hybrid.py "$out/hybrid" \
                "$fixture-evaluator-seeds.json" "$result" --cutoffs "$fixture-calibration.json" \
                --panel "$panel" "${args[@]}"
            sha256sum "$result/"*
        done
    done
} | tee "$out/replay.log"
