# SPDX-License-Identifier: GPL-3.0-or-later
"""A halter strap as one fine cord, from the tie between the cups round the neck and back, for the game to pull tight
every frame (runtime/sc2_straps.c; the same code runs here as strap.dylib to lay it at rest)."""
import ctypes
import os
import struct
import numpy as np, xstrings as xs, snug
from pose import ix, posed
from tight import skin_at

HALF, SIDES = 48, 5
RADIUS, LIFT = float(os.environ.get('CORD', '.0017')), float(os.environ.get('CLIFT', '.0009'))
LIB = os.environ.get('STRAPLIB', os.path.join(os.path.dirname(os.path.abspath(__file__)),'strap.dylib'))


# shoulder straps whose held ring the bones carry aside: the game lets it slide at the end of the pull
LOOSE = 1 if os.environ.get('SUIT', '').endswith(('leifang_145', 'leifang_170', 'leifang_284')) or (os.environ.get('CH') == '8' and os.environ.get('SUIT', '').endswith(('_89', '_90', '_91'))) else 0


def block(rings, held, tris, radius=None, wide=0.):
    radius = radius or RADIUS
    return b'XSTRPL01' + struct.pack('<4H3fI', len(rings), rings.shape[1], held, len(tris), radius, LIFT * radius / RADIUS, wide, LOOSE) + \
        np.asarray(rings, '<u2').tobytes() + np.asarray(tris, '<u2').tobytes()


def pull(blk, P, N):
    """the game's own routine on these points"""
    lib = ctypes.CDLL(LIB)
    a = np.ones((len(P), 8), '<f4'); a[:, :3] = P; a[:, 4:7] = N
    lib.sc2_strap_pull(blk, a.ctypes.data_as(ctypes.c_void_p), ctypes.c_uint32(len(P)))
    return a[:, :3].astype(float), a[:, 4:7].astype(float)


def resample(q, w, n):
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]; t = np.linspace(0, s[-1], n)
    return np.stack([np.interp(t, s, q[:, k]) for k in range(q.shape[1])], 1)


def near_tris(V, F, path, reach=.06):
    c = V[F].mean(1)
    return F[(((c[:, None] - path[None, ::3]) ** 2).sum(2).min(1) < reach ** 2) & (c[:, 1] > 1.30)]


def opened(p, chain):
    """a loop round the neck that comes to a point on the front of the top: it starts and ends there (a choker lies level)"""
    c = np.array([p[q].mean(0) for q in chain[0]]); k = int(c[:, 1].argmin())
    if np.linalg.norm(c[0] - c[-1]) > .05 or abs(c[k, 0]) > .02 or c[k, 2] < .03 or np.ptp(c[:, 1]) < .05:
        return chain
    r = list(chain[0]); return (r[k + 1:] + r[:k], r[k], r[k], chain[3])


