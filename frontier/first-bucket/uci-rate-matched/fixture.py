"""3GPP TS 38.212 V16.11.0 §5.1, §5.3.1, §5.4.1 and §6.3.1."""
from collections import Counter
import json
from pathlib import Path
import random

from replay import image, inverse_row, remainder, transform

A, E = 64, 144
CRC = 0xE21
LENGTH = 11
K = A + LENGTH
SUBBLOCK = (0, 1, 2, 4, 3, 5, 6, 7, 8, 16, 9, 17, 10, 18, 11, 19,
            12, 20, 13, 21, 14, 22, 15, 23, 24, 25, 26, 28, 27, 29, 30, 31)
SCALE = 256


def mother_length(k, e):
    n1 = (e - 1).bit_length()
    if 8 * e <= 9 * (1 << (n1 - 1)) and 16 * k < 9 * e:
        n1 -= 1
    n2 = (8 * k - 1).bit_length()
    return 1 << max(5, min(n1, n2, 10))


def transmission_order(n, e):
    assert e >= n >= 32
    block = n // 32
    sequence = [SUBBLOCK[(i % n) // block] * block + i % block for i in range(e)]
    t = next(i for i in range(1, e + 1) if i * (i + 1) // 2 >= e)
    triangle = [[None] * (t - i) for i in range(t)]
    at = 0
    for row in triangle:
        for j in range(len(row)):
            if at < e:
                row[j] = sequence[at]
                at += 1
    order = [triangle[i][j] for j in range(t) for i in range(t - j)
             if triangle[i][j] is not None]
    assert len(order) == e
    assert Counter(order) == Counter(sequence)
    return order


class Fixture:
    def __init__(self):
        self.n = n = mother_length(K, E)
        assert n == 128
        reliability = json.loads(Path(__file__).with_name("reliability128.json").read_text())
        assert sorted(reliability) == list(range(n))
        self.enabled = enabled = sorted(reliability[-K:])
        self.frozen = frozen = [inverse_row(i, n) for i in range(n) if i not in enabled]
        remainders = [remainder(1 << (K - 1 - i), CRC) for i in range(A)]
        self.checks = checks = list(frozen)
        for j in range(LENGTH):
            row = inverse_row(enabled[A + j], n)
            for i, rem in enumerate(remainders):
                if rem & (1 << (LENGTH - 1 - j)):
                    row ^= inverse_row(enabled[i], n)
            checks.append(row)
        self.generator = []
        self.payload_mask = sum(1 << i for i in enabled[:A])
        for i, rem in enumerate(remainders):
            with_crc = (1 << (K - 1 - i)) | rem
            u = sum(1 << pos for j, pos in enumerate(enabled) if with_crc & (1 << (K - 1 - j)))
            word = transform(u, n)
            assert all((word & row).bit_count() % 2 == 0 for row in checks)
            assert transform(word, n) & self.payload_mask == 1 << enabled[i]
            self.generator.append(word)
        self.order = transmission_order(n, E)
        assert sorted(Counter(self.order).values()) == [1] * (2 * n - E) + [2] * (E - n)

    def batch(self, seed, snr, frames):
        sigma = (2 * A / E * 10 ** (snr / 10)) ** -0.5
        scale = 2 / (SCALE * sigma**2)
        rng = random.Random(seed)
        for _ in range(frames):
            sent = image(rng.getrandbits(A), self.generator)
            combined = [0.] * self.n
            for i in self.order:
                combined[i] += rng.gauss(-1 if sent & (1 << i) else 1, sigma)
            yield sent, [round(SCALE * y) for y in combined], scale
