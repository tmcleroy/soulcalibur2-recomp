# SPDX-License-Identifier: GPL-3.0-or-later
"""cloth that ended up inside the body comes back out: where it is under the skin it is lifted to just above it, and the cloth around
goes along, less and less over 3 cm, all layers by the same amount"""
import numpy as np
import snug
from tight import skin_at


def heights(suit, skin):
    V, N, F = snug.join(skin, 'P', 'N'); P = np.concatenate([m['P'] for m in suit]); used = np.zeros(len(P), bool); o = 0
    for m in suit:
        used[np.unique(m['T']) + o] = len(m['T']) > 0; o += len(m['P'])
    used &= (P[:, 1] > .80) & (P[:, 1] < 1.44) & (np.abs(P[:, 0]) < .26); u = np.nonzero(used)[0]
    box = (V[F][..., 1].max(1) > .77) & (V[F][..., 1].min(1) < 1.47) & (np.abs(V[F][..., 0]).min(1) < .30); h, n = [], []
    for c in range(0, len(u), 400):
        a, b, *_ = skin_at(P[u[c:c + 400]], V, N, F[box]); h.append(a); n.append(b)
    return u, np.concatenate(h), np.concatenate(n), P


def out(suit, skin, above=.0012, reach=.03, deepest=.016, tries=3):
    first = None
    for _ in range(tries):
        u, h, n, P = heights(suit, skin); need = np.where((h < -.002) & (h > -deepest), above - h, 0); bad = need > 0
        first = first or (int((h < -.002).sum()), 1e3 * h.min() if len(h) else 0)
        if not bad.any():
            break
        L = np.zeros(len(u)); q, nb = P[u][bad], need[bad]
        for c in range(0, len(u), 300):
            d = np.linalg.norm(P[u[c:c + 300]][:, None] - q[None], axis=2); L[c:c + 300] = (nb * np.clip(1 - (d / reach) ** 2, 0, 1) ** 2).max(1)
        P = P.copy(); P[u] += n * L[:, None]; o = 0
        for m in suit:
            m['P'] = P[o:o + len(m['P'])].copy(); o += len(m['P'])
    u, h, n, P = heights(suit, skin); print('cloth back out of the skin: %d points under it by more than 2 mm (deepest %.1f), now %d' % (*first, (h < -.002).sum()))
    return first