def make(suit, src, skin):
    """replaces the strings of a halter by the cord; returns [(mesh, rings, held)]"""
    files = original(os.environ.get('SUITFILE') or os.environ['SUIT'] + '.dxc')
    if os.environ['SUIT'].endswith('leifang_110'):   # its strap is cut in two pieces of the same cloth: made one
        a, b = suit[6], suit[3]; n = len(a['P']); a['T'] = np.concatenate([a['T'], np.asarray(b['T']) + n])
        a['w'] = np.pad(a['w'], ((0, len(b['P'])), (0, 0)))   # (the bones are in WT by now)
        for k in ('P', 'N', 'UV', 'WT', 'S0', 'SN'):
            a[k] = np.concatenate([a[k], b[k]])
        b['T'] = b['T'][:0]; src[6] = a['S0']
        files = original(os.path.join(os.path.dirname(os.environ['SUIT']),'leifang_255.dxc'))   # the very same strap, whole in this one
    whole = [(p, c) for p, t in files if len(t) and p[:, 1].max() > HIGH for c in chains(p, t)]
    whole = [(p, opened(p, c)) for p, c in whole]
    # one string that starts and ends at a tie between the cups; everything else goes strap by strap
    if not (len(whole) == 1 and all(abs(whole[0][0][whole[0][1][0][k]][:, 0].mean()) < .02 for k in (0, -1))):
        return ride(suit, src, skin, whole)
    V, N, F = snug.join(skin, 'P', 'N'); SW = np.concatenate([m['WT'] for m in skin]); done = []
    for m, s0 in zip(suit, src):
        xs.RING, xs.RING_SIZE = .007, .011
        runs = [r for r in xs.string_runs(s0, m['T']) if len(r[0]) >= 8 and m['P'][np.concatenate(r[0]), 1].min() > 1.2]
        back = [r for r in runs if np.mean([m['P'][q, 2].mean() for q in r[0]]) < .01]
        front = [r for r in runs if not any(r is b for b in back)]
        if len(front) != 2 or len(back) != 1:
            continue
        mid = lambda q: m['P'][q].mean(0)
        def line(r):
            l = [r[1]] + list(r[0]) + [r[2]]
            return l
        up = []
        for r in front:
            l = line(r); up.append(l if mid(l[0])[1] < mid(l[-1])[1] else l[::-1])   # from the tie up
        up.sort(key=lambda l: mid(l[-1])[0])                                          # her right side first
        b = line(back[0]); b = b if mid(b[0])[0] < mid(b[-1])[0] else b[::-1]
        c = np.array([mid(q) for q in up[0] + b + up[1][::-1]])
        nape = len(up[0]) + int(np.argmin([mid(q)[2] for q in b]))
        c = np.r_[resample(c[:nape + 1], None, HALF + 1), resample(c[nape:], None, HALF + 1)[1:]]
        # its own points ride on the skin beside them: where the pull starts from each frame
        near = near_tris(V, F, c)
        _, _, tt, bb, _ = skin_at(c, V, N, near); W = (bb[..., None] * SW[near[tt]]).sum(1)
        ends = np.array([m['WT'][up[0][0]].mean(0), m['WT'][up[1][0]].mean(0)])
        for e, k in ((0, 0), (1, len(c) - 1)):
            f = np.clip(1 - np.linalg.norm(c - c[k], axis=1) / .04, 0, 1)[:, None]; W = W * (1 - f) + ends[e] * f
        for _ in range(30):
            W[1:-1] = (W[:-2] + 2 * W[1:-1] + W[2:]) / 4
        # the nape goes half way round with the neck, as a strap does that the neck turns under
        half = .5 * np.exp(-((np.arange(len(c)) - HALF) / 14.) ** 2)[:, None]; k = [ix['KUBI'], ix['ATAMA']]
        W[:, ix['MUNE2']] += (W[:, k] * half).sum(1); W[:, k] *= 1 - half
        W = np.where(W >= np.sort(W, 1)[:, [-3]], W, 0); W /= W.sum(1, keepdims=True)
        # out of the mesh with the old strings, and any corner only they used
        old = np.unique(np.concatenate([np.concatenate([a] + list(r) + [e]) for r, a, e in runs])); T = np.asarray(m['T'])
        ties = np.unique(np.r_[up[0][0], up[1][0]]); inold = np.isin(T, old)
        gone = inold.sum(1) >= 2
        gone &= ~np.isin(T, ties).all(1) & (m['P'][T].mean(1)[:, 1] > m['P'][ties, 1].min() - .002)
        uv = m['UV'][np.concatenate(front[0][0])].mean(0)
        o = len(m['P']); n = len(c); R = o + np.arange(n * SIDES).reshape(n, SIDES)
        a = 2 * np.pi * np.arange(SIDES) / SIDES; ring = np.repeat(c, SIDES, 0) + RADIUS * np.tile(np.c_[np.cos(a), np.sin(a), 0 * a], (n, 1))
        t = []
        for i in range(n - 1):
            for k_ in range(SIDES):
                q = (k_ + 1) % SIDES; t += [(R[i, k_], R[i, q], R[i + 1, k_]), (R[i, q], R[i + 1, q], R[i + 1, k_])]
        for f, v in list(m.items()):
            if isinstance(v, np.ndarray) and len(v) == o and f not in ('T', 'tex', 'mat'):
                add = dict(P=ring, S0=ring, N=ring * 0 + [0, 0, 1.], SN=ring * 0 + [0, 0, 1.], WT=np.repeat(W, SIDES, 0), UV=np.repeat(uv[None], n * SIDES, 0)).get(f)
                m[f] = np.concatenate([v, add if add is not None else np.repeat(v[ties[:1]], n * SIDES, 0)])
        m['T'] = np.concatenate([T[~gone], np.array(t)])
        P = np.r_[m['P'], V]; Nn = np.r_[m['N'], N]; b_ = block(R, HALF, near_tris(V, F, c) + len(m['P']))
        P, Nn = pull(b_, P, Nn); m['P'] = P[:len(m['P'])]; m['N'] = Nn[:len(m['P'])]
        m.setdefault('cords', []).append(dict(R=R, held=HALF, radius=None, wide=0.)); m['cord'] = R; done.append((m, R, HALF)); print('cord: %d rings for %d + %d + %d; old triangles gone %d, length %.0f mm' % (n, len(up[0]), len(b), len(up[1]), gone.sum(), 1e3 * np.linalg.norm(np.diff(c, axis=0), axis=1).sum()))
    return done or ride(suit, src, skin, whole)


