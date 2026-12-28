# SPDX-License-Identifier: GPL-3.0-or-later
"""A suit's own straps, laid by the game along a taut line each frame (runtime/sc2_straps.c, "PL02"). Nothing is cut and
nothing is sewn: the strap keeps its cloth, its picture and its joins, and goes over from the bones to the line in the first
20 mm from where it is sewn on."""
import os, struct
import numpy as np
import snug, cord
from tight import skin_at

STEP, RAMP = .007, .020
smooth = lambda x: x * x * (3 - 2 * x)


def block(nodes, held, tris, lift, wide, loose, bound):
    head = b'XSTRPL02' + struct.pack('<4H3fI', len(nodes), 1, held, len(tris), float(len(bound)), lift, wide, loose)
    b = head + np.asarray(nodes, '<u2').tobytes() + np.asarray(tris, '<u2').tobytes(); b += bytes(-len(b) % 4)
    return b + b''.join(struct.pack('<2H8f', int(v), int(k), *map(float, x)) for v, k, x in bound)


def frames(p, V, N, F):
    """as the game has them: out of the skin, across, along"""
    near = F[(((V[F].mean(1)[:, None] - p[None, ::3]) ** 2).sum(2).min(1) < .08 ** 2)]; n = skin_at(p, V, N, near)[1]
    for _ in range(4):
        n[1:-1] = .25 * (n[:-2] + 2 * n[1:-1] + n[2:])
    a = np.r_[p[1:2] - p[:1], p[2:] - p[:-2], p[-1:] - p[-2:-1]]; a /= np.linalg.norm(a, axis=1, keepdims=True) + 1e-12
    u = n - (n * a).sum(1, keepdims=True) * a; u /= np.linalg.norm(u, axis=1, keepdims=True) + 1e-12
    return np.stack([u, np.cross(a, u), a], 1)


def flat(fr, rings, al, c0, d, t):
    """a flat strap's own thin way is out, not the skin's under it: it then lies flat however it was turned"""
    at, up = [], []
    for q, a in zip(rings, al):
        m = q.mean(0); k = np.linalg.norm(c0 - m, axis=1).argmin(); e = q - m; e = e - np.outer(e @ a, a)
        if len(q) < 3 or np.linalg.norm(c0[k] - m) > 1e-3:
            continue
        sd = np.linalg.svd(e, full_matrices=False)[2][0]; u = np.cross(a, sd); j = np.abs(t - d[k]).argmin(); u = u * np.sign(u @ fr[j, 0] + 1e-9); at.append(d[k]); up.append(u)
    if len(at) < 3:
        return fr
    at, up = np.array(at), np.array(up)
    for i in range(1, len(up)):   # (one way round all along it)
        up[i] *= np.sign(up[i] @ up[i - 1] + 1e-9)
    j = np.abs(t[:, None] - at).argmin(0); up *= np.sign((up * fr[j, 0]).sum() + 1e-9)
    u = np.stack([np.interp(t, at, up[:, k]) for k in range(3)], 1); a = fr[:, 2]; u -= (u * a).sum(1, keepdims=True) * a; u /= np.linalg.norm(u, axis=1, keepdims=True) + 1e-12
    return np.stack([u, np.cross(a, u), a], 1)


