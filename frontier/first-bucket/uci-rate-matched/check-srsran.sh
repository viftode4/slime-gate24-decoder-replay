#!/usr/bin/env bash
set -euo pipefail
repo=$(realpath "$1")
here=$(dirname "$(realpath "$0")")
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
src="$repo/lib/src/phy"
gcc -std=gnu11 -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -I"$repo/lib/include" "$here/srsran_check.c" \
    "$src"/fec/polar/{polar_chanalloc,polar_code,polar_encoder,polar_encoder_pipelined,polar_rm}.c \
    "$src"/fec/crc.c "$src"/utils/{bit,vector}.c -lm -o "$build/srsran_check"
PYTHONPATH="$here/../crc-evaluator:$here" python3 - "$build/srsran_check" <<'PY'
import random
import subprocess
import sys
from fixture import A, Fixture, image

fixture = Fixture()
rng = random.Random(381212)
payloads = [0] + [1 << i for i in range(A)] + [rng.getrandbits(A) for _ in range(256)]
vectors = subprocess.run([sys.argv[1]], input="".join(f"{word:x}\n" for word in payloads),
                         encoding="ascii", check=True, stdout=subprocess.PIPE).stdout.splitlines()
for word, row in zip(payloads, vectors, strict=True):
    returned_mother, returned_transmitted = row.split()
    mother = image(word, fixture.generator)
    def bits(indices):
        return "".join(str((mother >> i) & 1) for i in indices)
    assert returned_mother == bits(range(fixture.n))
    assert returned_transmitted == bits(fixture.order)
print(f"{len(payloads)} exact mother / transmitted codeword agreements with srsRAN")
PY