def section(q, along):
    """half thickness and half width of a ring of points across the way it runs"""
    d = q - q.mean(0); d = d - np.outer(d @ along, along)
    e = np.linalg.svd(d, full_matrices=False)[2][:2]
    x = np.sort(np.ptp(d @ e.T, axis=0)) / 2
    return x[0], x[1]


def original(path):
    """the suit's cloth as DOAXBV has it: whole strings, before any step here split or moved them"""
    import bend
    out = []
    for m in bend.doax2(path)[2]:
        if m['flags'] & 16 and len(m['T']) >= 12:
            u, T = np.unique(m['T'], return_inverse=True); out.append((m['P'][u], T.reshape(-1, 3)))
    return out


HIGH, LOW = .425, .12   # in DOAXBV's own heights: over this a strap goes over the shoulder; under this is no part of a top


def chains(P, T):
    """the strings of a piece that go over a shoulder or round the neck, whole: runs of rings joined through their knots"""
    best = []
    for ring, size in ((.007, .011), (.009, .014), (.012, .022)):
        xs.RING, xs.RING_SIZE = ring, size
        mid = lambda q: P[q].mean(0)
        L = [[list(r[0]), r[1], r[2]] for r in xs.string_runs(P, T) if P[np.concatenate(r[0]), 1].min() > LOW]
        joined = True
        while joined:   # end to end through a knot
            joined = False
            for i in range(len(L)):
                for j in range(len(L)):
                    for a in (0, 1):
                        for b in (0, 1):
                            if i == j or L[i] is None or L[j] is None:
                                continue
                            A = L[i] if a else [L[i][0][::-1], L[i][2], L[i][1]]
                            B = L[j] if b else [L[j][0][::-1], L[j][2], L[j][1]]
                            gap = mid(B[0][0]) - mid(A[0][-1])
                            u = mid(A[0][-1]) - mid(A[0][-min(3, len(A[0]))]) if len(A[0]) > 1 else gap
                            v = mid(B[0][min(2, len(B[0]) - 1)]) - mid(B[0][0]) if len(B[0]) > 1 else gap
                            cos = lambda x, y: x @ y / (np.linalg.norm(x) * np.linalg.norm(y) + 1e-9)
                            if np.linalg.norm(gap) < .04 and cos(u, gap) > .6 and cos(v, gap) > .6 and np.intersect1d(A[2], B[1]).size:
                                L[i] = [A[0] + B[0], A[1], B[2]]; L[j] = None; joined = True
        good = []
        for l in L:
            if l is None or len(l[0]) < 5:
                continue
            c = np.array([mid(q) for q in l[0]]); long = np.linalg.norm(np.diff(c, axis=0), axis=1).sum()
            if long > .11 and c[:, 1].max() > HIGH and np.ptp(c[:, 2]) > .035 and c[:, 2].min() < -.005:
                good.append((l[0], l[1], l[2], long))
        if sum(g[3] for g in good) > 1.1 * sum(g[3] for g in best):
            best = good
    return best


NECKSIDE, INWARD = .058, float(os.environ.get('INWARD', '.25'))


