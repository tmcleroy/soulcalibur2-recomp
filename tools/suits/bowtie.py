# SPDX-License-Identifier: GPL-3.0-or-later
"""a bow at the throat or on a shoulder is one stiff piece: its loops and its knot all have the joints of the cloth it is sewn to (each
with its own bit of neck, they came apart and folded)"""
import numpy as np


def stiff(suit, low=1.43):
    P = np.concatenate([m['P'] for m in suit]); W = np.concatenate([m['WT'] for m in suit]); o = 0; T = []
    for m in suit:
        T.append(np.asarray(m['T']).reshape(-1, 3) + o); o += len(m['P'])
    T = np.concatenate(T); _, iv = np.unique(np.round(P, 5), axis=0, return_inverse=True); iv = iv.ravel(); E = iv[T]; lab = np.arange(iv.max() + 1)
    while True:
        l = lab.copy()
        for x, y in ((0, 1), (1, 2), (2, 0)):
            np.minimum.at(l, E[:, x], lab[E[:, y]]); np.minimum.at(l, E[:, y], lab[E[:, x]])
        l = l[l]
        if (l == lab).all():
            break
        lab = l
    lab = lab[iv]; used = np.zeros(len(P), bool); used[T.ravel()] = True; bits = [np.nonzero((lab == l) & used)[0] for l in np.unique(lab[T[:, 0]])]
    ring = lambda v: np.ptp(P[v, 2]) > .07 and P[v, 0].min() < -.03 and P[v, 0].max() > .03
    bits = [v for v in bits if len(v) > 7 and np.ptp(P[v], axis=0).max() < .16 and P[v, 1].min() > low and not ring(v)]; near = lambda a, b: np.sqrt(((P[a][:, None] - P[b][None]) ** 2).sum(2))
    bows = []
    for v in bits:
        a = [w for w in bows if near(v, w).min() < .006]; bows = [w for w in bows if not any(w is x for x in a)] + [np.concatenate([v] + a)]
    n = 0; st = np.zeros(len(P), bool); every = np.nonzero(used & (P[:, 1] > low - .03))[0]
    for v in bows:
        thick = np.sort(np.linalg.svd(P[v] - P[v].mean(0), compute_uv=False))[0] / len(v) ** .5
        rest = np.setdiff1d(every, v)
        if thick < .003 or not len(rest):   # (a flat patch on the skin is no bow)
            continue
        d = near(rest, v).min(1)
        if d.min() > .02:
            continue
        w = W[rest[d < d.min() + .004]].mean(0); k = np.argsort(-w)[3:]; w[k] = 0; W[v] = w / w.sum(); st[v] = True; n += 1
    o = 0
    for m in suit:
        k = len(m['P']); s = np.nonzero(st[o:o + k])[0]
        if len(s):
            m['WT'] = W[o:o + k].copy(); m['stiff'] = s
        o += k
    if n:
        print('stiff bows: %d, %d points' % (n, st.sum()))
