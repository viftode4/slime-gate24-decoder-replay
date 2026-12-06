"""A small exact control for signed overlap bounds over two PAM symbols."""
from itertools import product
from socket import gethostname


def lift(mask):
    low = mask & 5
    high = (mask >> 1) & 5
    return (low & 1) | (high & 1) << 1 | ((low ^ high) & 1) << 2 | (
        (low & 4) << 1) | ((high & 4) << 2) | (((low ^ high) & 4) << 3)


words = [lift(mask) for mask in range(16)]
checks = 0
for weights in [(-2, 1, 0, 3, -1, 2), (0, -3, 2, -2, 2, 1), (2, 0, -2, -3, 0, 2)]:
    score = [sum(w for bit, w in enumerate(weights) if mask >> bit & 1) for mask in range(64)]
    negative = [sum(min(0, w) for bit, w in enumerate(weights) if mask >> bit & 1)
                for mask in range(64)]
    for a, b, c in product(words, repeat=3):
        pairs = (a & b, a & c, b & c)
        base = score[a] + score[b] + score[c] - 2 * sum(score[pair] for pair in pairs)
        exact = score[a ^ b ^ c]
        assert base + 4 * score[a & b & c] == exact
        assert base + 4 * max(negative[pair] for pair in pairs) <= exact
        checks += 1
print(f"{gethostname()} verified {checks} exact signed-mask controls.")
