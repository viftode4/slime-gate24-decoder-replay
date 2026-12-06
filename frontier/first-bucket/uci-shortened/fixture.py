"""Shortened NR UCI fixture, ETSI TS 138 212 V16.11.0 §§5.1, 5.3.1, 5.4.1 and 6.3.1."""

import json
from pathlib import Path
import random
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "crc-evaluator"))
from replay import image, inverse_row, remainder, transform

A, E = 64, 112
CRC = 0xE21
LENGTH = 11
K = A + LENGTH
SCALE = 256
RECEIVED_MAX = 4095
KNOWN_ZERO = 1 << 19
SUBBLOCK = (0, 1, 2, 4, 3, 5, 6, 7, 8, 16, 9, 17, 10, 18, 11, 19,
            12, 20, 13, 21, 14, 22, 15, 23, 24, 25, 26, 28, 27, 29, 30, 31)


def mother_length(k, e):
    """TS 38.212 §5.3.1 with nmax=10 for UCI."""
    n1 = (e - 1).bit_length()
    if 8 * e <= 9 * (1 << (n1 - 1)) and 16 * k < 9 * e:
        n1 -= 1
    n2 = (8 * k - 1).bit_length()
    return 1 << max(5, min(n1, n2, 10))


def subblock_order(n):
    block = n // 32
    return [SUBBLOCK[i // block] * block + i % block for i in range(n)]


def coded_bit_interleaver(sequence):
    e = len(sequence)
    t = next(i for i in range(1, e + 1) if i * (i + 1) // 2 >= e)
    addresses = [(i, j) for i in range(t) for j in range(t - i)][:e]
    triangle = dict(zip(addresses, sequence, strict=True))
    return [triangle[i, j] for j in range(t) for i in range(t - j) if (i, j) in triangle]


class Fixture:
    def __init__(self):
        self.n = n = mother_length(K, E)
        assert n == 128 and E < n and 16 * K > 7 * E
        subblocks = subblock_order(n)
        self.shortened = tuple(sorted(subblocks[E:]))
        self.shortened_mask = sum(1 << i for i in self.shortened)
        self.order = coded_bit_interleaver(subblocks[:E])
        assert len(set(self.order)) == E
        assert set(self.order).isdisjoint(self.shortened)

        reliability_path = HERE.parent / "uci-rate-matched" / "reliability128.json"
        reliability = json.loads(reliability_path.read_text())
        assert sorted(reliability) == list(range(n))
        eligible = [i for i in reliability if i not in self.shortened]
        self.enabled = enabled = sorted(eligible[-K:])
        self.frozen_indices = [i for i in range(n) if i not in enabled]
        self.frozen = [inverse_row(i, n) for i in self.frozen_indices]
        self.checks = checks = list(self.frozen)

        # All unconstrained polar input basis words vanish at shortened positions.
        assert all(not (transform(1 << pos, n) & self.shortened_mask) for pos in enabled)
        remainders = [remainder(1 << (K - 1 - i), CRC) for i in range(A)]
        for j in range(LENGTH):
            row = inverse_row(enabled[A + j], n)
            for i, rem in enumerate(remainders):
                if rem & (1 << (LENGTH - 1 - j)):
                    row ^= inverse_row(enabled[i], n)
            checks.append(row)

        self.payload_mask = sum(1 << i for i in enabled[:A])
        self.generator = []
        for i, rem in enumerate(remainders):
            with_crc = (1 << (K - 1 - i)) | rem
            assert remainder(with_crc, CRC) == 0
            u = sum(1 << pos for j, pos in enumerate(enabled) if with_crc & (1 << (K - 1 - j)))
            word = transform(u, n)
            assert all((word & row).bit_count() % 2 == 0 for row in checks)
            assert transform(word, n) & self.payload_mask == 1 << enabled[i]
            self.generator.append(word)
        assert K == len(self.enabled) and n - A == len(checks)
        assert E * RECEIVED_MAX < KNOWN_ZERO
        assert len(self.shortened) * KNOWN_ZERO + E * RECEIVED_MAX < 1 << 24

    def batch(self, seed, snr, frames):
        sigma = (2 * A / E * 10 ** (snr / 10)) ** -0.5
        scale = 2 / (SCALE * sigma**2)
        rng = random.Random(seed)
        for _ in range(frames):
            sent = image(rng.getrandbits(A), self.generator)
            llr = [KNOWN_ZERO] * self.n
            for i in self.order:
                sample = rng.gauss(-1 if sent & (1 << i) else 1, sigma)
                llr[i] = min(RECEIVED_MAX, max(-RECEIVED_MAX, round(SCALE * sample)))
            yield sent, llr, scale