def slices(m, s, step, L):
    """the triangles of m cut where s (one number a vertex) passes a whole step; every array of the piece grows with it"""
    T = [tuple(t) for t in np.asarray(m['T'])]; n = len(m['P']); s = list(s); new = []; memo = {}
    def cut(a, b, v):
        k = (min(a, b), max(a, b), v)
        if k not in memo:
            memo[k] = n + len(new); f = (v - s[k[0]]) / (s[k[1]] - s[k[0]]); new.append((k[0], k[1], f)); s.append(v)
        return memo[k]
    out = []
    for t in T:   # slab by slab: every new corner lies on one of the triangle's own edges
        z = [s[i] for i in t]; k0, k1 = int(np.floor(min(z) / step + 1e-6)), int(np.ceil(max(z) / step - 1e-6))
        if k1 - k0 <= 1 or max(z) - min(z) > .5 * L:   # (across the knot where a halter's two ends meet)
            out.append(t); continue
        for k in range(k0, k1):
            lo, hi = k * step, (k + 1) * step; poly = []
            for e in range(3):
                a, b = t[e], t[(e + 1) % 3]; x, y = s[a], s[b]
                if (x > lo - 1e-7 or k == k0) and (x < hi + 1e-7 or k == k1 - 1):
                    poly.append(a)
                for v in ((lo, hi) if y > x else (hi, lo)):
                    if min(x, y) + 1e-7 < v < max(x, y) - 1e-7:
                        poly.append(cut(a, b, v))
            poly = [q for i, q in enumerate(poly) if q != poly[i - 1]]
            out += [(poly[0], poly[i], poly[i + 1]) for i in range(1, len(poly) - 1)]
    if new:
        own = len(m['P'])
        for k, v in list(m.items()):
            if isinstance(v, np.ndarray) and k not in ('T', 'tex', 'mat') and v.ndim > 1 and len(v) == own:
                v = np.concatenate([v, np.zeros((len(new),) + v.shape[1:], v.dtype)])
                for q, (i, j, f) in enumerate(new):   # (one may lie between two that are new themselves)
                    v[own + q] = v[i] * (1 - f) + v[j] * f
                m[k] = v
    m['T'] = np.array(out); return np.array(s)


def line(suit, p, chain):
    """the strap's middle line in the file and on her: with the places it is sewn to at each end; which corners are its own"""
    rings, ea, eb = chain[:3]; c = np.array([p[q].mean(0) for q in rings])
    reach = max(np.linalg.norm(p[q] - p[q].mean(0), axis=1).max() for q in rings) + 5e-4; own = []; hits = []
    for x in suit:
        s0 = x['S0']; u = np.unique(x['T']).astype(int); v = np.zeros(len(s0), bool)
        if len(u):
            v[u] = np.linalg.norm(s0[u][:, None] - np.concatenate([p[q] for q in rings]), axis=2).min(1) < 1e-4
        own.append(v); hits.append(v.sum())
    mids, wts, ok = [], [], []
    for k, q in enumerate(rings):
        P, W = [], []
        for x, v in zip(suit, own):
            i = np.nonzero(v)[0]
            if len(i):
                i = i[np.linalg.norm(x['S0'][i][:, None] - p[q], axis=2).min(1) < 1e-4]; P.append(x['P'][i]); W.append(x['WT'][i])
        P, W = np.concatenate(P) if P else [], np.concatenate(W) if W else []
        if len(P):
            mids.append(P.mean(0)); wts.append(W.mean(0)); ok.append(k)
    if len(ok) < 5:
        return None
    c = c[ok]; mids, wts = np.array(mids), np.array(wts)
    def tie(e, k):
        e = np.setdiff1d(e, np.concatenate(rings))
        if not len(e):
            return None
        d = np.linalg.norm(p[e] - p[rings[ok[k]]].mean(0), axis=1); o = p[e[d.argsort()[:4]]]
        if d.min() > .06:
            return None
        P, W = [], []
        for x in suit:
            u = np.unique(x['T']).astype(int)
            if len(u):
                i = u[np.linalg.norm(x['S0'][u][:, None] - o, axis=2).min(1) < 1e-4]; P.append(x['P'][i]); W.append(x['WT'][i])
        P, W = np.concatenate(P), np.concatenate(W)
        return (o.mean(0), P.mean(0), W.mean(0)) if len(P) else None
    a, b = tie(ea, 0), tie(eb, -1)
    c0 = np.array(([a[0]] if a else []) + list(c) + ([b[0]] if b else [])); c1 = np.array(([a[1]] if a else []) + list(mids) + ([b[1]] if b else []))
    return c0, c1, (a[2] if a else wts[0]), (b[2] if b else wts[-1]), own, [p[q] for q in rings], reach


