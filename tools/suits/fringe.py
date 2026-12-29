# SPDX-License-Identifier: GPL-3.0-or-later
"""a fringe is drawn sticking straight out (the volleyball game swings it): it is hung down from the edge it is sewn to"""
import numpy as np
import xstrings as xs


def hanging(suit, scale=1.12):
    """a fringe that is drawn hanging already (Arcturus): it was laid on her like cloth, stuck to her ribs. Each strand gets its own shape
    back, hung from where its top is on her, and goes with the cloth up there"""
    S = []
    for m in suit:
        T = np.asarray(m['T'])
        if not len(T) or len(m['S0']) != len(m['P']):
            continue
        lab = xs.components(len(m['P']), np.concatenate([T[:, :2], T[:, 1:]]))
        for l in np.unique(lab[T[:, 0]]):
            v = np.unique(T[lab[T[:, 0]] == l]); s = m['S0'][v]; e = np.ptp(s, axis=0)
            if len(v) < 90 and max(e[0], e[2]) < .015 and .08 < e[1] < .20 and m['P'][v, 1].max() > 1.2 and m['P'][v, 2].min() > .05:
                S.append((m, v))
    if len(S) < 4:
        return 0
    S.sort(key=lambda b: b[0]['P'][b[1], 0].mean()); own = {}
    for m, v in S:
        own.setdefault(id(m), []).append(v)
    CP = []; CW = []
    for m in suit:
        v = np.setdiff1d(np.unique(m['T']), np.concatenate(own.get(id(m), [np.zeros(0, int)]))).astype(int); CP.append(m['P'][v]); CW.append(m['WT'][v])
    CP = np.concatenate(CP); CW = np.concatenate(CW); new = []
    for i, (m, v) in enumerate(S):
        s = m['S0'][v]; up = s[:, 1] > s[:, 1].max() - .006; r = m['P'][v][up].mean(0); k = np.linalg.norm(CP - r, axis=1).argsort()[:4]
        new.append((m, v, r + (s - s[up].mean(0)) * scale + [0, 0, .002], CW[k].mean(0), i))
    for m in {id(m): m for m, _ in S}.values():
        m['P'] = m['P'].copy(); m['WT'] = m['WT'].copy(); m['N'] = m['N'].copy()
    for m in suit:
        m['strands'] = [(i, v) for x, v, _, _, i in new if x is m]
    for m, v, p, w, _ in new:
        m['P'][v] = p; m['WT'][v] = w
        if 'SN' in m and len(m['SN']) == len(m['P']):
            m['N'][v] = m['SN'][v]
    print('fringe that hangs already: %d strands, %.0f mm' % (len(S), 1e3 * np.ptp(new[0][2][:, 1])))
    return len(S)


def hang(suit):
    if hanging(suit):
        return 1
    bits = []
    for m in suit:
        T, P = np.asarray(m['T']), m['P']
        if not len(T):
            continue
        lab = xs.components(len(P), np.concatenate([T[:, :2], T[:, 1:]]))   # (by the points they share, not by place: the strands touch the edging)
        for l in np.unique(lab[T[:, 0]]):
            v = np.unique(T[lab[T[:, 0]] == l]); e = np.ptp(P[v], axis=0)
            if len(v) < 90 and e[0] < .015 and e[1] < .015 and e[2] < .16 and P[v, 1].min() > 1.2 and P[v, 2].min() > .05:
                bits.append((m, v, P[v].mean(0)[0]))
    bits.sort(key=lambda b: b[2]); strands = []
    for b in bits:   # a strand's pieces lie one behind the other
        if strands and b[2] - strands[-1][-1][2] < .004:
            strands[-1].append(b)
        else:
            strands.append([b])
    strands = [s for s in strands if max(m['P'][v, 2].max() for m, v, _ in s) - min(m['P'][v, 2].min() for m, v, _ in s) > .10]   # (a real one is 170 mm; loose stones on a cup are not one)
    if len(strands) < 4:
        return 0
    own = {id(m): np.concatenate([v for s in strands for k, v, _ in s if k is m] or [np.zeros(0, int)]) for m in suit}
    CP = []; CW = []
    for m in suit:
        v = np.setdiff1d(np.unique(m['T']), own[id(m)]).astype(int); CP.append(m['P'][v]); CW.append(m['WT'][v])
    CP = np.concatenate(CP); CW = np.concatenate(CW); done = set()
    for s in strands:
        p = np.concatenate([m['P'][v] for m, v, _ in s]); r = p[p[:, 2].argmin()].copy(); z0 = p[:, 2].min(); y0 = p[p[:, 2] < z0 + .004][:, 1].mean()
        k = np.linalg.norm(CP - r, axis=1).argsort()[:4]; w = CW[k].mean(0)
        for m, v, _ in s:
            if id(m) not in done:
                m['P'] = m['P'].copy(); m['WT'] = m['WT'].copy(); m['N'] = m['N'].copy(); done.add(id(m))
            x, y, z = m['P'][v].T; m['P'][v] = np.c_[x, y0 - (z - z0), z0 + (y - y0) + .002]
            a, b, c = m['N'][v].T; m['N'][v] = np.c_[a, -c, b]; m['WT'][v] = w
    for m in suit:   # which strand each point is of, for the game to swing (swing, below)
        m['strands'] = [(i, np.concatenate([v for k, v, _ in s if k is m])) for i, s in enumerate(strands) if any(k is m for k, _, _ in s)]
    print('fringe hung: %d strands, %.0f mm' % (len(strands), 1e3 * np.ptp(p[:, 2])))
    return len(strands)


