# SPDX-License-Identifier: GPL-3.0-or-later
"""tight.py: a halter's string pulled tight over the skin in real poses, then bound so it stays so as she moves.
A string is a chain of small rings (xstrings.py, from the DOAXBV chest tools). In each pose the rings run straight between
where the string is tied, over the skin where that is in the way; then each ring gets the place and joint weights that come
nearest to those paths in all poses (the stance counts most)."""
import os
import numpy as np, xstrings as xs, snug
from pose import posed, ix
un = lambda n: n / (np.linalg.norm(n, axis=-1, keepdims=True) + 1e-12)


def skin_at(X, V, N, F):
    t, b, q = snug.nearest(X, V, F, 24)
    n = un((b[..., None] * N[F[t]]).sum(1))
    return ((X - q) * n).sum(1), n, t, b, q


def pull(c, held, V, N, F, floor, cling, rounds=420):
    """c: ring centres from tie to tie; held ones stay. Straight between, over the skin, then drawn in towards it"""
    p = c.copy()
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(c, axis=0), axis=1))]
    w = ((s[2:] - s[1:-1]) / (s[2:] - s[:-2]))[:, None]
    free = ~held
    for r in range(rounds):
        q = p.copy()
        q[1:-1] = .4 * p[1:-1] + .6 * (w * p[:-2] + (1 - w) * p[2:])   # damped: every other ring swung against its neighbours
        p = np.where(free[:, None], q, p)
        if r % 2 or r > rounds - 6:
            h, n, *_ = skin_at(p, V, N, F)
            p += (np.maximum(floor - h, 0) * free)[:, None] * n
    tight = p.copy()
    h, n, *_ = skin_at(p, V, N, F)
    d = np.minimum(floor + (h - floor) * cling - h, 0) * free
    for _ in range(3):
        d[1:-1] = (d[:-2] + 2 * d[1:-1] + d[2:]) / 4
    p = p + d[:, None] * n
    h, n, *_ = skin_at(p, V, N, F)
    return tight, p + (np.maximum(floor - h, 0) * free)[:, None] * n


ARMS = [i for n, i in ix.items() if n.startswith(('KATA_', 'WAKI_', 'UDE_', 'TE_'))]


def bind(target, R, t, p, w, fw, keep=.02, rounds=30):
    """target[f, ring]; R[f, bone], t[f, bone]: rest places and weights (4 joints, sum 1) nearest to the targets"""
    p, w, p0, w0 = p.copy(), w.copy(), p.copy(), w.copy()
    B = np.stack([np.sort(np.argsort(-x)[:4]) for x in w])
    for i in range(len(p)):
        b = B[i]
        y = target[:, i]
        for _ in range(rounds):
            M = np.einsum('b,fbij->fij', w[i, b], R[:, b])           # row vectors: x = p M + T
            T = np.einsum('b,fbj->fj', w[i, b], t[:, b])
            A = np.concatenate([(M * fw[:, None, None]).transpose(0, 2, 1).reshape(-1, 3), np.eye(3) * keep * 10])
            p[i] = np.linalg.lstsq(A, np.concatenate([((y - T) * fw[:, None]).ravel(), p0[i] * keep * 10]), rcond=None)[0]
            X = (np.einsum('i,fbij->fbj', p[i], R[:, b]) + t[:, b]) * fw[:, None, None]
            G = X.transpose(0, 2, 1).reshape(-1, len(b))
            G = np.concatenate([G, np.eye(len(b)) * keep, np.ones((1, len(b))) * 50])
            g = np.concatenate([(y * fw[:, None]).ravel(), w0[i, b] * keep, [50.]])
            a = np.linalg.lstsq(G, g, rcond=None)[0]
            while (a < 0).any():
                on = a > 0
                a = np.zeros(len(b))
                a[on] = np.linalg.lstsq(G[:, on], g, rcond=None)[0]
            w[i] = 0
            w[i, b] = a / a.sum()
    return p, w


def turn_to(a, b):
    """rotation taking direction a to b"""
    v = np.cross(a, b); c = a @ b
    K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + K + K @ K / (1 + c)