def off_panels(suit, p, chain, got):
    """the line cut short of every place along it where a panel is sewn on (the same test as below, where such a panel is left whole)"""
    for _ in range(4):
        c0, own, rings, reach = got[0], got[4], got[5], got[6]; d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(c0, axis=0), axis=1))]; L = d[-1]; at = []
        for x, v in zip(suit, own):
            if not v.any():
                continue
            s0 = x['S0']; T = np.asarray(x['T']); g, u = cord.along(s0, c0); s = np.interp(u, np.arange(len(d)), d)
            for _ in range(6):
                v = v | (np.isin(np.arange(len(v)), T[v[T].any(1)]) & (g < 3 * reach) & (s > .010) & (s < L - .010))
            other = ~v; e = np.where(other, np.where(s < L / 2, 0., L), s); far = v[T].any(1) & (other & (g > 3 * reach))[T].any(1) & (np.ptp(e[T], axis=1) > .025)
            q = np.unique(T[far]); at.append(s[q[v[q]]])
        at = np.concatenate(at) if at else np.zeros(0)
        if not len(at):
            return got
        r = chain[0]; c = np.array([p[q].mean(0) for q in r]); w = np.interp(cord.along(c, c0)[1], np.arange(len(d)), d); n = len(r); sewn = np.zeros(n, bool); sewn[np.abs(at[:, None] - w).argmin(1)] = True
        if os.environ.get('SHOWR'):
            print('PANEL at rings', np.nonzero(sewn)[0], 'of', n)
        z = np.r_[-1, np.nonzero(sewn)[0], n]; j = np.diff(z).argmax(); a, b = z[j] + 1, z[j + 1]
        if b - a < 6:
            return None
        print('strap ends at a panel: rings %d..%d of %d' % (a, b - 1, n))
        chain = (r[a:b], r[a - 1] if a else chain[1], r[b] if b < n else chain[2]) + tuple(chain[3:]); got = line(suit, p, chain)
        if got is None:
            return None
    return got


