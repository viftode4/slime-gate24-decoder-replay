"""NR UCI mother-code fixture, A=64, K=75, E=N=128."""
from replay import basis

# TS 38.212 Table 5.3.1.2-1, ranks immediately preceding the original top 64.
from polar_dev import INFORMATION
EXTRA = (15, 52, 23, 76, 82, 56, 27, 97, 39, 84, 29)
CRC = (1 << 11) | (1 << 10) | (1 << 9) | (1 << 5) | 1


def remainder(poly):
    while poly.bit_length() > 11:
        poly ^= CRC << (poly.bit_length() - 12)
    return poly


def polar_transform(word, n):
    stride = 1
    while stride < n:
        for index in range(n):
            if not index & stride and word & (1 << (index + stride)):
                word ^= 1 << index
        stride *= 2
    return word


def crc_code():
    n = 128
    positions = sorted(EXTRA + INFORMATION)
    def inverse_row(i):
        return sum(1 << x for x in range(n) if x & i == i)

    frozen = [inverse_row(i) for i in range(n) if i not in positions]
    remainders = [remainder(1 << (74 - i)) for i in range(64)]
    checks = frozen.copy()
    for j in range(11):
        degree = 10 - j
        row = inverse_row(positions[64 + j])
        for i, rem in enumerate(remainders):
            if rem & (1 << degree):
                row ^= inverse_row(positions[i])
        checks.append(row)

    for i, rem in enumerate(remainders):
        c = (1 << (74 - i)) | rem
        assert remainder(c) == 0
        u = sum(1 << p for j, p in enumerate(positions) if c & (1 << (74 - j)))
        x = polar_transform(u, n)
        assert polar_transform(x, n) == u
        assert all((row & x).bit_count() % 2 == 0 for row in checks)

    columns = [sum(1 << j for j, row in enumerate(checks) if row & (1 << i)) for i in range(n)]
    pivots, generator = basis(columns, range(n))
    mask = sum(1 << (word.bit_length() - 1) for word in generator)
    assert len(pivots) == len(generator) == 64
    assert all((word & mask).bit_count() == 1 for word in generator)
    return (n, checks, generator, mask), len(frozen)
