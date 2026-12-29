# SPDX-License-Identifier: GPL-3.0-or-later
"""what touches in the file touches on her: points of the cloth that lie on one another in DOAXBV's suit (or on another
piece's open edge) are put together again, with the same bones. The steps before move each piece by itself, and left
hairlines between them, up to 3 mm wide"""
import numpy as np
from collections import Counter


def close(suit, eps=3e-4, far=.005):
    S = np.concatenate([m['S0'] for m in suit]); P = np.concatenate([m['P'] for m in suit]); W = np.concatenate([m['WT'] for m in suit]); o = 0; T = []
    for m in suit:
        T.append(np.asarray(m['T']).reshape(-1, 3) + o); o += len(m['P'])
    T = np.concatenate(T); I = np.unique(T); X = S[I].astype('f4'); lab = np.arange(len(I))
    pairs = np.concatenate([np.argwhere(((X[c:c + 500, None] - X[None]) ** 2).sum(2) < eps ** 2) + [c, 0] for c in range(0, len(I), 500)]); pairs = pairs[pairs[:, 0] < pairs[:, 1]]
    pairs = pairs[np.linalg.norm(P[I[pairs[:, 0]]] - P[I[pairs[:, 1]]], axis=1) < far]   # (a fringe that was hung stays hung)
    while True:
        old = lab.copy(); m = np.minimum(lab[pairs[:, 0]], lab[pairs[:, 1]]); np.minimum.at(lab, pairs[:, 0], m); np.minimum.at(lab, pairs[:, 1], m); lab = lab[lab]
        if (lab == old).all():
            break
    n = np.bincount(lab, minlength=len(I)).astype(float); sp = np.zeros((len(I), 3)); sw = np.zeros((len(I), W.shape[1])); np.add.at(sp, lab, P[I]); np.add.at(sw, lab, W[I])
    p = sp[lab] / n[lab][:, None]; w = sw[lab] / n[lab][:, None]; moved = np.linalg.norm(p - P[I], axis=1); P[I] = p; W[I] = w
    # a point on another piece's open edge, between its corners
    g = np.full(len(S), -1); g[I] = lab; q = g[T]; c = Counter(tuple(sorted(e)) for f in q for e in ((f[0], f[1]), (f[1], f[2]), (f[2], f[0])) if e[0] != e[1]); E = np.array([e for e, k in c.items() if k == 1]); on = 0; most = 0.
    if len(E):
        A, B = S[I[E[:, 0]]], S[I[E[:, 1]]]; D = B - A; L = (D * D).sum(1) + 1e-12; todo = []
        for i in np.unique(E):
            x = S[I[i]]; s = ((x - A) * D).sum(1) / L; r = np.linalg.norm(x - A - D * np.clip(s, 0, 1)[:, None], axis=1); r[(E == i).any(1) | (s < .02) | (s > .98)] = 9; j = r.argmin()
            if r[j] < 5e-4:
                a, b = I[E[j, 0]], I[E[j, 1]]; todo.append((i, a, b, s[j]))
        for _ in range(3):
            for i, a, b, s in todo:
                k = I[lab == i]; z = P[a] * (1 - s) + P[b] * s; d = np.linalg.norm(z - P[k[0]])
                if d < far:
                    most = max(most, d); P[k] = z; W[k] = W[a] * (1 - s) + W[b] * s; on += 1
    o = 0
    for m in suit:
        m['P'] = P[o:o + len(m['P'])].copy(); m['WT'] = W[o:o + len(m['P'])].copy(); o += len(m['P'])
    print('seams closed: %d points were apart, up to %.1f mm; %d on an edge, up to %.1f mm' % ((moved > 5e-5).sum(), 2e3 * moved.max(), on // 3, 1e3 * most))


def bridge(suit, skin=()):
    """the short strap between two cups is carried by its two ends: its middle must not follow the skin or the belly behind it"""
    import xstrings as xs
    for m in suit:
        T = np.asarray(m['T']); S = m['S0']
        if not len(T):
            continue
        iv = np.unique(np.round(S, 5), axis=0, return_inverse=True)[1].ravel(); q = iv[T]
        lab = xs.components(iv.max() + 1, np.concatenate([q[:, :2], q[:, 1:]]))[iv]
        for l in np.unique(lab[T[:, 0]]):
            v = np.unique(T[lab[T[:, 0]] == l]); p = S[v]; x = p[:, 0]
            if not (x.min() < -.005 and x.max() > .005 and np.ptp(x) < .09 and np.ptp(p[:, 1]) < .012 and np.ptp(p[:, 2]) < .015 and p[:, 2].min() > .04 and p[:, 1].min() > .24):
                continue
            a, b = v[x < x.min() + .0015], v[x > x.max() - .0015]; f = ((x - x.min()) / np.ptp(x))[:, None]
            k = ~np.isin(v, np.r_[a, b]); m['WT'][v[k]] = (m['WT'][a].mean(0) * (1 - f) + m['WT'][b].mean(0) * f)[k]   # (its ends stay as the cups have them)
            # and it runs straight from cup to cup, its own thickness round the line: laid on her it sank into the hollow there, with kinks
            A, B = m['P'][a].mean(0), m['P'][b].mean(0); q0 = p[x < x.min() + .0015].mean(0); q1 = p[x > x.max() - .0015].mean(0); m['P'] = m['P'].copy()
            m['P'][v[k]] = (A * (1 - f) + B * f + (p - (q0 * (1 - f) + q1 * f)) * 1.1)[k]; m.setdefault('straight', []).append((v[k], m['P'][v[k]].copy()))
            c = np.concatenate([m['P'][v]]); most = 0
            for y in skin:   # and the skin right behind it goes with it, less and less over 45 mm: else it comes out over it
                d = np.sqrt(((y['P'][:, None] - c[None]) ** 2).sum(2)); j = d.argmin(1); z = np.clip(1 - (d.min(1) - .012) / .045, 0, 1) * (np.abs(y['P'][:, 0]) < .06); z = (z * z * (3 - 2 * z))[:, None]
                y['WT'] = y['WT'] * (1 - z) + m['WT'][v][j] * z; most += int((z > .01).sum())
            print('skin behind it: %d points' % most)
            print('bridge between the cups: %d points, %.0f mm, carried by its ends' % (len(v), 1e3 * np.ptp(x)))


def sink(suit, skin, gap=.0015, most=.004, low=1.40):
    """skin right under the cloth of the shoulders and collarbones, but not low enough to stay there, is put `gap` under it:
    a ridge of it came out between the corners of the cloth over it. Only skin the cloth covers moves"""
    A, B, C = [], [], []
    for m in suit:
        T = np.asarray(m['T'])
        if len(T):
            T = T[~np.isin(T, m['cord']).any(1)] if 'cord' in m else T; p = m['P'][T]; k = p[:, :, 1].max(1) > low; A.append(p[k, 0]); B.append(p[k, 1]); C.append(p[k, 2])
    A, B, C = map(np.concatenate, (A, B, C)); n = 0; far = 0.
    if not len(A):
        return
    P = np.concatenate([m['P'] for m in skin]); N = np.concatenate([m['N'] for m in skin]); used = np.concatenate([np.isin(np.arange(len(m['P'])), m['T']) for m in skin]); at = np.nonzero(used & (P[:, 1] > low))[0]
    _, first, iv = np.unique(np.round(P[at], 5), axis=0, return_index=True, return_inverse=True); iv = iv.ravel(); D = np.zeros((len(first), 3)); np.add.at(D, iv, N[at]); D /= np.linalg.norm(D, axis=1, keepdims=True) + 1e-12; X = P[at][first]; mv = np.zeros(len(first))
    e1, e2 = B - A, C - A; mid = (A + B + C) / 3; r = np.sqrt(((np.stack([A, B, C]) - mid) ** 2).sum(2)).max(0) + .006
    for i, (x, d) in enumerate(zip(X, D)):
        k = np.nonzero(((mid - x) ** 2).sum(1) < r * r)[0]
        if not len(k):
            continue
        h = np.cross(d, e2[k]); det = (e1[k] * h).sum(1); ok = np.abs(det) > 1e-12; k, h, det = k[ok], h[ok], det[ok]; s = x - A[k]; u = (s * h).sum(1) / det; q = np.cross(s, e1[k]); v = (q @ d) / det; t = (e2[k] * q).sum(1) / det
        t = t[(u > -.02) & (v > -.02) & (u + v < 1.02) & (t > -most) & (t < gap)]   # (how far out the cloth is there: below 0 the skin is over it)
        if len(t):
            mv[i] = min(gap - t.max(), most + gap)
    P[at] -= D[iv] * mv[iv][:, None]; o = 0
    for m in skin:
        m['P'] = P[o:o + len(m['P'])].copy(); o += len(m['P'])
    print('skin put under the cloth: %d points, up to %.1f mm' % ((mv > 0).sum(), 1e3 * mv.max(initial=0)))


def hems(suit, far=.0026, low=1.0, high=1.44):
    """two pieces that end side by side in two edges a hair apart (the bodice under the cups of a bunny suit, 1.8 mm) let a line of skin show
    between them: the inner edge is brought out to the outer one, and both have the same joints"""
    S = np.concatenate([m['S0'] if len(m['S0']) == len(m['P']) else m['P'] for m in suit]); P = np.concatenate([m['P'] for m in suit]); W = np.concatenate([m['WT'] for m in suit]); o = 0; T = []
    for m in suit:
        T.append(np.asarray(m['T']).reshape(-1, 3) + o); o += len(m['P'])
    T = np.concatenate(T); _, iv = np.unique(np.round(P, 5), axis=0, return_inverse=True); iv = iv.ravel(); q = iv[T]
    c = Counter(tuple(sorted(e)) for f in q for e in ((f[0], f[1]), (f[1], f[2]), (f[2], f[0])) if e[0] != e[1]); E = np.array([e for e, k in c.items() if k == 1], int).reshape(-1, 2)
    if not len(E):
        return 0
    X = np.zeros((iv.max() + 1, 3)); X[iv] = P; J = np.zeros((len(X), W.shape[1])); J[iv] = W; r = np.unique(E); r = r[(X[r, 1] > low) & (X[r, 1] < high)]; lab = np.arange(len(X))
    while True:   # pieces by the edges they end in
        l = lab.copy(); np.minimum.at(l, E[:, 0], lab[E[:, 1]]); np.minimum.at(l, E[:, 1], lab[E[:, 0]]); l = l[l]
        if (l == lab).all():
            break
        lab = l
    if len(r) < 2:
        return 0
    d = np.linalg.norm(X[r][:, None] - X[r][None], axis=2); d[lab[r][:, None] == lab[r][None]] = 9; k = d.argmin(1); m_ = d[np.arange(len(r)), k]; pair = {}
    for a in np.nonzero(m_ < far)[0]:
        if k[k[a]] == a:
            pair.setdefault(tuple(sorted((lab[r[a]], lab[r[k[a]]]))), set()).add(tuple(sorted((r[a], r[k[a]]))))
    n = 0
    for run in pair.values():
        if len(run) < 4:
            continue
        for a, b in run:
            if np.hypot(*X[a][[0, 2]]) < np.hypot(*X[b][[0, 2]]):
                a, b = b, a
            X[b] = X[a]; J[a] = J[b] = (J[a] + J[b]) / 2; n += 1
    if not n:
        return 0
    ch = np.zeros(len(X), bool); ch[[v for run in pair.values() if len(run) >= 4 for e in run for v in e]] = True; o = 0
    for m in suit:
        v = iv[o:o + len(m['P'])]; s = ch[v]; m['P'] = m['P'].copy(); m['WT'] = m['WT'].copy(); m['P'][s] = X[v[s]]; m['WT'][s] = J[v[s]]; o += len(v)
    print('edges side by side sewn together: %d places' % n)
    return n


def straight(suit):
    """last: the strings between the cups back on their line (the steps that press cloth to the skin have pulled at them)"""
    for m in suit:
        for v, p in m.get('straight', []):
            if len(m['P']) > v.max():
                m['P'] = m['P'].copy(); m['P'][v] = p


def strip(suit, far=.005, low=.95, high=1.46):
    """last: where two edges of cloth face each other with a hair of skin between them, a strip of the one's cloth across it"""
    S = [m for m in suit if len(m['T'])]; P = np.concatenate([m['P'] for m in S]); at = np.cumsum([0] + [len(m['P']) for m in S]); T = np.concatenate([np.asarray(m['T']).reshape(-1, 3) + o for m, o in zip(S, at)])
    _, first, iv = np.unique(np.round(P, 5), axis=0, return_index=True, return_inverse=True); iv = iv.ravel(); q = iv[T]; X = P[first]; e3 = np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]); k3 = np.sort(iv[e3], 1); k3 = k3[:, 0] * len(X) + k3[:, 1]
    third = np.concatenate([T[:, 2], T[:, 0], T[:, 1]]); _, f, c = np.unique(k3, return_index=True, return_counts=True); f = f[c == 1]; f = f[iv[e3[f, 0]] != iv[e3[f, 1]]]; E = e3[f]; Q = iv[E]; H = X[iv[third[f]]]
    if not len(E):
        return 0
    import xstrings as xs
    lab = xs.components(len(X), np.concatenate([q[:, :2], q[:, 1:]])); size = np.bincount(lab[np.unique(q)], minlength=len(X)); k = (X[Q][:, :, 1].min(1) > low) & (X[Q][:, :, 1].max(1) < high) & (size[lab[Q[:, 0]]] >= 40); v_ = X[Q[:, 1]] - X[Q[:, 0]]; k &= np.abs(v_[:, 1]) < .75 * np.linalg.norm(v_, axis=1)   # (a seam round her: never two strands side by side)
    hang = np.zeros(len(P), bool)
    for m, o in zip(S, at):
        for x in m.get('strands', []):
            hang[np.asarray(x[1]) + o] = True
        if len(m.get('cord', [])):
            hang[np.asarray(m['cord'], int) + o] = True
    k &= ~hang[E].any(1); E, Q, H = E[k], Q[k], H[k]
    if len(E) < 8:
        return 0
    A, B = X[Q[:, 0]], X[Q[:, 1]]; D = B - A; L = (D * D).sum(1); L = np.maximum(L, 1e-12); own = lab[Q[:, 0]]
    In = H - A; In -= ((In * D).sum(1) / L)[:, None] * D; In /= np.maximum(np.linalg.norm(In, axis=1, keepdims=True), 1e-9)   # (into its own cloth)
    def across(p, i):   # the nearest point on an edge that faces this one: its two corners and how far along
        t = np.clip(((p - A) * D).sum(1) / L, 0, 1); d = np.linalg.norm(A + t[:, None] * D - p, axis=1); d[(In @ In[i] > -.3) | (Q == Q[i, 0]).any(1) | (Q == Q[i, 1]).any(1)] = 9; j = d.argmin(); return d[j], j, t[j]
    use = []
    for i in range(len(E)):
        a, b = across(A[i], i), across(B[i], i)
        if a[0] < far and b[0] < far and max(a[0], b[0]) > 2e-4 and abs(D[i] @ D[a[1]]) > .7 * np.sqrt(L[i] * L[a[1]]):
            use.append((i, a, b))
    pairs = Counter(tuple(sorted((own[i], own[a[1]]))) for i, a, b in use); use = [u for u in use if pairs[tuple(sorted((own[u[0]], own[u[1][1]])))] >= 8]
    if not use:
        return 0
    WT = np.concatenate([m['WT'] for m in S]); n = 0
    for h, m in enumerate(S):
        of = [u for u in use if at[h] <= E[u[0]][0] < at[h + 1]]
        if not of:
            continue
        o = len(m['P']); src = np.array([E[i] - at[h] for i, _, _ in of]).ravel(); pos = []; wts = []
        for i, a, b in of:
            for d, j, t in (a, b):   # (a point of the other edge itself: it goes where that goes)
                w = E[j][int(t > .5)]; pos.append(P[w]); wts.append(WT[w])
        k = len(of); e_ = src.reshape(-1, 2); pos = np.array(pos).reshape(-1, 2, 3); wts = np.array(wts).reshape(k, 2, -1); f0 = m['P'][e_]
        face = np.cross(f0[:, 0] - f0[:, 1], pos[:, 0] - f0[:, 1]); face /= np.maximum(np.linalg.norm(face, axis=1, keepdims=True), 1e-12)
        # (the writer turns each triangle the way its normals point: each side of the strip has points of its own, with normals to that side)
        who = np.concatenate([e_, e_], 1).ravel(); who = np.concatenate([who, who]); put = np.concatenate([f0, pos], 1).reshape(-1, 3); w4 = np.concatenate([m['WT'][e_], wts], 1).reshape(4 * k, -1); up = []
        for side in (1, -1):
            sd = np.repeat(face * side, 4, 0); nn = m['N'][who[:4 * k]] * [1, 0, 1]; nn = nn / np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-9); nn = nn + np.clip(.12 - (nn * sd).sum(1, keepdims=True), 0, None) * sd   # (lit as the cloth beside it, not as a ledge)
            up.append(nn / np.linalg.norm(nn, axis=1, keepdims=True))
        for f_, v in list(m.items()):
            if isinstance(v, np.ndarray) and len(v) == o and f_ not in ('T', 'tex', 'mat', 'cord'):
                m[f_] = np.concatenate([v, v[who]])
        m['P'][o:] = np.concatenate([put, put]); m['WT'][o:] = np.concatenate([w4, w4]); m['N'][o:] = np.concatenate(up); g = o + 4 * np.arange(k)
        if len(m.get('SN', [])) == len(m['P']):
            m['SN'][o:] = m['N'][o:]
        t2 = np.concatenate([np.c_[g + 1, g, g + 2], np.c_[g + 1, g + 2, g + 3]]); m['T'] = np.concatenate([np.asarray(m['T']), t2, (t2 + 4 * k)[:, ::-1]]); n += k
    print('cracks between two pieces closed: %d edges' % n)
    return n