def straps(suit, src, skin, whole):
    V, N, F = snug.join(skin, 'P', 'N'); SW = np.concatenate([m['WT'] for m in skin]); body = [m for m in skin if 'S0' in m]; V0, N0, F0 = snug.join([dict(P=m['S0'], S0=m['S0'], SN=m['SN'], T=m['T'][(np.asarray(m['T']) < len(m['S0'])).all(1)]) for m in body], 'S0', 'SN'); done = []; ends = []
    for p, w in whole:
        for ch in cord.parts(p, w):
            got = line(suit, p, ch)
            if got is None:
                continue
            got = off_panels(suit, p, ch, got)
            if got is None:
                print('left alone: the edge of a panel'); continue
            c0, c1, wa, wb, own, rings, reach = got
            if max(c1[0, 2], c1[-1, 2]) < .03 and c1[[0, -1], 1].min() > 1.50:   # (a necklace's back alone: its front would stay as it is)
                print('left alone: behind the neck only'); continue
            al = np.gradient(np.array([q.mean(0) for q in rings]), axis=0); al /= np.linalg.norm(al, axis=1, keepdims=True) + 1e-12
            sec = np.median([cord.section(q, a) for q, a in zip(rings, al) if len(q) >= 3], axis=0)
            if sec[1] > .0069:
                print('left alone: %.1f mm wide' % (2e3 * sec[1])); continue
            d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(c0, axis=0), axis=1))]; L = d[-1]; n = int(np.clip(round(L / STEP / 4) * 4 + 1, 13, 97)); t = np.linspace(0, L, n)
            at = lambda q: np.stack([np.interp(t, d, q[:, k]) for k in range(q.shape[1])], 1)
            q0, q1 = at(c0), at(c1); fr = frames(q0, V0, N0, F0); fr = flat(fr, rings, al, c0, d, t) if sec[1] > 1.5 * sec[0] else fr; step = L / (n - 1); half = float(np.clip(sec[0], .0009, .004))
            # which bones carry the line before it is pulled: the skin's beside it, the cloth's at its ends
            was = q1; q1 = cord.inward(q1, V, N, F)
            if np.abs(q1 - was).max() > .008:   # (only a shoulder strap that was moved: a neck strap may slant away from its cup)
                q1 = follow(suit, q1, V, N, F, SW)
            near = cord.near_tris(V, F, q1); _, _, tt, bb, _ = skin_at(q1, V, N, near); W = (bb[..., None] * SW[near[tt]]).sum(1)
            for e, k in ((wa, 0), (wb, n - 1)):
                f = np.clip(1 - np.linalg.norm(q1 - q1[k], axis=1) / .04, 0, 1)[:, None]; W = W * (1 - f) + e * f
            for _ in range(12):
                W[1:-1] = (W[:-2] + 2 * W[1:-1] + W[2:]) / 4
            W = np.where(W >= np.sort(W, 1)[:, [-3]], W, 0); W /= W.sum(1, keepdims=True)
            top = q1[:, 1].argmax(); top = top if 3 < top < n - 4 else n // 2; held = min(max(4 * int(round(top / 4)), 4), n - 5); bound = []
            for x, v in zip(suit, own):
                if not v.any():
                    continue
                s0 = x['S0']; g, u = cord.along(s0, c0); s = np.interp(u, np.arange(len(d)), d); T = np.asarray(x['T'])
                for _ in range(6):   # knots, bows and adjusters on the way are the strap's too
                    v = v | (np.isin(np.arange(len(v)), T[v[T].any(1)]) & (g < 3 * reach) & (s > .010) & (s < L - .010))
                other = ~v; s[other] = np.where(s[other] < L / 2, 0., L)
                k = v[T].any(1); far = k & (other & (g > 3 * reach))[T].any(1) & (np.ptp(s[T], axis=1) > .025); k &= ~far; far.any() and print('  piece %d: %d triangles to a panel left whole' % (x['i'], far.sum())); wide_ = np.ptp(s[T[k]], axis=1); print('  piece %d: %d triangles, longest %.0f mm' % (x['i'], k.sum(), 1e3 * wide_[wide_ < .5 * L].max(initial=0)) + (', %d across the knot' % (wide_ > .5 * L).sum() if (wide_ > .5 * L).any() else '')); rest = T[~k]; x['T'] = T[k]; s = slices(x, s, step, L); x['T'] = np.concatenate([rest, x['T']])
                i = np.unique(x['T'][len(rest):]); i = i[(s[i] > 1e-6) & (s[i] < L - 1e-6)]; z = np.minimum(s[i], L - s[i]); share = smooth(np.clip(z / min(RAMP, .3 * L), 0, 1))
                j = np.minimum((s[i] / step).astype(int), n - 2); f = s[i] / step - j; c = q0[j] * (1 - f[:, None]) + q0[j + 1] * f[:, None]
                M = fr[j] * (1 - f[:, None, None]) + fr[j + 1] * f[:, None, None]; off = np.einsum('vak,vk->va', M, x['S0'][i] - c); nn = np.einsum('vak,vk->va', M, x['SN'][i])
                off[:, 0] = off[:, 0] * max(1., half / sec[0]) if sec[0] > 2e-4 else off[:, 0] + half   # (a strap thinner than that would go under between two points)
                bound.append((x, i, j, f, share, off, nn)); x['cord'] = np.union1d(x.get('cord', np.zeros(0, int)), i).astype(int)
            m = bound[0][0]; o = len(m['P']); R = o + np.arange(n)   # the line's own points: in no triangle
            for f, v in list(m.items()):
                if isinstance(v, np.ndarray) and len(v) == o and f not in ('T', 'tex', 'mat'):
                    add = dict(P=q1, S0=q0, N=q1 * 0 + [0, 0, 1.], SN=q1 * 0 + [0, 0, 1.], WT=W, UV=np.c_[np.arange(n) * 1e-4, np.full(n, len(done) * 1e-3)]).get(f)
                    m[f] = np.concatenate([v, add if add is not None else np.repeat(v[:1], n, 0)])
            c = dict(R=R, held=held, wide=float(sec[1]), lift=1.1 * half, bound=bound, loose=cord.LOOSE); m.setdefault('lines', []).append(c); done.append((m, R, held))
            ends += [(q1[0].copy(), half), (q1[-1].copy(), half)]
            print('strap rides: %d points, %d vertices, %.1f x %.1f mm, %.0f mm long; from (%.2f %.2f %.2f) over (%.2f %.2f %.2f) to (%.2f %.2f %.2f)' % (n, sum(len(b[1]) for b in bound), 2e3 * sec[0], 2e3 * sec[1], 1e3 * L, *q1[0], *q1[held], *q1[-1]))
    raise_ends(suit, ends, V, N, F)
    return done


