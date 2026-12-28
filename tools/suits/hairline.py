# SPDX-License-Identifier: GPL-3.0-or-later
"""Ivy's nape: her head's picture has hair painted down to the row her neck is held at (VMAX, over the shadow of her collar), so it ran down
to the join as streaks. The corner of the picture under her real hair's tips becomes the skin beside it."""
import struct, numpy as np
W, H, AT, X0, Y0, Y1 = 128, 256, 20736, 72, 232, 248   # (the picture, where it is in the model's data, and the blocks to paint)
def paint(t):
    t = np.array(t, float); assert t.shape[:2] == (H, W); s = t[242:246, 58:70, :3].mean((0, 1)) * [.97, .925, .945]; y = np.arange(Y0, Y1)[:, None, None]; x = np.arange(X0, W)[None, :, None]; f = lambda v, a, b: (lambda q: q * q * (3 - 2 * q))(np.clip((v - a) / (b - a), 0, 1))
    k = f(y, 231, 239) * f(x, 71, 78); t[Y0:Y1, X0:, :3] = t[Y0:Y1, X0:, :3] * (1 - k) + s * k; return t
def block(p):   # one 4x4 piece as DXT1: its two ends along its own longest way, always the four-colour kind
    q = p.reshape(16, 3); c = q.mean(0); v = np.linalg.svd(q - c, full_matrices=False)[2][0]; a = (q - c) @ v; e = [c + v * a.max(), c + v * a.min()]
    pk = lambda r: (lambda z: int(z[0]) << 11 | int(z[1]) << 5 | int(z[2]))(np.round(np.clip(r, 0, 255) * [31 / 255, 63 / 255, 31 / 255])); a, b = pk(e[0]), pk(e[1])
    if a < b: a, b = b, a
    if a == b: return struct.pack('<HHI', a, b, 0)
    un = lambda z: np.array([(z >> 11) * 255 / 31, (z >> 5 & 63) * 255 / 63, (z & 31) * 255 / 31]); A, B = un(a), un(b); P = np.stack([A, B, (2 * A + B) / 3, (A + 2 * B) / 3]); i = ((q[:, None] - P) ** 2).sum(2).argmin(1)
    return struct.pack('<HHI', a, b, sum(int(k) << 2 * n for n, k in enumerate(i)))
def model(m, dxt):
    """the same in the fighter's own model file"""
    m = bytearray(m); o = struct.unpack_from('<I', m, 0x18)[0] + AT; t = dxt(bytes(m[o:o + W * H // 2]), W, H, 12); n = paint(t)
    assert np.abs(t[245, [0, 40, 100], :3] - [[178, 115, 107], [186, 134, 123], [154, 103, 99]]).max() < 14, 'not the picture with her ear and hair'
    for y in range(Y0, Y1, 4):
        for x in range(X0, W, 4): p = o + (y // 4 * (W // 4) + x // 4) * 8; m[p:p + 8] = block(n[y:y + 4, x:x + 4, :3])
    return bytes(m)
