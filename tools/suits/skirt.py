# SPDX-License-Identifier: GPL-3.0-or-later
"""a skirt the game swings (runtime/sc2_straps.c, "XSTASL02"): evenly spaced strands round it, from where it leaves the hips to its hem,
each a line of points in no triangle, and where between two strands each of its own points lies"""
import struct
import numpy as np
import xstrings as xs

STRANDS, NODES, TOP = 24, 5, 1.0


def find(suit):
    """the skirts among a suit's cloth: (piece, its points) joined by place, as wide as the hips and down to well below them"""
    ms = [m for m in suit if len(m['T'])]
    if not ms:
        return []
    at = np.cumsum([0] + [len(m['P']) for m in ms]); P = np.concatenate([m['P'] for m in ms]); T = np.concatenate([np.asarray(m['T']) + o for m, o in zip(ms, at)])
    u, iv = np.unique(np.round(P, 5), axis=0, return_inverse=True); iv = iv.ravel(); G = iv[T]
    lab = xs.components(len(u), np.concatenate([G[:, :2], G[:, 1:]])); used = np.zeros(len(P), bool); used[T.ravel()] = True; out = []
    for l in np.unique(lab[G[:, 0]]):
        v = np.nonzero((lab[iv] == l) & used)[0]
        out.append(([(m, v[(v >= a) & (v < b)] - a) for m, a, b in zip(ms, at, at[1:]) if ((v >= a) & (v < b)).any()], T[lab[G[:, 0]] == l], P))
    return out


