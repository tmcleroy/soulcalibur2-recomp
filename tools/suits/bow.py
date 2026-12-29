# SPDX-License-Identifier: GPL-3.0-or-later
"""a bow tied at the back hangs from its knot: all of it goes with the skin under the knot, as stiff as it is, instead of
with bones of its own choosing (it floated 4-7 cm off the back when the fighter bent forward)"""
import numpy as np
import xstrings as xs


def tie(suit, skin, near=.06):
    SP = np.concatenate([m['P'] for m in skin]); SW = np.concatenate([m['WT'] for m in skin]); bows = []
    for m in suit:
        T, P = np.asarray(m['T']), m['P']
        if not len(T):
            continue
        _, iv = np.unique(np.round(P, 5), axis=0, return_inverse=True); iv = iv.ravel(); q = iv[T]
        lab = xs.components(iv.max() + 1, np.concatenate([q[:, :2], q[:, 1:]]))[iv]
        for l in np.unique(lab[T[:, 0]]):
            v = np.unique(T[lab[T[:, 0]] == l])
            if 'cord' in m and np.isin(v, m['cord']).any():
                continue
            p = P[v]; e = np.ptp(p, axis=0)
            # small, behind her, in the middle, above the hips, and not a band: loops and loose ends
            if len(v) >= 20 and p[:, 2].max() < 0 and p[:, 1].min() > 1.0 and p[:, 1].max() < 1.45 and abs(p[:, 0].mean()) < .05 and e[0] < .10 and .02 < e[1] < .30:
                bows.append((m, v, p[p[:, 1].argmax()], p))
    done = 0
    while bows:   # the loops and ends of one bow share their knot
        k0 = max(bows, key=lambda b: b[2][1])[2]; own = [b for b in bows if np.linalg.norm(b[2] - k0) < near]; bows = [b for b in bows if not any(b is o for o in own)]
        d = np.linalg.norm(SP - k0, axis=1); k = np.argsort(d)[:12]; w = 1 / (d[k] + .003) ** 2; W = (SW[k] * w[:, None]).sum(0)
        W = np.where(W >= np.sort(W)[-3], W, 0); W /= W.sum()
        for m, v, _, p in own:
            m['WT'][v] = W; done += 1
    if done:
        print('bows tied to the skin under their knot: %d loops and ends' % done)
    return done