SLANT, FOLLOW, AROUND = .20, float(os.environ.get('FOLLOW', '.026')), .135


def follow(suit, q, V, N, F, SW):
    """a strap moved in over the shoulder (cord.inward) while the corner of the top it is sewn to stayed out ran sideways from it,
    in a zigzag with the armhole's edge: the corner comes in after it until the strap leaves it nearly upright (SLANT), the cloth
    around with it, less and less, on the skin as before, and on the bones of the skin where it now lies: by its own it still went out
    with a raised arm"""
    top = int(q[:, 1].argmax()); k = 0 if q[0, 2] > q[-1, 2] else -1; e = q[k].copy(); side = np.sign(e[0])
    if not 3 < top < len(q) - 4 or e[2] < 0 or side != np.sign(q[top, 0]):
        return q
    up = np.hypot(*(q[top] - e)[1:]); by = min(abs(e[0]) - abs(q[top, 0]) - SLANT * up, FOLLOW)
    if by < .004:
        return q
    def shift(X, B=None):
        w = smooth(np.clip(1 - np.linalg.norm(X - e, axis=1) / AROUND, 0, 1)) * smooth(np.clip((X[:, 2] + .03) / .03, 0, 1)); i = np.nonzero(w > 1e-4)[0]
        d = np.zeros((len(X), 3 + (SW.shape[1] if B is not None else 0)))
        if len(i):
            r = X[i].copy(); r[:, 0] -= side * by * w[i]; near = F[((V[F].mean(1) - e) ** 2).sum(1) < .19 ** 2]
            for _ in range(2):
                h, n = skin_at(r, V, N, near)[:2]; h0 = skin_at(X[i], V, N, near)[0]; r += np.clip(h0 - h, -.02, .02)[:, None] * n
            d[i, :3] = r - X[i]
            if B is not None:
                _, _, t, b, _ = skin_at(r, V, N, near); d[i, 3:] = ((b[..., None] * SW[near[t]]).sum(1) - B[i]) * w[i, None]
        return d
    # the edging is a finer piece than the cloth it lies on: moved point by point it bent away from the cloth's long straight edges
    # and skin showed between them, so it goes with the triangle of the cloth it lies on
    def area(m):
        T = np.asarray(m['T']).reshape(-1, 3); c = m['P'][T]; k = (np.linalg.norm(c.mean(1) - e, axis=1) < AROUND) & (c[:, :, 2].mean(1) > -.01)
        return T[np.linalg.norm(c - e, axis=2).min(1) < AROUND + .03], np.linalg.norm(np.cross(c[k, 1] - c[k, 0], c[k, 2] - c[k, 0]), axis=1).sum() / 2, k.sum()
    A = [area(m) if len(m['P']) and len(m['T']) else (np.zeros((0, 3), int), 0., 0) for m in suit]
    big = max(A, key=lambda a: a[1] ** 2 / max(a[2], 1)); host = [a > .25 * big[1] > 0 and a / max(c, 1) > .4 * big[1] / max(big[2], 1) for _, a, c in A]   # (by the size of its triangles: with the strap in it an edging has as much cloth)
    P = []; Q = []; D = []; T = []; o = 0; own = []
    for m, (t, *_), y in zip(suit, A, host):
        d = shift(m['P'].astype(float), m['WT'].astype(float)) if len(m['P']) else None; own.append(d)
        if y:
            P.append(m['P'].astype(float)); Q.append(m['N'].astype(float)); D.append(d); T.append(t + o); o += len(m['P'])
    if T:
        P, Q, D, T = map(np.concatenate, (P, Q, D, T))
    def ride(X, d):
        k = np.nonzero(np.linalg.norm(X - e, axis=1) < AROUND + .01)[0]
        if len(k) and len(T):
            _, _, t, b, _ = skin_at(X[k], P, Q, T); far = np.linalg.norm((b[..., None] * P[T[t]]).sum(1) - X[k], axis=1); y = 1 - smooth(np.clip((far - .018) / .020, 0, 1))
            d = d.copy(); d[k] += ((b[..., None] * D[T[t]]).sum(1)[:, :d.shape[1]] - d[k]) * y[:, None]
        return d
    for m, y, d in zip(suit, host, own):
        if len(m['P']):
            d = d if y else ride(m['P'].astype(float), d); m['P'][:] = m['P'] + d[:, :3]; m['WT'] = m['WT'] + d[:, 3:]
    print('corner follows its strap: %.0f mm in, from %.0f' % (1e3 * by, 1e3 * abs(e[0]))); return q + ride(q, shift(q))


