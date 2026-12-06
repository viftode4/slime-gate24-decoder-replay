#!/usr/bin/env bash
set -euo pipefail

repo=$(realpath "$1")
here=$(dirname "$(realpath "$0")")
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
src="$repo/lib/src/phy"

python3 -B - "$here/../uci-rate-matched/srsran_check.c" "$build/check.c" <<'PY'
from pathlib import Path
import sys
text = Path(sys.argv[1]).read_text()
assert text.count("E = 144") == text.count("    uint64_t payload;") == 1
text = text.replace("E = 144", "E = 112")
text = text.replace("    uint64_t payload;", r"""    printf("information");
    for (int i = 0; i < K; ++i) printf(" %u", (unsigned)code.K_set[i]);
    putchar('\n');
    printf("frozen");
    for (int i = 0; i < code.F_set_size; ++i) printf(" %u", (unsigned)code.F_set[i]);
    putchar('\n');
    srsran_polar_rm_t dematcher = {0};
    float labels[E], recovered[N];
    for (int i = 0; i < E; ++i) labels[i] = (float)(i + 1);
    if (srsran_polar_rm_rx_init_f(&dematcher) ||
        srsran_polar_rm_rx_f(&dematcher, labels, recovered, E, code.n, K, 1)) return 1;
    printf("rate_recovery");
    for (int i = 0; i < N; ++i) printf(" %.9g", (double)recovered[i]);
    putchar('\n');
    srsran_polar_rm_rx_free_f(&dematcher);
    uint64_t payload;""")
Path(sys.argv[2]).write_text(text)
PY

gcc -std=gnu11 -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -I"$repo/lib/include" "$build/check.c" \
    "$src"/fec/polar/{polar_chanalloc,polar_code,polar_encoder,polar_encoder_pipelined,polar_rm}.c \
    "$src"/fec/crc.c "$src"/utils/{bit,vector}.c -lm -o "$build/srsran_check"

PYTHONPATH="$here" python3 -B - "$build/srsran_check" <<'PY'
import random
import subprocess
import sys
from fixture import A, E, Fixture, image

fixture = Fixture()
rng = random.Random(381212112)
payloads = [0] + [1 << i for i in range(A)] + [rng.getrandbits(A) for _ in range(256)]
vectors = subprocess.run([sys.argv[1]], input="".join(f"{word:x}\n" for word in payloads),
                         encoding="ascii", check=True, stdout=subprocess.PIPE).stdout.splitlines()
information, frozen, decoder_map, *words = vectors
assert information.split()[0] == "information"
assert list(map(int, information.split()[1:])) == fixture.enabled
assert frozen.split()[0] == "frozen"
assert sorted(map(int, frozen.split()[1:])) == fixture.frozen_indices
assert decoder_map.split()[0] == "rate_recovery"
recovered = list(map(float, decoder_map.split()[1:]))
assert len(recovered) == fixture.n
assert [recovered[i] for i in fixture.order] == list(range(1, E + 1))
assert all(recovered[i] > E for i in fixture.shortened)
for payload, row in zip(payloads, words, strict=True):
    returned_mother, returned_transmitted = row.split()
    mother = image(payload, fixture.generator)
    def bits(indices):
        return "".join(str((mother >> i) & 1) for i in indices)
    assert returned_mother == bits(range(fixture.n))
    assert returned_transmitted == bits(fixture.order)
    assert mother & fixture.shortened_mask == 0
print("Exact information and frozen sets, deinterleaving order, and shortened positions agree with srsRAN")
print(f"{len(payloads)} exact mother / transmitted codeword agreements with srsRAN")
PY