NODES, LIFT = 7, .003


def swing(suit):
    """each strand of a fringe as a little chain the game swings (runtime/sc2_straps.c, "XSTASL01"): a line of points down it, in
    no triangle, and how far down it every one of its own points is"""
    names = sorted({i for m in suit for i, _ in m.get('strands', [])})
    if not names:
        return 0
    lines, bound = [], []
    for n, i in enumerate(names):
        of = [(m, v) for m in suit for k, v in m.get('strands', []) if k == i]; p = np.concatenate([m['P'][v] for m, v in of]); w = np.concatenate([m['WT'][v] for m, v in of]).mean(0)
        top, low = p[:, 1].max(), p[:, 1].min(); c = p[p[:, 1] > top - .006].mean(0); e = p[p[:, 1] < low + .01].mean(0); c[1], e[1] = top, low
        lines.append((c + (e - c) * np.linspace(0, 1, NODES)[:, None], w))
        for m, v in of:
            bound.append((m, v, n, np.clip((top - m['P'][v][:, 1]) / (top - low), 0, 1) * (NODES - 1))); m['cord'] = np.union1d(m.get('cord', np.zeros(0, int)), v).astype(int)
    m = bound[0][0]; o = len(m['P']); n = len(lines) * NODES; R = (o + np.arange(n)).reshape(-1, NODES)
    for f, v in list(m.items()):
        if isinstance(v, np.ndarray) and len(v) == o and f not in ('T', 'tex', 'mat', 'cord'):
            q = np.concatenate([l for l, _ in lines]); add = dict(P=q, S0=q + [9, 9, 9], N=q * 0 + [0, 0, 1.], SN=q * 0 + [0, 0, 1.], WT=np.repeat([w for _, w in lines], NODES, 0), UV=np.c_[np.arange(n) * 1e-4, np.full(n, .777)]).get(f)
            m[f] = np.concatenate([v, add if add is not None else np.repeat(v[:1], n, 0)])
    m['tassels'] = dict(R=R, bound=bound); print('fringe swings: %d strands of %d points, %d vertices' % (len(lines), NODES, sum(len(b[1]) for b in bound)))
    return len(lines)


def pack(m, c, number, tris):
    import struct
    b = []
    for x, v, n, t in c['bound']:
        for a, q in zip(v, t):
            k = number(x, a)
            if k is not None:
                b.append(struct.pack('<2Hf', k, n, q))
    R = [number(m, a, True) for a in c['R'].ravel()]; out = b'XSTASL01' + struct.pack('<4HIf8x', len(c['R']), NODES, len(tris), 0, len(b), LIFT) + np.asarray(R, '<u2').tobytes() + np.asarray(tris, '<u2').tobytes()
    return out + bytes(-len(out) % 4) + b''.join(b)