def inward(q, V, N, F, name=''):
    """a shoulder strap crosses the shoulder nearer the neck than its ends are apart: the wider it was sewn on, the further out it
    lay on a narrower fighter, and from there her arm carried it off the shoulder. Its line moves in, most at the top, on the skin"""
    top = int(q[:, 1].argmax()); x = q[top, 0]
    if not 3 < top < len(q) - 4 or abs(x) <= NECKSIDE + .012 or (q[0] if q[0, 2] > q[-1, 2] else q[-1])[0] * np.sign(x) < .02:   # (a neck loop, or one that crosses in front)
        return q
    d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]; t = np.where(d < d[top], d / d[top], (d[-1] - d) / (d[-1] - d[top] + 1e-9)); w = np.sin(.5 * np.pi * np.clip(t * 1.15, 0, 1))
    to = NECKSIDE + INWARD * (abs(x) - NECKSIDE); r = q.copy(); r[:, 0] -= np.sign(x) * (abs(x) - to) * w; near = near_tris(V, F, r, .08)
    for _ in range(2):   # (put back on the skin where the shoulder rises towards the neck)
        h, n = skin_at(r, V, N, near)[:2]; h0 = skin_at(q, V, N, near_tris(V, F, q, .08))[0]; r = r + (w * (h0 - h))[:, None] * n
    print('strap over the shoulder moved in: %.0f to %.0f mm from the middle' % (1e3 * abs(x), 1e3 * abs(r[top, 0]))); return r


def along(X, c):
    """each point's distance from the line c, and how far along it that is (in rings)"""
    a, b = c[:-1], c[1:]; d = b - a; f = np.clip(((X[:, None] - a) * d).sum(2) / ((d * d).sum(1) + 1e-12), 0, 1)
    g = np.linalg.norm(X[:, None] - a - f[..., None] * d, axis=2); k = g.argmin(1); r = np.arange(len(X))
    return g[r, k], k + f[r, k]


def carried(m, s0, p, rings, ea, eb):
    """the string of the original file in this piece: its rings' middles now, its corners, where its ends are tied"""
    c = np.array([p[q].mean(0) for q in rings]); reach = max(np.linalg.norm(p[q] - p[q].mean(0), axis=1).max() for q in rings) + 5e-4
    used = np.unique(m['T']); g, at = along(s0[used], c); inside = (g < reach) & ~((at <= 0) & (np.linalg.norm(s0[used] - c[0], axis=1) > reach)) & ~((at >= len(c) - 1) & (np.linalg.norm(s0[used] - c[-1], axis=1) > reach))
    v, at = used[inside], at[inside]
    if len(v) < 3 * len(c) * .6:
        return None
    mids, sets = [], []
    for k in range(len(c)):
        q = v[np.abs(at - k) < .35]
        if len(q) >= 2:
            mids.append(m['P'][q].mean(0) - 0); sets.append(q)
    if len(sets) < 5:
        return None
    def tie(e, k):   # where it is sewn on: the corners of the next piece nearest its last ring
        e = np.setdiff1d(e, np.concatenate(rings)); end = sets[k]
        here = (m['P'][end].mean(0), m['WT'][end].mean(0))
        if not len(e):
            return here + (c[k],)
        d = np.linalg.norm(p[e] - p[rings[k]].mean(0), axis=1); o = p[e[np.argsort(d)[:4]]]
        if d.min() > .05:
            return here + (c[k],)
        q = used[np.linalg.norm(s0[used][:, None] - o, axis=2).min(1) < 4e-4]
        return (m['P'][q].mean(0), m['WT'][q].mean(0), o.mean(0)) if len(q) else here + (c[k],)
    a, b = tie(ea, 0), tie(eb, -1); far, _ = along(s0, np.r_[a[2][None], c, b[2][None]]); T = np.asarray(m['T']); old = np.isin(T, v)
    # the old strap: whatever has two corners on it, and the slivers between its last rings and where it is sewn on
    return np.array(mids), sets, v, a[:2], b[:2], (old.sum(1) >= 2) | (old.any(1) & (far[T] < reach * 1.15).all(1))


def parts(p, chain):
    """a string that comes back to where it began (a choker, a loop round the shoulder) is left as it is"""
    c = np.array([p[q].mean(0) for q in chain[0]])
    return [chain] if np.linalg.norm(c[0] - c[-1]) > .09 or abs(c[0, 0]) < .02 else []


def ride(suit, src, skin, whole):
    import ride as r
    return r.straps(suit, src, skin, whole)


