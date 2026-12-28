# SPDX-License-Identifier: GPL-3.0-or-later
"""The swimsuit's strings: tubes of small rings of vertices (a few mm
across) joined in a line. Each run of rings between two ends (where it
meets a cup or another piece) is one string; a taut string runs straight
between its ends, over her skin where it touches it.

    runs = string_runs(U, tris)     # U: the swimsuit's vertex positions
    U_new = taut_strings(U_game, U_moved, runs, skin_V, skin_F)
"""
import numpy as np

def components(n, e):
    lab = np.arange(n)
    while True:
        old = lab.copy()
        m = np.minimum(lab[e[:, 0]], lab[e[:, 1]])
        np.minimum.at(lab, e[:, 0], m); np.minimum.at(lab, e[:, 1], m)
        lab = lab[lab]
        if (lab == old).all():
            return np.unique(lab, return_inverse=True)[1].ravel()

RING = 0.005        # edges shorter than this join a ring
RING_SIZE = 0.008   # a ring is at most this across


def weld(U, eps=1e-5):
    key = np.round(U / eps).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    return inv.ravel(), first


def string_runs(U, tris):
    """Lists of rings (each an array of vertex indices), in order along the
    string, each list with its two end rings' neighbours (vertex arrays,
    the pieces it hangs from) as (rings, end_a, end_b)."""
    inv, first = weld(U)
    W = inv[tris]
    P = U[first]
    E = np.concatenate([W[:, [0, 1]], W[:, [1, 2]], W[:, [2, 0]]])
    E = E[E[:, 0] != E[:, 1]]
    n = len(first)
    ln = np.linalg.norm(P[E[:, 0]] - P[E[:, 1]], axis=1)
    short = E[ln < RING]
    lab = components(n, short)
    nl = lab.max() + 1
    # a ring: small cluster
    size = np.zeros(nl)
    for c in range(nl):
        pass
    groups = [[] for _ in range(nl)]
    for v, c in enumerate(lab):
        groups[c].append(v)
    ring = np.zeros(nl, bool)
    for c, g in enumerate(groups):
        if 3 <= len(g) <= 12:
            Q = P[g]
            ring[c] = np.linalg.norm(Q.max(0) - Q.min(0)) < RING_SIZE
    # clusters joined by long edges
    L = E[ln >= RING]
    CA = set()
    for a, b in lab[L]:
        if a != b:
            CA.add((min(a, b), max(a, b)))
    nbr = [set() for _ in range(nl)]
    for a, b in CA:
        nbr[a].add(b); nbr[b].add(a)
    # string rings: a ring with two neighbours that are rings or ends
    chain = np.array([ring[c] and len(nbr[c]) == 2 for c in range(nl)])
    seen = np.zeros(nl, bool)
    runs = []
    for c in range(nl):
        if not chain[c] or seen[c]:
            continue
        # walk both ways
        seq = [c]; seen[c] = True
        ends = []
        for start in list(nbr[c]):
            prev, cur, part = c, start, []
            while chain[cur] and not seen[cur]:
                seen[cur] = True; part.append(cur)
                nxt = [x for x in nbr[cur] if x != prev]
                prev, cur = cur, nxt[0]
            ends.append(cur)
            if not part:
                part = []
            seq = (part[::-1] + seq) if len(ends) == 1 else (seq + part)
        if len(ends) < 2:
            continue
        to_v = lambda c_: np.where(np.isin(inv, groups[c_]))[0]
        runs.append(([to_v(x) for x in seq], to_v(ends[0]), to_v(ends[1])))
    return runs


def heights(V, F, P):
    import trimesh
    m = trimesh.Trimesh(V, F, process=False)
    cp, dist, tri = trimesh.proximity.closest_point(m, P)
    n = m.face_normals[tri]
    return dist * np.sign(((P - cp) * n).sum(1)), n


def taut_run(g, ends_g, c, ends, V, F, Vg, rounds=200):
    """New ring centres for one run: its ends where they are now, the rings
    between pulled straight (each to the point between its neighbours by
    the game's spacing) and kept off her skin (V, F) at no less than the
    game's height over its skin (Vg, F), up to 2 mm."""
    pts_g = np.vstack([ends_g[0], g, ends_g[1]])
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(pts_g, axis=0), axis=1))])
    t = s / s[-1]
    lb = np.minimum(heights(Vg, F, g)[0], 0.002)
    p = c.copy()          # from where it is: a string around her tightens onto her
    # rings behind her (a tie round her back) stay: it lies on her there,
    # and pulled round her it would slide along her back
    held = g[:, 2] < 0.0
    w0 = (s[2:] - s[1:-1]) / (s[2:] - s[:-2])          # weight of the previous point
    for _ in range(rounds):
        q = np.vstack([ends[0], p, ends[1]])
        p = w0[:, None] * q[:-2] + (1 - w0)[:, None] * q[2:]
        p[held] = c[held]
        h, n = heights(V, F, p)
        low = h < lb
        p[low] += (lb - h)[low, None] * n[low]
    return p


def taut_strings(U_game, Us, runs, F, Vg, Vs, near=None):
    """Us: the swimsuit's positions in each shape (moved by the cup steps);
    Vs: her torso in each shape, Vg the game's. Each run's rings move
    whole to their taut places. Returns new positions and the largest
    move per run (m)."""
    out = [U.copy() for U in Us]
    moved = []
    for rings, ea, eb in runs:
        g = np.array([U_game[r].mean(0) for r in rings])
        if near is not None and not near(g).any():
            moved.append(0.0)
            continue
        eg = (U_game[ea].mean(0), U_game[eb].mean(0))
        m_ = 0.0
        for k, (U, V) in enumerate(zip(Us, Vs)):
            c = np.array([U[r].mean(0) for r in rings])
            e = (U[ea].mean(0), U[eb].mean(0))
            p = taut_run(g, eg, c, e, V, F, Vg)
            for r, d in zip(rings, p - c):
                out[k][r] += d
            m_ = max(m_, np.linalg.norm(p - c, axis=1).max())
        moved.append(m_)
    return out, moved
