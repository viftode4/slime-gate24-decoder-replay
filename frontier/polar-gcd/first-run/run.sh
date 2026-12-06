#!/usr/bin/env bash
set -euo pipefail

if (( $# < 2 || $# > 3 )); then
    echo "Usage: $0 SEEDS.json RESULT.json [PREVIOUS_RESULT.json]" >&2
    exit 2
fi
seed=$(realpath "$1")
output=$(realpath -m "$2")
expected=()
if (( $# == 3 )); then expected=(--expected "$(realpath "$3")"); fi
if [[ -e "$output" ]]; then echo "Output already exists" >&2; exit 2; fi
cd "$(dirname "$0")"
sha256sum -c SHA256SUMS
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
g++ -std=c++17 -O3 -march=native -Wall -Wextra -Werror bp-osd/stronger/frontier.cpp -o "$build/decode"
python3 replay_gate.py "$build/decode" "$seed" "$output" "${expected[@]}"