def straps(suit, src, skin, whole):
    """every strap over a shoulder or round the neck becomes a cord of its own width for the game to pull tight"""
    V, N, F = snug.join(skin, 'P', 'N'); SW = np.concatenate([m['WT'] for m in skin]); done = []
    if os.environ.get('SUIT', '').endswith('helena_226'):   # a loose end of edging that stood up from the band at the back
        for m in suit:
            q = m['P'][m['T']]; k = (q[..., 1].min(1) > 1.346) & (q[..., 2].max(1) < -.02) & (np.abs(q[..., 0]).max(1) < .125) & (m['i'] == 2); m['T'] = np.asarray(m['T'])[~k]; k.any() and print('loose edging taken off', k.sum())
    todo = [(p, c) for p, w in whole for c in parts(p, w)]
    for p, (rings, ea, eb, _) in todo:
        for m, s0 in zip(suit, src):
            s0 = m['S0'] if 'S0' in m else s0; got = carried(m, s0, p, rings, ea, eb) if len(m['T']) else None
            if got is None:
                continue
            P = m['P']; T = np.asarray(m['T']); c, sets, old, (p0, w0), (p1, w1), gone = got
            cloth = [(x, np.setdiff1d(np.unique(x['T']), np.r_[x['cord'].ravel() if 'cord' in x else [], old if x is m else []].astype(int))) for x in suit if len(x['T']) > 60]
            def on(p, w, k):
                way = p - c[k]; way = c[k] - c[2 if k == 0 else -3] if np.linalg.norm(way) < .002 else way; way = way / (np.linalg.norm(way) + 1e-9); best = None
                for x, v in cloth:
                    if x is m or not len(v):
                        continue
                    d = x['P'][v] - p; f = np.linalg.norm(d, axis=1); ok = (f < .06) & (d @ way > .75 * f)
                    if ok.any():
                        q = v[ok][f[ok].argsort()[:4]]; g = f[ok].min()
                        if best is None or g < best[0]:
                            best = (g, x['P'][q].mean(0), x['WT'][q].mean(0))
                return (best[1] + .004 * way, best[2]) if best else None
            # what is left at each end: a bit of the old strap (small and loose) gives way to the new one, which goes on to
            # the cup; a trim that runs on along the edge stays, and the strap is sewn to it
            T = np.asarray(m['T']); _, iv = np.unique(np.round(P, 5), axis=0, return_inverse=True); iv = iv.ravel()
            rest = iv[T[~gone]]; lab = xs.components(iv.max() + 1, np.concatenate([rest[:, :2], rest[:, 1:]])) if len(rest) else None
            ends = []
            for e_, w, k in ((p0, w0, 0), (p1, w1, -1)):
                way = e_ - c[k]; way = c[k] - c[2 if k == 0 else -3] if np.linalg.norm(way) < .002 else way
                loop = min(c[0, 2], c[-1, 2]) > 0 and c[0, 0] * c[-1, 0] < 0
                new = (e_ + (.016 if loop else .006) * way / (np.linalg.norm(way) + 1e-9), w)
                if gone.all():   # (nothing else in this piece: straight on to the cup)
                    new = on(e_, w, k) or new
                elif lab is not None:
                    v = np.unique(T[~gone]); d = np.linalg.norm(P[v] - e_, axis=1); near_ = np.unique(lab[iv[v[d < max(.010, d.min() + .003)]]])
                    piece = v[np.isin(lab[iv[v]], near_)]
                    if d.min() < .02 and np.linalg.norm(np.ptp(P[piece], axis=0)) < .065:
                        far = on(e_, w, k)
                        if far is not None:
                            gone = gone | np.isin(lab[iv[T]], near_).all(1); new = far
                    elif d.min() < .02 and loop:   # a loop round the neck, sewn to a trim that lies on the cup: the old strap's flared end, which lies on nothing, goes too
                        far = on(e_, w, k)
                        if far is not None:
                            u = way / (np.linalg.norm(way) + 1e-9); oth = np.concatenate([x['P'][q] for x, q in cloth if x is not m]); r = P[v] - e_; h = r @ u
                            side = np.linalg.norm(r - h[:, None] * u, axis=1); z = v[(h > -.02) & (h < np.linalg.norm(far[0] - e_)) & (side < .010)]
                            if len(z):
                                off = np.array([np.linalg.norm(oth - q, axis=1).min() for q in P[z]]); z = z[off > .006]
                            if len(z):
                                gone = gone | np.isin(T, z).any(1); new = far
                ends.append(new)
            if os.environ.get('SUIT', '').endswith('leifang_145'):   # the old strap's first row, left standing beside the new one
                for e_, k in ((p0, 0), (p1, -1)):
                    if e_[2] > 0:
                        u = c[k] - c[2 if k == 0 else -3]; d = P - e_; row = np.nonzero((d @ u / np.linalg.norm(u) < -.009) & (np.linalg.norm(d, axis=1) < .02))[0]
                        gone = gone | np.isin(T, row).any(1)
            (p0, w0), (p1, w1) = ends
            al = np.gradient(c, axis=0); al /= np.linalg.norm(al, axis=1, keepdims=True) + 1e-12
            sec = np.median([section(P[q], a) for q, a in zip(sets, al) if len(q) >= 3], axis=0)
            if sec[1] > .0069:   # not a strap but the cup's own cloth, running up to the neck: it keeps its shape
                print('left alone: %.1f mm wide' % (2e3 * sec[1])); continue
            thin, wide = float(np.clip(sec[0], .0009, .004)), float(np.clip(sec[1], .0012, .012))
            flat = wide > 1.5 * thin
            if not flat:
                thin = wide = float(np.clip((thin + wide) / 2, .0012, .004))
            c = np.r_[p0[None], c, p1[None]]; long = np.linalg.norm(np.diff(c, axis=0), axis=1).sum()
            n = int(np.clip(round(long / .007 / 4) * 4 + 1, 13, 97)); q = resample(c, None, n); top = q[:, 1].argmax(); top = top if 3 < top < n - 4 else n // 2; up = 4 * int(round(top / 4)); up = min(max(up, 4), n - 5)
            q = inward(q, V, N, F); near = near_tris(V, F, q); _, _, tt, bb, _ = skin_at(q, V, N, near); W = (bb[..., None] * SW[near[tt]]).sum(1)
            for e, k in ((w0, 0), (w1, n - 1)):
                f = np.clip(1 - np.linalg.norm(q - q[k], axis=1) / .04, 0, 1)[:, None]; W = W * (1 - f) + e * f
            for _ in range(12):
                W[1:-1] = (W[:-2] + 2 * W[1:-1] + W[2:]) / 4
            W = np.where(W >= np.sort(W, 1)[:, [-3]], W, 0); W /= W.sum(1, keepdims=True)
            sides = 6 if flat else SIDES; o = len(P); R = o + np.arange(n * sides).reshape(n, sides)
            # the picture on it: along the strap as before, across it the middle of the old one
            uv = np.repeat(np.median(m['UV'][old], axis=0)[None], n, 0)
            a = 2 * np.pi * np.arange(sides) / sides; ring = np.repeat(q, sides, 0) + thin * np.tile(np.c_[np.cos(a), np.sin(a), 0 * a], (n, 1)); t = []
            for i in range(n - 1):
                for k in range(sides):
                    z = (k + 1) % sides; t += [(R[i, k], R[i, z], R[i + 1, k]), (R[i, z], R[i + 1, z], R[i + 1, k])]
            for f, v in list(m.items()):
                if isinstance(v, np.ndarray) and len(v) == o and f not in ('T', 'tex', 'mat'):
                    add = dict(P=ring, S0=ring, N=ring * 0 + [0, 0, 1.], SN=ring * 0 + [0, 0, 1.], WT=np.repeat(W, sides, 0), UV=np.repeat(uv, sides, 0)).get(f)
                    m[f] = np.concatenate([v, add if add is not None else np.repeat(v[old[:1]], n * sides, 0)])
            m['T'] = np.concatenate([T[~gone], np.array(t)])
            A, An = np.r_[m['P'], V], np.r_[m['N'], N]; w = wide if flat else 0.
            if os.environ.get('SUIT', '').endswith(('leifang_110', 'leifang_255', 'leifang_87')):
                thin *= 1.6   # it crosses the collarbone where the neck's skin and the chest's lie over each other
            A, An = pull(block(R, up, near_tris(V, F, q) + len(m['P']), thin, w), A, An); m['P'] = A[:len(m['P'])]; m['N'] = An[:len(m['P'])]
            m.setdefault('cords', []).append(dict(R=R, held=up, radius=thin, wide=w)); m['cord'] = np.unique(np.concatenate([x['R'].ravel() for x in m['cords']]))
            done.append((m, R, up)); print('strap: piece', m['i'], '%d old rings, now %d, held at %d; %.1f x %.1f mm, %.0f mm long; from (%.2f %.2f %.2f) over (%.2f %.2f %.2f) to (%.2f %.2f %.2f); triangles gone %d' % (len(sets), n, up, 2e3 * thin, 2e3 * wide, 1e3 * long, *q[0], *q[up], *q[-1], gone.sum()))
    return done
