# SPDX-License-Identifier: GPL-3.0-or-later
"""the two sides of a seam move as one: where one piece's open edge lies on another's (under 1.5 mm apart), both take the
same bones there. Pieces that meet without sharing points otherwise part when the body bends (a slit down the side)"""
import numpy as np
from collections import Counter


def join(suit, near=.0015):
    P = np.concatenate([m['P'] for m in suit]); W = np.concatenate([m['WT'] for m in suit]); o = 0; T = []; C = []
    for m in suit:
        T.append(np.asarray(m['T']).reshape(-1, 3) + o); C.append(np.isin(np.arange(len(m['P'])), m.get('cord', []))); o += len(m['P'])
    T = np.concatenate(T); C = np.concatenate(C)
    u, w = np.unique(np.round(P, 5), axis=0, return_inverse=True); w = w.ravel(); q = w[T]
    n = Counter(tuple(sorted(e)) for f in q for e in ((f[0], f[1]), (f[1], f[2]), (f[2], f[0])) if e[0] != e[1])
    E = np.array([e for e, k in n.items() if k == 1])
    if not len(E):
        return 0
    first = np.zeros(len(u), int); first[w[::-1]] = np.arange(len(P))[::-1]; cord = np.zeros(len(u), bool); cord[w[C]] = True
    A, B = u[E[:, 0]], u[E[:, 1]]; D = B - A; L = (D * D).sum(1) + 1e-12; U = W[first].copy(); new = U.copy(); done = 0; far = 0.
    ids = np.unique(E)
    for i in ids:
        if cord[i]:
            continue
        s = np.clip(((u[i] - A) * D).sum(1) / L, 0, 1); r = np.linalg.norm(u[i] - A - D * s[:, None], axis=1)
        r[(E == i).any(1)] = 9; r[np.isin(E, E[(E == i).any(1)]).any(1)] = 9; r[cord[E].any(1)] = 9; j = r.argmin()
        if r[j] < near:
            x = (1 - s[j]) * U[E[j, 0]] + s[j] * U[E[j, 1]]; far = max(far, abs(x - U[i]).sum() / 2)
            new[i] = (x + U[i]) / 2; done += 1
    if done:   # (twice: the edges a point was matched to have moved half way themselves)
        for _ in range(4):
            U = new.copy()
            for i in ids:
                if cord[i] or (new[i] == W[first[i]]).all():
                    continue
                s = np.clip(((u[i] - A) * D).sum(1) / L, 0, 1); r = np.linalg.norm(u[i] - A - D * s[:, None], axis=1)
                r[(E == i).any(1)] = 9; r[np.isin(E, E[(E == i).any(1)]).any(1)] = 9; r[cord[E].any(1)] = 9; j = r.argmin()
                if r[j] < near:
                    new[i] = (U[i] + (1 - s[j]) * U[E[j, 0]] + s[j] * U[E[j, 1]]) / 2
        W2 = new[w]; ch = np.isin(w, ids) & ~C; W2 = np.where(ch[:, None], W2, W); o = 0
        for m in suit:
            m['WT'] = W2[o:o + len(m['P'])]; o += len(m['P'])
    print('seams joined: %d edge points share the bones of the other side (most differed by %.2f)' % (done, far))
    return done
