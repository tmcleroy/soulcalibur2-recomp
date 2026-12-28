# SPDX-License-Identifier: GPL-3.0-or-later
"""Suit 323's knit front has, on the disc, a denser patch low on the left which looks like a smudge. Here the knit grows denser evenly towards
its lower end and stays so to the point, as a lining would: the threads' cover (DXT5 alpha) is raised, their colour stays."""
import struct, numpy as np
FROM, FULL, MOST = .62, .80, .9
def even(b, w, h):
    b = bytearray(b); n = w // 4
    for y in range(int(h * FROM) // 4, h // 4):
        for x in range(n):
            p = (y * n + x) * 16   # (cover: the left half's, mirrored)
            q = bytes(b[p:p + 16]) if x < n // 2 else keep[n - 1 - x]
            if x == 0: keep = {}
            if x < n // 2: keep[x] = q
            a0, a1 = q[0], q[1]; t = [a0, a1] + ([((7 - i) * a0 + i * a1) / 7 for i in range(1, 7)] if a0 > a1 else [((5 - i) * a0 + i * a1) / 5 for i in range(1, 5)] + [0, 255])
            k = int.from_bytes(q[2:8], 'little'); a = np.array([t[k >> 3 * i & 7] for i in range(16)], float).reshape(4, 4)
            if x >= n // 2: a = a[:, ::-1]
            s = np.clip(((y * 4 + np.arange(4) + .5) / h - FROM) / (FULL - FROM), 0, 1)[:, None]; s = MOST * s * s * (3 - 2 * s); a = a + (255 - a) * s
            hi, lo = int(np.ceil(a.max())), int(a.min())
            if hi == lo: lo = max(0, hi - 1); hi = lo + 1
            t = np.array([hi, lo] + [((7 - i) * hi + i * lo) / 7 for i in range(1, 7)]); i = np.abs(a.reshape(16, 1) - t).argmin(1)
            b[p:p + 8] = bytes((hi, lo)) + sum(int(v) << 3 * j for j, v in enumerate(i)).to_bytes(6, 'little')
    return bytes(b)