def raise_ends(suit, ends, V, N, F, reach=.045):
    """where the pulled strap goes over to cloth that is only posed (its own next part, a cup's tip) that cloth may lie in the
    skin, and the strap breaks off there: it is put on the skin, going out to nothing `reach` further on"""
    for e, half in ends:
        near = F[((V[F].mean(1) - e) ** 2).sum(1) < .10 ** 2]; P = [np.nonzero((((m['P'] - e) ** 2).sum(1) < reach ** 2) & (np.isin(np.arange(len(m['P'])), m['T']) | np.isin(np.arange(len(m['P'])), np.concatenate([c['R'] for c in m.get('lines', [])] or [[-1]]))))[0] for m in suit]
        if not len(near) or not sum(map(len, P)):
            continue
        X = np.concatenate([m['P'][i] for m, i in zip(suit, P)]); h, n = skin_at(X, V, N, near)[:2]; r = np.linalg.norm(X - e, axis=1)
        k = r < max(.010, 2.5 * half); top = np.percentile(h[k], 80) if k.any() else 1.; need = min(1.6 * half + .0008 - top, .006)   # (the upper side of the strap there, off the skin)
        if need < 3e-4:
            continue
        d = (need * smooth(np.clip((reach - r) / (reach - .015), 0, 1)))[:, None] * n; o = 0
        for m, i in zip(suit, P):
            m['P'][i] += d[o:o + len(i)]; o += len(i)
        print('strap end raised %.1f mm at (%.2f %.2f %.2f)' % (1e3 * need, *e))


def pack(m, c, number, tris):
    """the block for one line; number(piece, vertex) = its number in the model, None if it is not drawn"""
    b = []
    for x, i, j, f, share, off, nn in c['bound']:
        for q in range(len(i)):
            k = number(x, i[q])
            if k is not None:
                b.append((k, j[q], (f[q], share[q], *off[q], *nn[q])))
    return block([number(m, a, True) for a in c['R']], c['held'], tris, c['lift'], c['wide'], c['loose'], b)
