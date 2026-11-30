#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Tommy McLeroy. Part of Soulcalibur II Recomp: https://github.com/tmcleroy/soulcalibur2-recomp
#
# The app's icon, drawn from scratch: a steel "II" (the outlines of Cinzel Black, assets/icon/fonts, SIL OFL 1.1) in
# bands of light to dark, a rim and a deep drop, with an original hero's sword laid diagonally over it, on a dark
# rounded tile. Writes assets/icon/icon.svg as plain polygons and paths (no transform=: tools/make_icons.sh, recomp-common's,
# renders it with ImageMagick, which places transformed shapes wrongly). Needs fonttools and shapely:
#   python3 assets/icon/icon.py
# then, for every size and form (PNGs, icon.icns, icon.ico, icon_png.h and the Android mipmaps):
#   recomp-common/tools/make_icons.sh assets/icon/icon.svg assets/icon android/app/src/main/res

import io, math, os
from fontTools.pens.basePen import BasePen
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from shapely import affinity
from shapely.geometry import Point, Polygon
from shapely.ops import unary_union

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'icon.svg')
TILE = '#0d1016'

def font(name, weight=None):
    f = TTFont(os.path.join(HERE, 'fonts', name))
    if weight:
        f = instancer.instantiateVariableFont(f, {'wght': weight})
        buf = io.BytesIO(); f.save(buf); buf.seek(0); f = TTFont(buf)
    return f

class Flat(BasePen):
    def __init__(self, glyphs):
        super().__init__(glyphs); self.contours = []; self.c = []
    def _moveTo(self, p): self.c = [p]
    def _lineTo(self, p): self.c.append(p)
    def _curveToOne(self, a, b, c):
        p = self.c[-1]
        for k in range(1, 9):
            t = k / 8; u = 1 - t
            self.c.append(tuple(u**3*p[i] + 3*u*u*t*a[i] + 3*u*t*t*b[i] + t**3*c[i] for i in (0, 1)))
    def _qCurveToOne(self, a, b):
        p = self.c[-1]
        for k in range(1, 7):
            t = k / 6; u = 1 - t
            self.c.append(tuple(u*u*p[i] + 2*u*t*a[i] + t*t*b[i] for i in (0, 1)))
    def _closePath(self):
        if len(self.c) > 2: self.contours.append(self.c)
        self.c = []
    _endPath = _closePath

def text(f, s, track=0):
    glyphs = f.getGlyphSet(); cmap = f.getBestCmap(); x = 0; parts = []
    for ch in s:
        g = glyphs[cmap[ord(ch)]]; pen = Flat(glyphs); g.draw(pen); shape = None
        for c in pen.contours:
            p = Polygon([(x + a, -b) for a, b in c]).buffer(0)
            shape = p if shape is None else shape.symmetric_difference(p)
        if shape is not None: parts.append(shape)
        x += g.width + track
    return unary_union(parts)

def fit(shape, width, cx, top):
    x0, y0, x1, y1 = shape.bounds; s = width / (x1 - x0)
    shape = affinity.scale(shape, s, s, origin=(x0, y0))
    x0, y0, x1, y1 = shape.bounds
    return affinity.translate(shape, cx - (x0 + x1) / 2, top - y0)

def polygons(shape):
    return [p for p in (shape.geoms if hasattr(shape, 'geoms') else [shape]) if isinstance(p, Polygon) and p.area > 0.5]

def path(shape, fill, extra=''):
    out = []
    for p in polygons(shape):
        d = ' '.join('M' + ' L'.join('%.1f %.1f' % c for c in list(r.coords)[:-1]) + ' Z' for r in [p.exterior, *p.interiors])
        out.append('<path d="%s" fill="%s" fill-rule="evenodd"%s/>' % (d, fill, extra))
    return out

def bands(shape, colours, y0=None, y1=None):
    b = shape.bounds; y0 = b[1] if y0 is None else y0; y1 = b[3] if y1 is None else y1
    x0, x1 = b[0], b[2]; n = len(colours); out = []
    for i, c in enumerate(colours):
        a = y0 + (y1 - y0) * i / n - (1e4 if i == 0 else 0)
        bb = y0 + (y1 - y0) * (i + 1) / n + (1e4 if i == n - 1 else 0)
        out += path(shape.intersection(Polygon([(x0-50, a), (x1+50, a), (x1+50, bb), (x0-50, bb)])), c)
    return out

