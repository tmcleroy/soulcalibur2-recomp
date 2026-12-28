# SPDX-License-Identifier: GPL-3.0-or-later
"""cloth that lies on her skin goes, in the game, with the very spot of the skin under it (runtime/sc2_straps.c, "XSWRAP01"), after the skin
is smoothed: with bones alone it creased where the skin no longer does and went under it at the collarbone."""
import os, struct
import numpy as np
from snug import nearest
from pose import ix, js, CHESTJ
HEAD = ix['ATAMA']


def _hair():
    """the head's joints and all that swings (hair, ribbons, cloth of her own) but the chest's: nothing on them is skin a strap lies on"""
    o = []
    for i, j in enumerate(js):
        k = i
        while k >= 0 and k != HEAD: k = js[k]['par']
        if k == HEAD or (j['type'] in (11, 12) and not j['name'].startswith(CHESTJ)): o.append(i)
    return o


HAIR = _hair()   # (Sophitia's neck bow was tied to her braid)
ss = lambda x, a, b: (lambda t: t * t * (3 - 2 * t))(np.clip((np.asarray(x, float) - a) / (b - a), 0, 1))
unit = lambda v: v / (np.linalg.norm(v, axis=-1, keepdims=True) + 1e-12)
LOW = (1.37, 1.43)


def plan(body, keep):
    """for every point of the cloth up there: the skin triangle, where on it, how much it goes with it, place and normal from there"""
    sk = [(m, np.asarray(m.get('TF', m['T']))) for m in body if not m['suit']] + [(m, np.asarray(m['T'])) for m in keep if m.get('skinned') and 'WT' in m]
    P, N, T, own = [], [], [], []; o = 0
    for m, t in sk:
        t = t[(m['P'][t][:, :, 1].min(1) > LOW[0] - .06) & (np.abs(m['P'][t][:, :, 0]).max(1) < .42) & (m['P'][t][:, :, 1].max(1) < 1.64)]
        t = t[m['WT'][t][:, :, HAIR].sum(2).max(1) < .35] if 'WT' in m else t   # (not her chin or her hair)
        P.append(m['P']); N.append(unit(m['N'])); T.append(t + o); own += [(m, i) for i in range(len(m['P']))]; o += len(m['P'])
    P = np.concatenate(P); N = np.concatenate(N); T = np.concatenate(T); a = np.linalg.norm(np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), axis=1); T = T[a > 1e-9]
    suit = [m for m in body if m['suit'] and len(m['T'])]; out = []
    if not suit or not len(T):
        return out
    Q = []; who = []
    for m in suit:
        v = np.unique(m['T']); v = np.union1d(v, np.concatenate([c['R'] for c in m.get('lines', [])] or [np.zeros(0, int)])).astype(int); v = v[m['P'][v, 1] > LOW[0]]
        no = [q for _, q in m.get('strands', [])] + ([m['stiff']] if 'stiff' in m else [])
        if no: v = np.setdiff1d(v, np.concatenate(no))
        Q.append(m['P'][v]); who += [(m, i) for i in v]
    Q = np.concatenate(Q)
    if not len(Q):
        return out
    u, first, iv = np.unique(np.round(Q, 5), axis=0, return_index=True, return_inverse=True); iv = iv.ravel(); U = Q[first]
    t, b, q = nearest(U, P, T); n = unit((b[..., None] * N[T[t]]).sum(1)); h = np.linalg.norm(U - q, axis=1); share = ss(U[:, 1], *LOW) * (1 - ss(h, .012, .024))
    A = P[T[t]]; e = A[:, 1] - A[:, 0]; e = unit(e - n * (e * n).sum(1, keepdims=True)); f = np.stack([e, np.cross(n, e), n], 1); place = np.einsum('vaj,vj->va', f, U - q)
    for k, (m, i) in enumerate(who):
        j = iv[k]
        if share[j] > .01:
            out.append((m, i, [own[c] for c in T[t[j]]], b[j, 1:], share[j], place[j], f[j] @ unit(m['N'][i])))
    print('cloth on the skin: %d points' % len(out))
    return out


def rides(pl):
    """the points that go wholly with the skin, by piece"""
    o = {}
    for m, i, _, _, s, _, _ in pl:
        if s > .6: o.setdefault(id(m), set()).add(i)
    return o


def pack(pl, vid):
    """vid(piece, vertex, new): its number in the model"""
    r = b''.join(struct.pack('<I4H9f', vid(m, i, True), *[vid(x, a, None) for x, a in c], 0, *w, s, *p, *n) for m, i, c, w, s, p, n in pl)
    return b'XSWRAP01' + struct.pack('<I20x', len(pl)) + r if pl else b''
