# SPDX-License-Identifier: GPL-3.0-or-later
"""the neck's cloth, last of all: a coarse strap over fine skin is raised wherever the skin comes through it, at rest and as the
fighter stands and moves, all layers alike and fading over 2 cm (lift.py does the rest of the body)"""
import numpy as np
import snug
from pose import posed
from tight import skin_at

B = np.array([(a, b, 4 - a - b) for a in range(5) for b in range(5 - a)]) / 4.


def out(suit, skin, frames, low=1.44, above=.0011, reach=.022, most=.008, tries=5):
    suit = [m for m in suit if len(m['T'])]; first = None
    P = np.concatenate([m['P'] for m in suit]); at = np.cumsum([0] + [len(m['P']) for m in suit]); T = np.concatenate([np.asarray(m['T']) + o for m, o in zip(suit, at)])
    live = np.concatenate([np.isin(np.arange(len(m['P'])), m.get('cord', [])) for m in suit]) # (the game lays those on the skin itself)
    T = T[(P[T][..., 1].min(1) > low - .02) & ~live[T].any(1)]
    if not len(T):
        return
    v = np.unique(T); v = v[P[v, 1] > low]; moved = np.zeros(len(P))
    if not len(v):
        return # (no cloth as high as the neck)
    for r in range(tries):
        need = np.zeros(len(T) * len(B)); up = np.zeros((len(need), 3)); L = suit + skin
        for f in [None] + list(frames):
            A = L if f is None else posed(L, f); Q = np.concatenate([m['P'] for m in A[:len(suit)]]); V, N, F = snug.join(A[len(suit):], 'P', 'N')
            q = np.einsum('kc,tcx->tkx', B, Q[T]).reshape(-1, 3); c = V[F].mean(1); F_ = F[((c > q.min(0) - .03) & (c < q.max(0) + .03)).all(1)]
            h = np.concatenate([skin_at(q[i:i + 400], V, N, F_)[0] for i in range(0, len(q), 400)])
            need = np.maximum(need, np.where((h < above * .6) & (h > -.014), above - h, 0))
        first = first or (int((need > .001).sum()), 1e3 * need.max()); bad = need > .0002
        if not bad.any():
            break
        q0 = np.einsum('kc,tcx->tkx', B, P[T]).reshape(-1, 3)[bad]; V, N, F = snug.join(skin, 'P', 'N'); c = V[F].mean(1); F_ = F[((c > P[v].min(0) - .03) & (c < P[v].max(0) + .03)).all(1)]
        n = np.concatenate([skin_at(P[v[i:i + 400]], V, N, F_)[1] for i in range(0, len(v), 400)])
        g = np.concatenate([(need[bad] * np.clip(1 - (np.linalg.norm(P[v[i:i + 300]][:, None] - q0[None], axis=2) / reach) ** 2, 0, 1) ** 2).max(1) for i in range(0, len(v), 300)])
        g = np.minimum(g, most - moved[v]) * np.clip((P[v, 1] - low) / .02, 0, 1); moved[v] += g; P = P.copy(); P[v] += n * g[:, None]
        for m, a in zip(suit, at):
            m['P'] = P[a:a + len(m['P'])].copy()
    print('neck cloth raised over the skin: %d spots under it (%.1f mm at most), now %d; raised %.1f mm at most' % (*first, (need > .001).sum(), 1e3 * moved.max()))