def halter(suit, src, skin, frames, floor=.0016, cling=.35, stance=4, log=print):
    V, N, F = snug.join(skin, 'P', 'N')
    SW = np.concatenate([m['WT'] for m in skin])
    done = []; loose = set()
    for m, s0 in zip(suit, src):
        loose = set()
        xs.RING, xs.RING_SIZE = .007, .011
        runs = [r for r in xs.string_runs(s0, m['T']) if len(r[0]) >= 8 and m['P'][np.concatenate(r[0]), 1].min() > 1.2]
        nk = float(os.environ.get('NK', '1'))   # the neck turns under a strap: its loop goes only part of the way round with it
        for q in np.unique(np.concatenate([np.concatenate([a_, b_] + list(r)) for r, a_, b_ in runs])) if runs else []:
            for j in (ix['KUBI'], ix['ATAMA']):
                m['WT'][q, ix['MUNE2']] += (1 - nk) * m['WT'][q, j]; m['WT'][q, j] *= nk
        back = [r for r in runs if np.mean([m['P'][q, 2].mean() for q in r[0]]) < .01]
        front = [r for r in runs if not any(r is b for b in back)]
        for rings, ea, eb in front:
            if m['P'][ea, 1].mean() < m['P'][eb, 1].mean():
                rings, ea, eb = rings[::-1], eb, ea
            chain = [ea] + list(rings) + [eb]
            mid = lambda q: m['P'][q].mean(0)
            if back:   # and on round the neck, so it can turn the corner at the shoulder
                rb, ba, bb_ = back[0]
                b_ = [ba] + list(rb) + [bb_]
                if np.linalg.norm(mid(bb_) - mid(ea)) < np.linalg.norm(mid(ba) - mid(ea)):
                    b_ = b_[::-1]
                b_ = [q for q in b_[:4] if not np.isin(q, np.concatenate(chain)).any()]
                chain = b_[::-1] + chain
            c = np.array([m['P'][q].mean(0) for q in chain])
            W = np.array([m['WT'][q].mean(0) for q in chain])
            held = c[:, 2] < -.012; held[[0, -1]] = 1   # what lies behind her neck stays; where it comes over the shoulder it is free
            near = F[(np.linalg.norm(V[F].mean(1)[:, None] - c[None], axis=2).min(1) < .06)]
            goal, was, tightp, shapes = [], [], [], []
            for f in frames:
                s, = posed([dict(P=V, N=N, WT=SW)], f)
                a, = posed([dict(P=c, N=c * 0, WT=W)], f)
                tp, g = pull(a['P'], held, s['P'], s['N'], near, floor + .0008, cling)
                shapes.append(s); goal.append(g); was.append(a['P']); tightp.append(tp)
            goal, was = np.array(goal), np.array(was)
            R = np.array([f[0] for f in frames]); T = np.array([f[1] for f in frames])
            fw = np.ones(len(frames)); fw[:stance] = 3
            _, _, tt, bb, _ = skin_at(c, V, N, near)
            w0 = (bb[..., None] * SW[near[tt]]).sum(1)
            for j in (ix['KUBI'], ix['ATAMA']):
                w0[:, ix['MUNE2']] += (1 - nk) * w0[:, j]; w0[:, j] *= nk
            mix = np.clip(np.linalg.norm(c - c[-1], axis=1) / .05, 0, 1)[:, None]
            w0 = w0 * mix + W * (1 - mix)
            if ARMS and os.environ.get('NOARM') == '1':   # a strap round the neck never turns with the arm
                w0 = w0.copy(); w0[:, ARMS] = 0; w0 /= np.maximum(w0.sum(1, keepdims=True), 1e-9)
            up = np.zeros_like(goal)
            for again in range(4):
                p, w = bind(goal + up, R, T, c, w0, fw, rounds=12)
                p[held], w[held] = c[held], W[held]
                for _ in range(int(os.environ.get('NB','3'))):   # neighbours move alike, or a ring dips on its own
                    ws = w.copy(); ws[1:-1] = (w[:-2] + 2 * w[1:-1] + w[2:]) / 4
                    w = np.where(held[:, None], w, ws)
                w = np.array([np.where(x >= np.sort(x)[-4], x, 0) for x in w]); w /= w.sum(1, keepdims=True)
                M = np.einsum('ib,fbjk->fijk', w, R); O = np.einsum('ib,fbk->fik', w, T); y = goal + up
                for i in np.nonzero(~held)[0]:
                    A = np.concatenate([(M[:, i] * fw[:, None, None]).transpose(0, 2, 1).reshape(-1, 3), np.eye(3) * .2])
                    p[i] = np.linalg.lstsq(A, np.concatenate([((y[:, i] - O[:, i]) * fw[:, None]).ravel(), c[i] * .2]), rcond=None)[0]
                now = np.array([posed([dict(P=p, N=p * 0, WT=w)], f)[0]['P'] for f in frames])
                if again == 3:
                    break
                for k in range(len(frames)):   # still in the skin, there or half way to the next ring: aim that much higher
                    s_ = shapes[k]; y_ = now[k]
                    h, n, *_ = skin_at(np.concatenate([y_, (y_[1:] + y_[:-1]) / 2]), s_['P'], s_['N'], near)
                    need = np.maximum(floor + .0006 - h, 0) * (h > -.02); r_ = need[:len(y_)].copy()
                    r_[1:] = np.maximum(r_[1:], need[len(y_):]); r_[:-1] = np.maximum(r_[:-1], need[len(y_):])
                    r_[1:-1] = np.maximum(r_[1:-1], (r_[:-2] + r_[2:]) / 2 * .8)
                    up[k] += r_[:, None] * n[:len(y_)]

            def bends(x):
                d = un(np.diff(x, axis=1)); return np.degrees(np.arccos(np.clip((d[:, 1:] * d[:, :-1]).sum(2), -1, 1)))
            def gaps(x):
                o = []
                for f, y in zip(frames, x):
                    s, = posed([dict(P=V, N=N, WT=SW)], f)
                    z = np.concatenate([y, (y[1:] + y[:-1]) / 2]); o.append(skin_at(z, s['P'], s['N'], near)[0])
                return 1e3 * np.array(o)
            for name, x in (('before', was), ('tight', np.array(tightp)), ('goal', goal), ('bound', now)):
                b, g = bends(x), gaps(x)
                log('  %-6s stance: bend most %3.0f, sum %4.0f; off the skin median %4.1f most %4.1f, least %5.1f mm | all: bend %3.0f, most off %4.1f, least %5.1f' % (
                    name, b[:stance].max(), b[:stance].sum(1).mean(), np.median(g[:stance]), g[:stance].max(), g[:stance].min(), b.max(), g.max(), g.min()))
            log('  bound to goal: stance %.1f mm most, all %.1f' % (1e3 * np.linalg.norm(now - goal, axis=2)[:stance].max(), 1e3 * np.linalg.norm(now - goal, axis=2).max()))
            tg = lambda x: un(np.gradient(x, axis=0))
            a0, a1 = tg(c), tg(p)
            for i in range(1, len(chain) - 1):
                q = chain[i]
                m['P'][q] = (m['P'][q] - c[i]) @ turn_to(a0[i], a1[i]).T + p[i]
                m['N'][q] = m['N'][q] @ turn_to(a0[i], a1[i]).T
                m['WT'][q] = w[i]
            done.append(len(rings))
            # corners where two strings meet belong to no ring: they go with the ring they are joined to
            inrun = np.unique(np.concatenate([np.concatenate([a_, b_] + list(r)) for r, a_, b_ in runs])); t_ = np.asarray(m['T'])
            for v in np.setdiff1d(np.unique(t_[np.isin(t_, np.concatenate(chain)).any(1)]), inrun):
                nb = np.setdiff1d(np.unique(t_[(t_ == v).any(1)]), [v])
                gaps_ = np.linalg.norm(m['P'][v] - c, axis=1); i = int(gaps_.argmin())
                if not np.isin(nb, inrun).all() or gaps_[i] > .02 or v in loose:
                    continue
                loose.add(v)
                if 0 < i < len(chain) - 1:
                    m['P'][v] = (m['P'][v] - c[i]) @ turn_to(a0[i], a1[i]).T + p[i]; m['N'][v] = m['N'][v] @ turn_to(a0[i], a1[i]).T
                m['WT'][v] = m['WT'][chain[i]].mean(0)
    log('strings pulled tight: %s rings; loose corners carried: %s' % (done, len(loose) if suit else 0))
    return done