def swing(suit, legs, ends=None):
    """legs: the skin; a skirt hangs clear of it. ends: her hip and knee joints and the number of each thigh's joint, which it stays outside of"""
    from snug import join
    V = np.concatenate([m['P'][np.unique(m['T'])] for m in legs if len(m['T'])]); V = V[(V[:, 1] < 1.05) & (V[:, 1] > .5) & (np.abs(V[:, 0]) < .32)]
    parts = []; lines = []
    ba = np.array([(i, j, 10 - i - j) for i in range(11) for j in range(11 - i)]) / 10.
    for of, T, P in find(suit):
        q = P[np.unique(T)]; low = q[q[:, 1] < TOP]
        if len(low) < 20 or np.ptp(low[:, 0]) < .26 or np.ptp(low[:, 2]) < .14:
            continue
        gap = np.array([np.linalg.norm(V - p, axis=1).min() for p in low[low[:, 1] < low[:, 1].min() + .05]])
        if (gap > .02).mean() < .4:      # shorts and bottoms lie on the skin
            continue
        W = np.zeros((len(P), suit[0]['WT'].shape[1])); o = 0
        for m in [m for m in suit if len(m['T'])]:
            W[o:o + len(m['P'])] = m['WT']; o += len(m['P'])
        k = P[T][:, :, 1].min(1) < TOP + .02; S = np.einsum('kc,tcx->tkx', ba, P[T[k]]).reshape(-1, 3); SW = np.einsum('kc,tcx->tkx', ba, W[T[k]]).reshape(-1, W.shape[1])
        c = np.array([0, 0, (low[:, 2].min() + low[:, 2].max()) / 2]); ang = np.arctan2(S[:, 0], S[:, 2] - c[2]); r = np.hypot(S[:, 0], S[:, 2] - c[2]); rows = []; miss = 0
        for i in range(STRANDS):
            a = 2 * np.pi * i / STRANDS; d = np.abs((ang - a + np.pi) % (2 * np.pi) - np.pi); near = d * r < .03
            if near.sum() < 10:
                miss += 1; rows.append(None); continue
            s, w = S[near], SW[near]; side = d[near] * r[near]; hem = s[side < side.min() + .008][:, 1].min(); y = np.linspace(TOP, hem, NODES)
            j = [(((s[:, 1] - z) ** 2 + (side * 1.) ** 2).argmin()) for z in y]; rows.append((s[j], w[j], TOP, hem))
        if miss:
            print('skirt left still: open on %d of %d sides' % (miss, STRANDS)); continue
        base = STRANDS * len(lines)
        lines.append(rows); hems = np.array([h[3] for h in rows])
        for m, v in of:
            p = m['P'][v]; b = p[:, 1] < TOP; v, p = v[b], p[b]
            if not len(v):
                continue
            a = (np.arctan2(p[:, 0], p[:, 2] - c[2]) / (2 * np.pi) * STRANDS) % STRANDS; i = np.floor(a).astype(int) % STRANDS; f = a - np.floor(a); h = hems[i] * (1 - f) + hems[(i + 1) % STRANDS] * f
            parts.append((m, v, base + i, np.clip((TOP - p[:, 1]) / (TOP - h), 0, 1) * (NODES - 1), f)); m['cord'] = np.union1d(m.get('cord', np.zeros(0, int)), v).astype(int)
        print('skirt swings: %d points, hem %.2f..%.2f, longest %.0f mm' % (sum(len(x[1]) for x in parts), hems.min(), hems.max(), 1e3 * max(np.linalg.norm(np.diff(h[0], axis=0), axis=1).sum() for h in rows)))
        break      # (one a suit)
    if not lines:
        return 0
    m = parts[0][0]; o = len(m['P']); q = np.concatenate([h[0] for h in lines[0]]); w = np.concatenate([h[1] for h in lines[0]]); n = len(q)
    w = np.where(w >= np.sort(w, 1)[:, [-4]], w, 0); w[w < .03] = 0; w /= w.sum(1, keepdims=True)
    thick = (0., 0.)
    if ends:
        P_ = np.concatenate([y['P'] for y in legs]); W_ = np.concatenate([y['WT'] for y in legs]); a = []; b = []
        for hip, knee, j in ends:
            k = W_[:, j] > .6; ab = knee - hip; t = (P_[k] - hip) @ ab / (ab @ ab); d = np.linalg.norm(P_[k] - hip - t[:, None] * ab, axis=1); a.append(np.percentile(d[(t > .1) & (t < .45)], 92)); b.append(np.percentile(d[(t > .75) & (t < 1)], 92))
            q = np.concatenate([q, [hip, knee]]); e = np.zeros((2, W_.shape[1])); e[:, j] = 1; w = np.concatenate([w, e])
        at_ = (np.mean(a), np.mean(b)); slope = (at_[1] - at_[0]) / .6; thick = (at_[0] - .27 * slope + .007, at_[1] + .13 * slope + .007); n = len(q); print('thighs %.0f and %.0f mm thick, kept out of the skirt' % (2e3 * thick[0], 2e3 * thick[1]))
    for f, v in list(m.items()):
        if isinstance(v, np.ndarray) and len(v) == o and f not in ('T', 'tex', 'mat', 'cord'):
            add = dict(P=q, S0=q + [9, 9, 9], N=q * 0 + [0, 0, 1.], SN=q * 0 + [0, 0, 1.], WT=w, UV=np.c_[np.arange(n) * 1e-4, np.full(n, .555)]).get(f)
            m[f] = np.concatenate([v, add if add is not None else np.repeat(v[:1], n, 0)])
    k = STRANDS * NODES; m['skirt'] = dict(R=(o + np.arange(k)).reshape(STRANDS, NODES), bound=parts, legs=o + np.arange(k, n), thick=thick)
    return 1


def pack(m, c, number):
    b = []
    for x, v, i, t, f in c['bound']:
        for a, j, d, e in zip(v, i, t, f):
            k = number(x, a)
            if k is not None:
                b.append(struct.pack('<2H2f', k, j, d, e))
    R = [number(m, a, True) for a in c['R'].ravel()]
    L = [(number(m, a, True), number(m, b_, True), 0) for a, b_ in np.asarray(c['legs']).reshape(-1, 2)]
    out = b'XSTASL02' + struct.pack('<4HI3f', STRANDS, NODES, len(L), 1, len(b), 0., *c['thick']) + np.asarray(R, '<u2').tobytes() + np.asarray(L, '<u2').tobytes()
    return out + bytes(-len(out) % 4) + b''.join(b)