def drop(shape, dx, dy, DROP):
    walls = []; length = math.hypot(dx, dy)
    for p in polygons(shape.buffer(0)):
        for ring in [p.exterior, *p.interiors]:
            cs = list(ring.coords)
            for a, b in zip(cs, cs[1:]):
                ex, ey = b[0]-a[0], b[1]-a[1]; l = math.hypot(ex, ey)
                if l < 0.01: continue
                nx, ny = ey/l, -ex/l
                if p.contains(Point((a[0]+b[0])/2 + nx*0.5, (a[1]+b[1])/2 + ny*0.5)): nx, ny = -nx, -ny
                if nx*dx + ny*dy <= 0: continue
                lit = (-nx*0.6 - ny*0.8 + 1) / 2
                colour = DROP[min(len(DROP)-1, int((1-lit)*len(DROP)))]
                key = ((a[0]+b[0])*dx + (a[1]+b[1])*dy) / 2 / length
                walls.append((key, [a, b, (b[0]+dx, b[1]+dy), (a[0]+dx, a[1]+dy)], colour))
    out = path(affinity.translate(shape, dx, dy), DROP[0])
    for _, q, c in sorted(walls, key=lambda w: w[0]):
        out.append('<polygon points="%s" fill="%s" stroke="%s" stroke-width="0.8"/>' % (' '.join('%.1f,%.1f' % t for t in q), c, c))
    return out

def tile():
    return ['<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" viewBox="0 0 1024 1024">',
            '<!-- Made by assets/icon/icon.py: edit that, not this. -->',
            '<rect width="1024" height="1024" rx="224" fill="%s"/>' % TILE]

# The hero's sword: local coords (x across, y down), the tip at y=0; plain polygons only.
def hero_sword():
    L = 520  # blade length
    blade = Polygon([(0, 0), (-30, 46), (-30, L), (30, L), (30, 46)])
    left = Polygon([(0, 0), (-30, 46), (-30, L), (0, L)])
    fuller = Polygon([(-6, 90), (6, 90), (6, L - 30), (-6, L - 30)])
    g = L
    # swept guard: two wings rising outwards to points, a centre block
    guard = unary_union([
        Polygon([(-36, g - 6), (36, g - 6), (40, g + 34), (-40, g + 34)]),
        Polygon([(-36, g + 30), (-36, g - 6), (-70, g - 34), (-112, g - 58), (-96, g - 18), (-70, g + 18)]),
        Polygon([(36, g + 30), (36, g - 6), (70, g - 34), (112, g - 58), (96, g - 18), (70, g + 18)]),
    ])
    gem = Point(0, g + 14).buffer(15, 24)
    grip = Polygon([(-15, g + 34), (15, g + 34), (15, g + 150), (-15, g + 150)])
    wraps = unary_union([Polygon([(-15, g + 50 + i * 24), (15, g + 40 + i * 24), (15, g + 50 + i * 24), (-15, g + 60 + i * 24)]) for i in range(4)])
    pommel = unary_union([Polygon([(-26, g + 150), (26, g + 150), (18, g + 168), (-18, g + 168)]),
                          Polygon([(0, g + 160), (18, g + 178), (0, g + 196), (-18, g + 178)])])
    return dict(outline=unary_union([blade, guard, grip, pommel]), blade=blade, left=left, fuller=fuller,
                guard=guard, gem=gem, grip=grip, wraps=wraps, pommel=pommel)

SWORD = [('blade', '#c9d6ea'), ('left', '#f4f8ff'), ('fuller', '#7f95bd'), ('guard', '#5b49c9'),
         ('grip', '#3a2f8f'), ('wraps', '#7c6af0'), ('pommel', '#5b49c9'), ('gem', '#ffcf4a')]

def centred(parts, scale, angle, cx, cy, mirror=False):
    """Each part scaled about the weapon's middle, optionally mirrored, rotated (clockwise on screen) and moved to cx, cy."""
    b = parts['outline'].bounds; mx, my = (b[0] + b[2]) / 2, (b[1] + b[3]) / 2
    out = {}
    for k, s in parts.items():
        s = affinity.translate(s, -mx, -my)
        s = affinity.scale(s, -scale if mirror else scale, scale, origin=(0, 0))
        out[k] = affinity.translate(affinity.rotate(s, angle, origin=(0, 0)), cx, cy)
    return out

def draw_c(parts, order, sep='#0d1016', sep_w=10):
    out = path(parts['outline'].buffer(sep_w, join_style=2), sep)
    for key, colour in order: out += path(parts[key], colour)
    return out


def main():
    pal = dict(bands=['#ffffff', '#e4edf8', '#b9cbe3', '#8aa5cc', '#5f7fb4', '#3f5b92'],
               rim='#dfe9f7', rim_dark='#5d6f8c', drop=['#1f3a73', '#182e5c', '#12234a', '#0b1733'])
    w = fit(text(font('Cinzel-wght.ttf', 900), 'II'), 420, 500, 290)
    out = tile()
    outline = w.buffer(12, join_style=1)
    out += drop(outline, 28, 56, pal['drop'])
    out += path(outline, pal['rim_dark']); out += path(w.buffer(7, join_style=1), pal['rim']); out += bands(w, pal['bands'])
    out += draw_c(centred(hero_sword(), 0.98, 42, 512, 520), SWORD)
    out.append('</svg>')
    with open(OUT, 'w') as f:
        f.write('\n'.join(out) + '\n')


if __name__ == '__main__':
    main()