def spine(suit, skin, off=.7):
    """a strap down the small of the back was carried by the chest alone and stood off her when she bent (Penguin, Ratri): cloth there whose
    joints are far from those of the skin under it takes the skin's"""
    P = np.concatenate([y['P'][np.unique(y['T'])] for y in skin if len(y['T'])]); W = np.concatenate([y['WT'][np.unique(y['T'])] for y in skin if len(y['T'])]); k = (P[:, 1] > .98) & (P[:, 1] < 1.36) & (P[:, 2] < 0) & (np.abs(P[:, 0]) < .16); P, W = P[k], W[k]; n = 0
    if len(P) < 20:
        return 0
    for m in suit:
        if not len(m['T']):
            continue
        q = m['P']; k = (q[:, 1] > 1.0) & (q[:, 1] < 1.33) & (q[:, 2] < -.03) & (np.abs(q[:, 0]) < .12)
        for _, v in m.get('strands', []):
            k[v] = False
        if 'stiff' in m:
            k[m['stiff']] = False
        i = np.nonzero(k)[0]
        if not len(i):
            continue
        d = np.linalg.norm(q[i][:, None] - P[None], axis=2); j = np.argsort(d, 1)[:, :4]; e = np.take_along_axis(d, j, 1); w = 1 / (e + 1e-3) ** 2; w /= w.sum(1, keepdims=True); S = (W[j] * w[:, :, None]).sum(1)
        far = np.abs(S - m['WT'][i]).sum(1); bad = far > off
        if bad.any():
            m['WT'] = m['WT'].copy(); m['WT'][i[bad]] = S[bad]; n += int(bad.sum())
    if n:
        print('straps at the small of the back carried by the skin there: %d points' % n)
    return n
