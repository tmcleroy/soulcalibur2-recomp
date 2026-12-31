/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A swimsuit's straps, taut. Bones alone bend a cord wherever the neck turns against the chest; a real one runs the
   shortest way between its ties, lying on the skin where it meets it. That is what this does, each frame, with the
   skin the game has just posed: every ring of the cord goes half way between its neighbours, and is put back on the
   skin when that takes it inside. (The method of doaxvb-re's tools/chest/strings.py, run live.)

   The block: "XSTR" "PL01", u16 rings, sides, the ring held on the skin (the nape, or the top of a shoulder), triangles; f32 radius, f32 how far the
   cord's middle lies over the skin, f32 half its width (0: round); u32 whether the held ring may slide in the end
   (0: it stays where her skin carries it); then u16 vertex numbers: rings x sides, then triangles x 3.

   "PL02" is the suit's own strap, still sewn to its cloth, laid along such a line: u16 points on the line, 1, the held
   one, triangles; f32 bound vertices, f32 lift, f32 half its width, u32 loose; the u16 numbers as above, filled up to 4 bytes;
   then a Bound for each of the strap's vertices. The points on the line are vertices no triangle uses. */
#include "sc2_straps.h"

#include <math.h>
#include <stdbool.h>
#include <string.h>

enum { MAX_RINGS = 160, MAX_SIDES = 8, MAX_TRIANGLES = 2400, NEAR = 10, MAX_BOUND = 4096 };

typedef struct { uint16_t rings, sides, held, triangles; float radius, lift, wide; uint32_t loose, bound; } Shape;
typedef struct { uint16_t vertex, point; float along, share, place[3], normal[3]; } Bound;   /* (between which two points of the
    line and how far; how much it goes with the line, 0 with the bones; where from the line: out of the skin, across, along) */
typedef struct { float a[3], b[3], c[3], na[3], nb[3], nc[3], face[3], middle[3], reach; } Triangle;

static bool shape_of(const uint8_t *block, Shape *s)
{
    if (memcmp(block, "XSTRPL02", 8) == 0) {
        memcpy(s, block + 8, 24);
        s->bound = s->radius > 0 && s->radius <= MAX_BOUND ? (uint32_t)s->radius : 0u;
        return s->rings >= 9 && s->rings <= MAX_RINGS && s->sides == 1 && s->held > 0 && s->held < s->rings - 1 &&
               s->triangles > 0 && s->triangles <= MAX_TRIANGLES && s->bound > 0;
    }
    if (memcmp(block, "XSTRPL01", 8) != 0) return false;
    memcpy(s, block + 8, 24);
    s->bound = 0;
    if (!(s->wide > 0)) s->wide = s->radius;
    return s->rings >= 9 && s->rings <= MAX_RINGS && s->sides >= 3 && s->sides <= MAX_SIDES && s->held > 0 &&
           s->held < s->rings - 1 && s->triangles > 0 && s->triangles <= MAX_TRIANGLES;
}

size_t sc2_strap_size(const uint8_t *block)
{
    Shape s;
    if (!shape_of(block, &s)) return 0u;
    const size_t numbers = SC2_STRAP_HEADER + 2u * ((size_t)s.rings * s.sides + 3u * (size_t)s.triangles);
    return s.bound == 0u ? numbers : ((numbers + 3u) & ~(size_t)3u) + sizeof(Bound) * (size_t)s.bound;
}

static float dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void sub(const float *a, const float *b, float *o) { for (int i = 0; i < 3; ++i) o[i] = a[i] - b[i]; }
static void cross(const float *a, const float *b, float *o)
{
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}
static bool unit(float *v)
{
    const float n = sqrtf(dot(v, v));
    if (!(n > 1e-12f)) return false;
    for (int i = 0; i < 3; ++i) v[i] /= n;
    return true;
}

/* The nearest point of a triangle to p, as weights of its corners. */
static void nearest_on(const Triangle *t, const float *p, float *w)
{
    float ab[3], ac[3], ap[3], bp[3], cp[3];
    sub(t->b, t->a, ab); sub(t->c, t->a, ac); sub(p, t->a, ap);
    const float d1 = dot(ab, ap), d2 = dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) { w[0] = 1; w[1] = w[2] = 0; return; }
    sub(p, t->b, bp);
    const float d3 = dot(ab, bp), d4 = dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) { w[1] = 1; w[0] = w[2] = 0; return; }
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) { w[1] = d1 / (d1 - d3); w[0] = 1 - w[1]; w[2] = 0; return; }
    sub(p, t->c, cp);
    const float d5 = dot(ab, cp), d6 = dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) { w[2] = 1; w[0] = w[1] = 0; return; }
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) { w[2] = d2 / (d2 - d6); w[0] = 1 - w[2]; w[1] = 0; return; }
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) {
        w[2] = (d4 - d3) / ((d4 - d3) + (d5 - d6)); w[1] = 1 - w[2]; w[0] = 0; return;
    }
    const float k = 1.0f / (va + vb + vc);
    w[1] = vb * k; w[2] = vc * k; w[0] = 1 - w[1] - w[2];
}

typedef struct { uint16_t at[NEAR]; int count; } Close;

/* way: which way was out of the skin where this point of the strap started, or NULL. Only skin that faces that way counts: the taut line cuts
   through the neck, and the skin nearest to a point in there may be the throat, so half of a halter came out on the wrong side of it. */
static void find_close(const Triangle *t, int n, const float *p, const float *way, Close *c)
{
    float far[NEAR];
    c->count = 0;
    for (int i = 0; i < n; ++i) {
        float d[3];
        if (way != NULL && way[0] * (t[i].na[0] + t[i].nb[0] + t[i].nc[0]) + way[1] * (t[i].na[1] + t[i].nb[1] + t[i].nc[1]) +
                           way[2] * (t[i].na[2] + t[i].nb[2] + t[i].nc[2]) < 1.5f) continue;   /* (three normals: within 60 degrees) */
        sub(p, t[i].middle, d);
        const float r = sqrtf(dot(d, d)) - t[i].reach;
        if (c->count == NEAR && r >= far[NEAR - 1]) continue;
        int k = c->count < NEAR ? c->count++ : NEAR - 1;
        for (; k > 0 && far[k - 1] > r; --k) { far[k] = far[k - 1]; c->at[k] = c->at[k - 1]; }
        far[k] = r; c->at[k] = (uint16_t)i;
    }
}

/* How far p is over the skin (below 0: inside), and which way is out there. */
static float height(const Triangle *t, const Close *c, const float *p, float *out)
{
    float best = 1e30f, over = 0.0f;
    for (int i = 0; i < c->count; ++i) {
        const Triangle *q = &t[c->at[i]];
        float w[3], at[3], d[3], n[3];
        nearest_on(q, p, w);
        for (int k = 0; k < 3; ++k) {
            at[k] = w[0] * q->a[k] + w[1] * q->b[k] + w[2] * q->c[k];
            n[k] = w[0] * q->na[k] + w[1] * q->nb[k] + w[2] * q->nc[k];
        }
        sub(p, at, d);
        const float dd = dot(d, d);
        if (dd >= best || !unit(n)) continue;
        best = dd;
        over = dot(d, n) >= 0 ? sqrtf(dd) : -sqrtf(dd);
        memcpy(out, n, 12);
    }
    return over;
}

/* The suit's own strap laid along the line: up, across and along at each of its points. */
static void lay(const uint8_t *block, const Shape *s, const float (*p)[3], const float (*frame)[3][3], const float (*edge)[2], uint8_t *vertices, uint32_t count)
{
    const uint8_t *const bound = block + ((SC2_STRAP_HEADER + 2u * (s->rings + 3u * (size_t)s->triangles) + 3u) & ~(size_t)3u);
    for (uint32_t i = 0; i < s->bound; ++i) {
        Bound b;
        float q[8], at[3], n[3] = {0, 0, 0};
        memcpy(&b, bound + sizeof b * i, sizeof b);
        if (b.vertex >= count || b.point >= s->rings - 1) continue;
        memcpy(q, vertices + 32u * b.vertex, sizeof q);
        for (int k = 0; k < 3; ++k) at[k] = p[b.point][k] + b.along * (p[b.point + 1][k] - p[b.point][k]);
        for (int e = 0; e < 2; ++e) {
            const float w = e ? b.along : 1 - b.along;
            const float across = fminf(1.0f, fmaxf(0.0f, 0.5f + 0.5f * b.place[1] / s->wide));
            const float raise = edge[b.point + e][0] + across * (edge[b.point + e][1] - edge[b.point + e][0]);
            for (int k = 0; k < 3; ++k) at[k] += w * raise * frame[b.point + e][0][k];
            for (int a = 0; a < 3; ++a) for (int k = 0; k < 3; ++k) {
                at[k] += w * b.place[a] * frame[b.point + e][a][k];
                n[k] += w * b.normal[a] * frame[b.point + e][a][k];
            }
        }
        for (int k = 0; k < 3; ++k) {
            q[k] += b.share * (at[k] - q[k]);
            q[4 + k] += b.share * (n[k] - q[4 + k]);
        }
        if (unit(q + 4)) memcpy(vertices + 32u * b.vertex, q, sizeof q);
    }
}

static void keep_out(const Triangle *t, const Close *c, float *p, float lift, bool onto)
{
    float n[3] = {0, 0, 0};
    const float h = height(t, c, p, n);
    if (h < lift || onto) for (int k = 0; k < 3; ++k) p[k] += (lift - h) * n[k];
}

/* Pulled taut a strap moves 2-3 cm from where the bones put it. One that goes further has slipped round the neck. */
static void stay_near(const float *start, float *p)
{
    enum { FAR_MM = 45 };
    float d[3];
    sub(p, start, d);
    const float r = sqrtf(dot(d, d)), most = FAR_MM * 0.001f;
    if (r > most) for (int k = 0; k < 3; ++k) p[k] = start[k] + d[k] * most / r;
}

static bool triangle_of(Triangle *q, const uint8_t *vertices, const uint16_t *e)
{
    memcpy(q->a, vertices + 32u * e[0], 12); memcpy(q->na, vertices + 32u * e[0] + 16, 12);
    memcpy(q->b, vertices + 32u * e[1], 12); memcpy(q->nb, vertices + 32u * e[1] + 16, 12);
    memcpy(q->c, vertices + 32u * e[2], 12); memcpy(q->nc, vertices + 32u * e[2] + 16, 12);
    q->reach = 0;
    for (int k = 0; k < 3; ++k) q->middle[k] = (q->a[k] + q->b[k] + q->c[k]) / 3.0f;
    const float *const corner[3] = {q->a, q->b, q->c};
    for (int k = 0; k < 3; ++k) {
        float d[3];
        sub(corner[k], q->middle, d);
        const float r = sqrtf(dot(d, d));
        if (r > q->reach) q->reach = r;
    }
    return isfinite(q->reach + q->middle[0] + q->middle[1] + q->middle[2]);
}

/* Two skins overlap round some necks (her own and the new body's), and slide over each other as she turns her head: the strap lay on
   the inner one, 3-5 mm under the outer. Only skin close above and nearly
   parallel counts: a raised shoulder's fold does not (that lifted straps 38 mm into the air). How far p has to go along out to lie on the outermost within reach. */
static float covered(const Triangle *t, int n, const float *p, const float *out, float lift)
{
    const float reach = 0.006f, spare = 0.0005f;   /* (spare: a strap that already lies well enough is left alone) */
    float most = 0.0f;
    for (int i = 0; i < n; ++i) {
        float d[3], e1[3], e2[3], h[3], q[3];
        sub(p, t[i].middle, d);
        const float r = t[i].reach + reach;
        if (dot(d, d) > r * r) continue;
        if (out[0] * (t[i].na[0] + t[i].nb[0] + t[i].nc[0]) + out[1] * (t[i].na[1] + t[i].nb[1] + t[i].nc[1]) +
            out[2] * (t[i].na[2] + t[i].nb[2] + t[i].nc[2]) < 2.7f) continue;   /* (three normals: within 26 degrees) */
        sub(t[i].b, t[i].a, e1); sub(t[i].c, t[i].a, e2);
        cross(out, e2, h);
        const float det = dot(e1, h);
        if (fabsf(det) < 1e-12f) continue;
        sub(p, t[i].a, d);
        const float u = dot(d, h) / det;
        cross(d, e1, q);
        const float v = dot(out, q) / det, far = dot(e2, q) / det;
        if (u < 0 || v < 0 || u + v > 1 || far > reach) continue;
        most = fmaxf(most, far + lift - spare);
    }
    return most;
}

void sc2_strap_pull(const uint8_t *block, uint8_t *vertices, uint32_t count)
{
    static Triangle t[MAX_TRIANGLES];
    static Close close[MAX_RINGS];
    Shape s;
    if (!shape_of(block, &s)) return;
    const uint8_t *const rings = block + SC2_STRAP_HEADER, *const tris = rings + 2u * s.rings * s.sides;
    float p[MAX_RINGS][3], n[MAX_RINGS][3], m[MAX_RINGS][3];
    uint16_t v[MAX_RINGS][MAX_SIDES];
    for (int i = 0; i < s.rings; ++i) {
        memset(p[i], 0, 12);
        for (int k = 0; k < s.sides; ++k) {
            memcpy(&v[i][k], rings + 2u * (size_t)(i * s.sides + k), 2);
            if (v[i][k] >= count) return;
            float q[3];
            memcpy(q, vertices + 32u * v[i][k], 12);
            for (int a = 0; a < 3; ++a) p[i][a] += q[a] / s.sides;
        }
        if (!isfinite(p[i][0] + p[i][1] + p[i][2])) return;
    }
    int nt = 0;
    for (int i = 0; i < s.triangles; ++i) {
        uint16_t e[3];
        memcpy(e, tris + 6u * (size_t)i, 6);
        if (e[0] >= count || e[1] >= count || e[2] >= count) return;
        if (triangle_of(&t[nt], vertices, e)) ++nt;
    }
    if (nt == 0) return;

    /* Which way is out, for each ring, where the bones put it: near its own spot of the skin, so on its own side of the neck. */
    float way[MAX_RINGS][3], start[MAX_RINGS][3];
    memcpy(start, p, sizeof start);
    for (int i = 0; i < s.rings; ++i) {
        memset(way[i], 0, 12);
        find_close(t, nt, p[i], NULL, &close[i]);
        height(t, &close[i], p[i], way[i]);
    }
    find_close(t, nt, p[s.held], NULL, &close[s.held]);
    keep_out(t, &close[s.held], p[s.held], s.lift, true);
    /* Every fourth ring first, then every second, then all: a pull travels the whole cord in few rounds. */
    static const int rounds[3] = {72, 28, 14};
    const int last = s.rings - 1;
    /* Where the bones carry the held ring aside, the cord would bend at it: a loose one is then pulled again with that
       ring let go, and slides to where the pull is even. */
    for (int pass = 0; pass < (s.loose != 0u ? 2 : 1); ++pass) {
        const int held = pass == 0 ? s.held : -1;
        for (int level = 0, step = 4; step > 0; ++level, step /= 2) {
            if (level > 0)
                for (int i = step; i < last; i += 2 * step)
                    if (i != held) for (int k = 0; k < 3; ++k) p[i][k] = 0.5f * (p[i - step][k] + p[i + step][k]);
            for (int r = 0; r < rounds[level]; ++r) {
                if (r % 12 == 0)
                    for (int i = step; i < last; i += step) find_close(t, nt, p[i], way[i], &close[i]);
                for (int i = step; i < last; i += step) {
                    if (i == held) continue;
                    for (int k = 0; k < 3; ++k) p[i][k] = 0.5f * (p[i - step][k] + p[i + step][k]);
                    keep_out(t, &close[i], p[i], s.lift, false);
                    stay_near(start[i], p[i]);
                }
            }
        }
    }

    /* The cord round that line, its flat of the skin's own slope. */
    for (int i = 0; i <= last; ++i) {
        if (i == 0 || i == last) find_close(t, nt, p[i], NULL, &close[i]);
        memset(n[i], 0, 12);
        height(t, &close[i], p[i], n[i]);
    }
    for (int r = 0; r < (s.bound != 0u ? 40 : 4); ++r) {   /* (a flat strap turns slowly, over some centimetres) */
        memcpy(m, n, sizeof m);
        for (int i = 1; i < last; ++i) for (int k = 0; k < 3; ++k) n[i][k] = 0.25f * (m[i - 1][k] + 2 * m[i][k] + m[i + 1][k]);
    }
    {
        float over[MAX_RINGS], want[MAX_RINGS], before[MAX_RINGS];
        for (int i = 0; i <= last; ++i) over[i] = i > 0 && i < last && unit(n[i]) ? covered(t, nt, p[i], n[i], s.lift) : 0.0f;
        memcpy(want, over, sizeof over);
        for (int r = 0; r < 16; ++r) {
            memcpy(before, over, sizeof over);
            for (int i = 1; i < last; ++i) over[i] = fmaxf(want[i], 0.25f * (before[i - 1] + 2 * before[i] + before[i + 1]));
        }
        for (int i = 1; i < last; ++i) for (int k = 0; k < 3; ++k) p[i][k] += over[i] * n[i][k];
    }
    static float frame[MAX_RINGS][3][3];
    for (int i = 0; i <= last; ++i) {
        float along[3], up[3], side[3];
        if (i > 0) memcpy(frame[i], frame[i - 1], sizeof frame[i]);
        sub(p[i < last ? i + 1 : last], p[i > 0 ? i - 1 : 0], along);
        if (!unit(along)) continue;
        const float d = dot(n[i], along);
        for (int k = 0; k < 3; ++k) up[k] = n[i][k] - d * along[k];
        if (!unit(up)) continue;
        cross(along, up, side);
        memcpy(frame[i][0], up, 12); memcpy(frame[i][1], side, 12); memcpy(frame[i][2], along, 12);
        if (s.bound != 0u) continue;
        for (int k = 0; k < s.sides; ++k) {
            const float a = 6.2831853f * (float)k / s.sides, c = cosf(a), z = sinf(a);
            float q[8];
            memcpy(q, vertices + 32u * v[i][k], sizeof q);
            for (int j = 0; j < 3; ++j) {
                q[j] = p[i][j] + s.radius * c * up[j] + s.wide * z * side[j];
                q[4 + j] = s.wide * c * up[j] + s.radius * z * side[j];
            }
            unit(q + 4);
            memcpy(vertices + 32u * v[i][k], q, sizeof q);
        }
    }
    if (s.bound == 0u) return;
    /* Each edge of the strap is kept off the skin by itself, or one goes under where the body slopes away from the line. */
    float edge[MAX_RINGS][2], was[MAX_RINGS][2], need[MAX_RINGS][2];
    memset(edge, 0, sizeof edge);
    for (int i = 1; i < last; ++i)
        for (int e = 0; e < 2; ++e) {
            float q[3], out[3] = {0, 0, 0};
            Close beside;
            for (int k = 0; k < 3; ++k) q[k] = p[i][k] + (e ? s.wide : -s.wide) * frame[i][1][k];
            find_close(t, nt, q, NULL, &beside);
            const float h = height(t, &beside, q, out), slope = dot(out, frame[i][0]);
            if (h < s.lift && h > -0.02f) edge[i][e] = fminf(0.006f, (s.lift - h) / fmaxf(slope, 0.5f));
        }
    memcpy(need, edge, sizeof need);
    for (int r = 0; r < 16; ++r) {
        memcpy(was, edge, sizeof was);
        for (int i = 1; i < last; ++i) for (int e = 0; e < 2; ++e)
            edge[i][e] = fmaxf(need[i][e], 0.25f * (was[i - 1][e] + 2 * was[i][e] + was[i + 1][e]));
    }
    lay(block, &s, (const float (*)[3])p, (const float (*)[3][3])frame, (const float (*)[2])edge, vertices, count);
}

/* Bones bend skin into steps where one hands over to the next (the top of a raised shoulder, the armpit). Here the
   posed skin is relaxed, which takes the steps out and the body's shape with them, and the shape is put back from what
   the same relaxing took from the body at rest, turned with the skin.

   The block: "XSMO" "OT01", u32 points, edges, triangles, vertices, rounds, 4 spare bytes; then
   points x {u32 vertex, u32 another point beside it, f32 share, f32 shape[3]}, edges x {u32 a, b, f32 pull},
   triangles x {u32 a, b, c}, vertices x {u32 vertex, u32 point, f32 normal[3]}. A point is one place on the skin,
   however many vertices meet there; one with no share only holds its neighbours, and one with
   a share below 0 stays where the bones put it and only has its light direction taken anew from the posed skin (the fold at the top of the thigh). */
enum { MAX_POINTS = 4096, MAX_EDGES = 12288, SMOOTH_HEADER = 32 };
typedef struct { uint32_t vertex, beside; float share, shape[3]; } Point;
typedef struct { uint32_t a, b; float pull; } Edge;
typedef struct { uint32_t vertex, point; float normal[3]; } Placed;
typedef struct { uint32_t points, edges, triangles, vertices, rounds; } Counts;

static bool counts_of(const uint8_t *block, Counts *c)
{
    if (memcmp(block, "XSMOOT01", 8) != 0) return false;
    memcpy(c, block + 8, sizeof *c);
    return c->points > 0 && c->points <= MAX_POINTS && c->edges > 0 && c->edges <= MAX_EDGES &&
           c->triangles <= 3u * MAX_POINTS && c->vertices <= 4u * MAX_POINTS && c->rounds <= 64u;
}

size_t sc2_smooth_size(const uint8_t *block)
{
    Counts c;
    return counts_of(block, &c) ? SMOOTH_HEADER + sizeof(Point) * (size_t)c.points + sizeof(Edge) * (size_t)c.edges +
                                      12u * (size_t)c.triangles + sizeof(Placed) * (size_t)c.vertices : 0u;
}

void sc2_smooth_skin(const uint8_t *block, uint8_t *vertices, uint32_t count)
{
    static float p[MAX_POINTS][3], sum[MAX_POINTS][3], pull[MAX_POINTS], n[MAX_POINTS][3], turn[MAX_POINTS][3][3];
    Counts c;
    if (!counts_of(block, &c)) return;
    const Point *const at = (const Point *)(const void *)(block + SMOOTH_HEADER);
    const Edge *const edge = (const Edge *)(const void *)(at + c.points);
    const uint32_t (*const tri)[3] = (const uint32_t (*)[3])(const void *)(edge + c.edges);
    const Placed *const placed = (const Placed *)(const void *)(tri + c.triangles);
    for (uint32_t i = 0; i < c.points; ++i) {
        if (at[i].vertex >= count || at[i].beside >= c.points) return;
        memcpy(p[i], vertices + 32u * at[i].vertex, 12);
        if (!isfinite(p[i][0] + p[i][1] + p[i][2])) return;
        pull[i] = 0;
    }
    for (uint32_t i = 0; i < c.edges; ++i) {
        if (edge[i].a >= c.points || edge[i].b >= c.points) return;
        pull[edge[i].a] += edge[i].pull;
        pull[edge[i].b] += edge[i].pull;
    }
    for (uint32_t r = 0; r < c.rounds; ++r) {
        memset(sum, 0, 12u * c.points);
        for (uint32_t i = 0; i < c.edges; ++i) {
            const Edge *const e = &edge[i];
            for (int k = 0; k < 3; ++k) { sum[e->a][k] += e->pull * p[e->b][k]; sum[e->b][k] += e->pull * p[e->a][k]; }
        }
        for (uint32_t i = 0; i < c.points; ++i)
            if (at[i].share > 0 && pull[i] > 0)
                for (int k = 0; k < 3; ++k) p[i][k] += 0.5f * at[i].share * (sum[i][k] / pull[i] - p[i][k]);
    }
    memset(n, 0, 12u * c.points);
    for (uint32_t i = 0; i < c.triangles; ++i) {
        float u[3], v[3], f[3];
        if (tri[i][0] >= c.points || tri[i][1] >= c.points || tri[i][2] >= c.points) return;
        sub(p[tri[i][1]], p[tri[i][0]], u); sub(p[tri[i][2]], p[tri[i][0]], v); cross(u, v, f);
        for (int k = 0; k < 3; ++k) for (int j = 0; j < 3; ++j) n[tri[i][k]][j] += f[j];
    }
    for (uint32_t i = 0; i < c.points; ++i) {
        float e[3];
        if (at[i].share == 0) continue;
        sub(p[at[i].beside], p[i], e);
        const bool sound = unit(n[i]);
        const float d = dot(e, n[i]);
        for (int k = 0; k < 3; ++k) e[k] -= d * n[i][k];
        if (!sound || !unit(e)) {
            if (at[i].share > 0) return;
            memset(turn[i], 0, sizeof turn[i]);   /* folded flat: this point keeps the light it has */
            continue;
        }
        memcpy(turn[i][0], e, 12); cross(n[i], e, turn[i][1]); memcpy(turn[i][2], n[i], 12);
    }
    for (uint32_t i = 0; i < c.vertices; ++i) {
        const Placed *const q = &placed[i];
        if (q->vertex >= count || q->point >= c.points || at[q->point].share == 0) continue;
        const float (*const t)[3] = (const float (*)[3])turn[q->point];
        const bool moves = at[q->point].share > 0;
        const float *const s = at[q->point].shape, w = moves ? fminf(1.0f, 4.0f * at[q->point].share) : fminf(1.0f, -at[q->point].share);
        if (!moves && dot(t[2], t[2]) < 0.5f) continue;
        float v[8], m[3];
        memcpy(v, vertices + 32u * q->vertex, sizeof v);
        for (int k = 0; k < 3; ++k) {
            if (moves) v[k] = p[q->point][k] + s[0] * t[0][k] + s[1] * t[1][k] + s[2] * t[2][k];
            m[k] = q->normal[0] * t[0][k] + q->normal[1] * t[1][k] + q->normal[2] * t[2][k];
            m[k] = w * m[k] + (1 - w) * v[4 + k];
        }
        if (unit(m)) memcpy(v + 4, m, 12);
        memcpy(vertices + 32u * q->vertex, v, sizeof v);
    }
}

/* Cloth lying on the skin goes with the very spot of the skin it lies on, at its own height over it: posed by bones of its own it
   creased where the smoothed skin no longer does, and went under it at the collarbone. A bow is all on one spot, so it keeps its shape.
   The block: "XSWRAP01", u32 vertices, 20 spare bytes; then a Wrapped for each: the skin triangle's corners (vertices of the model),
   where on it, how much the vertex goes with it, and its place and normal from there (along the first side, across, out). */
enum { WRAP_HEADER = 32, MAX_WRAPPED = 32768 };
typedef struct { uint32_t vertex; uint16_t corner[3], spare; float w[2], share, place[3], normal[3]; } Wrapped;

size_t sc2_wrap_size(const uint8_t *block)
{
    uint32_t n;
    if (memcmp(block, "XSWRAP01", 8) != 0) return 0u;
    memcpy(&n, block + 8, 4);
    return n > 0 && n <= MAX_WRAPPED ? WRAP_HEADER + sizeof(Wrapped) * (size_t)n : 0u;
}

void sc2_wrap_cloth(const uint8_t *block, uint8_t *vertices, uint32_t count)
{
    uint32_t bound;
    if (sc2_wrap_size(block) == 0u) return;
    memcpy(&bound, block + 8, 4);
    for (uint32_t i = 0; i < bound; ++i) {
        Wrapped b;
        float c[3][8], q[8], at[3], f[3][3], n[3] = {0, 0, 0};
        memcpy(&b, block + WRAP_HEADER + sizeof b * i, sizeof b);
        if (b.vertex >= count || b.corner[0] >= count || b.corner[1] >= count || b.corner[2] >= count) continue;
        for (int k = 0; k < 3; ++k) memcpy(c[k], vertices + 32u * b.corner[k], 32);
        const float w[3] = {1.0f - b.w[0] - b.w[1], b.w[0], b.w[1]};
        for (int k = 0; k < 3; ++k) {
            at[k] = w[0] * c[0][k] + w[1] * c[1][k] + w[2] * c[2][k];
            f[2][k] = w[0] * c[0][4 + k] + w[1] * c[1][4 + k] + w[2] * c[2][4 + k];
        }
        if (!isfinite(at[0] + at[1] + at[2]) || !unit(f[2])) continue;
        sub(c[1], c[0], f[0]);
        const float d = dot(f[0], f[2]);
        for (int k = 0; k < 3; ++k) f[0][k] -= d * f[2][k];
        if (!unit(f[0])) continue;
        cross(f[2], f[0], f[1]);
        for (int a = 0; a < 3; ++a) for (int k = 0; k < 3; ++k) { at[k] += b.place[a] * f[a][k]; n[k] += b.normal[a] * f[a][k]; }
        memcpy(q, vertices + 32u * b.vertex, sizeof q);
        for (int k = 0; k < 3; ++k) { q[k] += b.share * (at[k] - q[k]); q[4 + k] += b.share * (n[k] - q[4 + k]); }
        if (unit(q + 4)) memcpy(vertices + 32u * b.vertex, q, sizeof q);
    }
}

/* Chest size. The two swinging joints say where the chest is (each carries the points round its middle a little) and which
   joints are the trunk's there. How far a point moves then hangs on where it is alone, never on its own weights: skin and
   cloth in one place move alike, so what lay over the skin still does, at any size. Arms and hands that pass there, on
   other joints, stay; what hangs from the trunk on swinging joints of its own (a tie, hair) goes along.
   Sideways takes less of it than out and up. The straps are pulled tight after. */
static float ease(float x) { x = fminf(fmaxf(x, 0.0f), 1.0f); return x * x * (3.0f - 2.0f * x); }

void sc2_chest_resize(const uint8_t *influences, size_t influences_size, const uint32_t per[4], const int joints[2],
                      const uint8_t hangs[256], float size, uint8_t *vertices)
{
    enum { MOST = 65536 };
    static float share[MOST][2], trunk[MOST];
    static uint32_t first[MOST + 1];
    const uint32_t count = per[0] + per[1] + per[2] + per[3];
    const float behind = 0.06f, sideways = 0.6f, reach = 0.105f;
    float top[2] = {0.0f, 0.0f}, middle[2][3] = {{0}}, sum[2] = {0.0f, 0.0f}, out[3] = {0}, side[3], up[3], carries[256] = {0};
    if (count == 0u || count > MOST || !(size > 0.3f && size < 2.5f)) return;
    uint32_t v = 0u, many = 4u, at = 0u;
    for (uint32_t group = 0u; group < 4u; ++group)
        for (uint32_t i = 0u; i < per[group]; ++i, ++v) {
            const uint32_t n = group < 3u ? group + 1u : many;
            uint32_t joint = 0u;
            share[v][0] = share[v][1] = 0.0f;
            first[v] = at;
            for (uint32_t k = 0u; k < n; ++k, ++at) {
                float weight;
                if (((size_t)at + 1u) * 32u > influences_size) return;
                memcpy(&weight, influences + 32u * (size_t)at + 12u, 4u);
                memcpy(&joint, influences + 32u * (size_t)at + 28u, 4u);
                for (int s = 0; s < 2; ++s)
                    if ((int)(joint & 0xffu) == joints[s]) share[v][s] += weight;
            }
            if (group == 3u) many = n + (joint >> 8);   /* (a point's last one says how many more the next point has) */
            if (many > 16u) many = 16u;
            for (int s = 0; s < 2; ++s) top[s] = fmaxf(top[s], share[v][s]);
        }
    first[count] = at;
    if (!(top[0] > 0.02f && top[1] > 0.02f)) return;
    for (v = 0u; v < count; ++v) {
        const float *const p = (const float *)(const void *)(vertices + 32u * v);
        for (int s = 0; s < 2; ++s) {
            const float w = fminf(share[v][s] / (0.85f * top[s]), 1.0f);
            sum[s] += w;
            for (int c = 0; c < 3; ++c) { middle[s][c] += w * p[c]; out[c] += w * p[4 + c]; }
            if (w > 0.6f)
                for (uint32_t k = first[v]; k < first[v + 1u]; ++k) {
                    float weight;
                    memcpy(&weight, influences + 32u * (size_t)k + 12u, 4u);
                    carries[influences[32u * (size_t)k + 28u]] += weight;
                }
        }
    }
    if (!(sum[0] > 10.0f && sum[1] > 10.0f)) return;
    float all = 0.0f;
    for (int j = 0; j < 256; ++j) all += carries[j];
    bool trunks[256];
    for (int j = 0; j < 256; ++j) {
        int root = j;
        for (int step = 0; step < 16 && hangs[root] != 0xffu; ++step) root = hangs[root];
        trunks[j] = carries[j] > 0.02f * all || j == joints[0] || j == joints[1] || (root != j && carries[root] > 0.02f * all);
    }
    for (v = 0u; v < count; ++v) {
        float part = 0.0f;
        for (uint32_t k = first[v]; k < first[v + 1u]; ++k) {
            float weight;
            memcpy(&weight, influences + 32u * (size_t)k + 12u, 4u);
            if (trunks[influences[32u * (size_t)k + 28u]]) part += weight;
        }
        trunk[v] = ease((part - 0.25f) / 0.5f);
    }
    for (int s = 0; s < 2; ++s) for (int c = 0; c < 3; ++c) middle[s][c] /= sum[s];
    float l = 0.0f, along = 0.0f;
    for (int c = 0; c < 3; ++c) l += out[c] * out[c];
    if (!(l > 1e-12f)) return;
    for (int c = 0; c < 3; ++c) { out[c] /= sqrtf(l); side[c] = middle[0][c] - middle[1][c]; along += side[c] * out[c]; }
    l = 0.0f;
    for (int c = 0; c < 3; ++c) { side[c] -= along * out[c]; l += side[c] * side[c]; }
    if (!(l > 1e-8f)) return;
    for (int c = 0; c < 3; ++c) side[c] /= sqrtf(l);
    for (int c = 0; c < 3; ++c) up[c] = out[(c + 1) % 3] * side[(c + 2) % 3] - out[(c + 2) % 3] * side[(c + 1) % 3];
    for (v = 0u; v < count; ++v) {
        if (trunk[v] <= 0.0f) continue;
        float *const p = (float *)(void *)(vertices + 32u * v);
        float move[3] = {0.0f, 0.0f, 0.0f};
        for (int s = 0; s < 2; ++s) {
            float o = behind, a = 0.0f, u = 0.0f;
            for (int c = 0; c < 3; ++c) {
                const float d = p[c] - middle[s][c];
                o += d * out[c]; a += d * side[c]; u += d * up[c];
            }
            const float far = 1.0f - (a * a + u * u) / (reach * reach);
            if (far <= 0.0f || o <= 0.0f) continue;
            const float k = trunk[v] * far * far * ease(o / 0.04f) * (size - 1.0f);
            for (int c = 0; c < 3; ++c) move[c] += k * (o * out[c] + sideways * a * side[c] + u * up[c]);
        }
        for (int c = 0; c < 3; ++c) p[c] += move[c];
    }
}

/* A fringe. DOAXBV hangs its tassels on damped chains, and so are they here: each link keeps going as it went, falls, is
   carried part of the way with the body (a chest moves far less than hips: carried all the way they would hardly swing),
   is kept at its length from the strand's root, and is put back out of the skin.

   The block: "XSTASL01", u16 strands, points a strand, skin triangles, 0, u32 bound, f32 lift, 8 spare bytes; u16 vertex of
   each point (in no triangle: the bones place it as if the strand hung stiff), u16 triangles x 3, filled up to 4 bytes; then
   bound x {u16 vertex, u16 strand, f32 how far down it, in points}. */
enum { STRANDS = 48, POINTS = 8, FRINGES = 4 };
typedef struct { uint16_t strands, points, triangles, zero; uint32_t bound; float lift; } Fringe;
typedef struct { uint16_t vertex, strand; float down; } Hung;
static struct { uint32_t key, tick, used; bool started; float now[STRANDS][POINTS][3], was[STRANDS][POINTS][3]; } fringes[FRINGES];

/* A skirt, "XSTASL02": the same, but the strands are evenly round it from waist to hem and each vertex lies between two of
   them: bound x {u16 vertex, u16 strand, f32 how far down, f32 how far over to the next strand}. "zero" is 1. Its triangles, if any,
   are the two thighs it stays outside of: {hip, knee, 0}, vertices in no triangle; how thick they are there in the spare bytes. */
typedef struct { uint16_t vertex, strand; float down, across; } Fold;

static size_t bound_size(const Fringe *f) { return f->zero != 0u ? sizeof(Fold) : sizeof(Hung); }

static bool fringe_of(const uint8_t *block, Fringe *f)
{
    const bool skirt = memcmp(block, "XSTASL02", 8) == 0;
    if (!skirt && memcmp(block, "XSTASL01", 8) != 0) return false;
    memcpy(f, block + 8, sizeof *f);
    f->zero = skirt ? 1u : 0u;
    return f->strands > (skirt ? 5 : 0) && f->strands <= STRANDS && f->points >= 3 && f->points <= POINTS && f->triangles <= MAX_TRIANGLES &&
           f->bound <= 20000u && f->lift >= 0.0f && f->lift < 0.05f;
}

size_t sc2_tassel_size(const uint8_t *block)
{
    Fringe f;
    if (!fringe_of(block, &f)) return 0u;
    return ((SC2_STRAP_HEADER + 2u * ((size_t)f.strands * f.points + 3u * (size_t)f.triangles) + 3u) & ~(size_t)3u) + bound_size(&f) * f.bound;
}

/* One frame of a skirt. The bones already lay it clear of the legs, so that is as far in as it goes; from there it swings out
   and round: every point keeps going as it went, falls, is drawn a little back to where the bones have it, moves along with its
   neighbours round the skirt (it is one cloth), and stays at its length down the strand. */
typedef struct { int count; float end[2][2][3], thick[2]; } Legs;

/* Out of a thigh the way the skirt faces there: straight out of it would push the cloth of the front through to the back. */
static void clear_of(const Legs *l, float *p, float *was, const float *out)
{
    for (int i = 0; i < l->count; ++i) {
        float ab[3], q[3], d[3];
        sub(l->end[i][1], l->end[i][0], ab);
        sub(p, l->end[i][0], q);
        const float length = dot(ab, ab);
        if (!(length > 1e-6f)) continue;
        const float t = fminf(fmaxf(dot(q, ab) / length, 0.0f), 1.05f), thick = l->thick[0] + t * (l->thick[1] - l->thick[0]);
        for (int c = 0; c < 3; ++c) q[c] -= t * ab[c];
        const float far = dot(q, q), slope = dot(out, ab) / length;
        if (far >= thick * thick) continue;
        for (int c = 0; c < 3; ++c) d[c] = out[c] - slope * ab[c];
        if (!unit(d)) continue;
        const float on = dot(q, d), step = sqrtf(on * on + thick * thick - far) - on;
        for (int c = 0; c < 3; ++c) p[c] += step * d[c];
        float into = 0.0f;
        for (int c = 0; c < 3; ++c) into += (p[c] - was[c]) * d[c];
        for (int c = 0; c < 3; ++c) was[c] += into * d[c];   /* (it is carried, not thrown) */
    }
}

static void swing_skirt(const Fringe *f, const Legs *legs, float (*now)[POINTS][3], float (*was)[POINTS][3], float (*hung)[POINTS][3])
{
    const float carried = 0.45f, keeps = 0.9f, back = 0.05f, fall = 9.8f / 3600.0f, most = 0.7f;
    const int n = f->strands;
    float moved[STRANDS][3], off[STRANDS][3], down[STRANDS] = {0};
    for (int i = 0; i < n; ++i) {
        sub(hung[i][0], now[i][0], moved[i]);
        memcpy(was[i][0], now[i][0], 12);
        memcpy(now[i][0], hung[i][0], 12);
    }
    for (int k = 1; k < f->points; ++k) {
        float middle[3] = {0, 0, 0};
        for (int i = 0; i < n; ++i) {
            for (int c = 0; c < 3; ++c) {
                const float at = now[i][k][c] + carried * moved[i][c], went = now[i][k][c] - was[i][k][c];
                middle[c] += hung[i][k][c] / (float)n;
                was[i][k][c] = at;
                off[i][c] = at + keeps * went - (c == 1 ? fall : 0.0f) - hung[i][k][c];
                off[i][c] *= 1.0f - back;
            }
        }
        for (int i = 0; i < n; ++i) {
            const float *const a = off[(i + n - 1) % n], *const b = off[(i + 1) % n], *const above = now[i][k - 1];
            float link[3], d[3], out[3], next[3], o[3];
            sub(hung[i][k], hung[i][k - 1], link);
            const float length = sqrtf(dot(link, link));
            down[i] += length;
            for (int c = 0; c < 3; ++c) next[c] = hung[i][k][c] + 0.5f * off[i][c] + 0.25f * (a[c] + b[c]);
            sub(hung[i][k], middle, out);
            if (unit(link)) {
                const float along = dot(out, link);
                for (int c = 0; c < 3; ++c) out[c] -= along * link[c];
            }
            if (!unit(out)) memset(out, 0, 12);
            for (int turn = 0; turn < 2; ++turn) {   /* (its length, then not into the legs, then its length again) */
                sub(next, above, d);
                if (!unit(d)) memcpy(d, link, 12);
                for (int c = 0; c < 3; ++c) next[c] = above[c] + length * d[c];
                sub(next, hung[i][k], o);
                const float in = dot(o, out);
                if (in < 0.0f) {
                    for (int c = 0; c < 3; ++c) { next[c] -= in * out[c]; o[c] -= in * out[c]; }
                    float into = 0.0f;
                    for (int c = 0; c < 3; ++c) into += (next[c] - was[i][k][c]) * out[c];
                    if (into < 0.0f) for (int c = 0; c < 3; ++c) was[i][k][c] += into * out[c];
                }
                const float far = sqrtf(dot(o, o));
                if (far > most * down[i]) for (int c = 0; c < 3; ++c) next[c] = hung[i][k][c] + o[c] * most * down[i] / far;
                clear_of(legs, next, was[i][k], out);
            }
            memcpy(now[i][k], next, 12);
        }
    }
}

/* Where a point beside a strand goes with it: turned the shortest way from how the strand hung to how it is. */
static bool carry(float (*hung)[3], float (*now)[3], int points, float down, const float *q, float *out)
{
    float from[3], to[3], axis[3], off[3];
    int k = (int)down;
    if (k > points - 2) k = points - 2;
    const float along = down - (float)k;
    const int k0 = along < 0.5f && k > 0 ? k - 1 : k, k1 = along >= 0.5f && k < points - 2 ? k + 2 : k + 1;
    sub(hung[k1], hung[k0], from);
    sub(now[k1], now[k0], to);
    if (!unit(from) || !unit(to)) return false;
    cross(from, to, axis);
    const float s = 1.0f / fmaxf(1.0f + dot(from, to), 0.05f);
    for (int a = 0; a < 3; ++a) off[a] = q[a] - (hung[k][a] + along * (hung[k + 1][a] - hung[k][a]));
    const float *const in[2] = {off, q + 4};
    for (int j = 0; j < 2; ++j) {
        float x[3], y[3];
        cross(axis, in[j], x);
        cross(axis, x, y);
        for (int a = 0; a < 3; ++a) out[4 * j + a] = in[j][a] + x[a] + s * y[a];
    }
    for (int a = 0; a < 3; ++a) out[a] += now[k][a] + along * (now[k + 1][a] - now[k][a]);
    return true;
}

void sc2_tassel_swing(const uint8_t *block, uint8_t *vertices, uint32_t count, uint32_t key, uint32_t tick)
{
    static Triangle t[MAX_TRIANGLES];
    static uint32_t uses;
    static float hung[STRANDS][POINTS][3];
    const float carried = 0.4f, keeps = 0.92f, stiff = 0.3f, fall = 9.8f / 3600.0f;
    Fringe f;
    if (!fringe_of(block, &f)) return;
    const uint8_t *const lines = block + SC2_STRAP_HEADER, *const tris = lines + 2u * (size_t)f.strands * f.points;
    const uint8_t *const bound = block + sc2_tassel_size(block) - bound_size(&f) * f.bound;
    for (int i = 0; i < f.strands; ++i)
        for (int k = 0; k < f.points; ++k) {
            uint16_t v;
            memcpy(&v, lines + 2u * (size_t)(i * f.points + k), 2);
            if (v >= count) return;
            memcpy(hung[i][k], vertices + 32u * v, 12);
            if (!isfinite(hung[i][k][0] + hung[i][k][1] + hung[i][k][2])) return;
        }
    int own = 0;
    for (int i = 0; i < FRINGES; ++i) {
        if (fringes[i].key == key && fringes[i].used != 0u) { own = i; break; }
        if (fringes[i].used < fringes[own].used) own = i;
    }
    if (fringes[own].key != key) { fringes[own].key = key; fringes[own].started = false; }
    fringes[own].used = ++uses;
    float jump = 0.0f;
    if (fringes[own].started)
        for (int i = 0; i < f.strands; ++i) {
            float d[3];
            sub(hung[i][0], fringes[own].now[i][0], d);
            jump = fmaxf(jump, dot(d, d));
        }
    if (!fringes[own].started || jump > 0.25f * 0.25f) {
        memcpy(fringes[own].now, hung, sizeof hung);
        memcpy(fringes[own].was, hung, sizeof hung);
        fringes[own].started = true;
    } else if (fringes[own].tick != tick && f.zero != 0u) {
        Legs legs = {0};
        memcpy(legs.thick, block + 24, sizeof legs.thick);
        for (int i = 0; i < f.triangles && i < 2; ++i) {
            uint16_t e[3];
            memcpy(e, tris + 6u * (size_t)i, 6);
            if (e[0] >= count || e[1] >= count) return;
            memcpy(legs.end[i][0], vertices + 32u * e[0], 12);
            memcpy(legs.end[i][1], vertices + 32u * e[1], 12);
            legs.count = i + 1;
        }
        swing_skirt(&f, &legs, fringes[own].now, fringes[own].was, hung);
    } else if (fringes[own].tick != tick) {
        int nt = 0;
        for (int i = 0; i < f.triangles; ++i) {
            uint16_t e[3];
            memcpy(e, tris + 6u * (size_t)i, 6);
            if (e[0] >= count || e[1] >= count || e[2] >= count) return;
            if (triangle_of(&t[nt], vertices, e)) ++nt;
        }
        for (int i = 0; i < f.strands; ++i) {
            float (*const p)[3] = fringes[own].now[i], (*const w)[3] = fringes[own].was[i], moved[3];
            sub(hung[i][0], p[0], moved);
            memcpy(w[0], p[0], 12);
            memcpy(p[0], hung[i][0], 12);
            for (int k = 1; k < f.points; ++k) {
                Close close;
                float link[3], d[3], n[3] = {0, 0, 0}, next[3];
                sub(hung[i][k], hung[i][k - 1], link);
                const float length = sqrtf(dot(link, link));
                for (int c = 0; c < 3; ++c) {
                    next[c] = p[k][c] + keeps * (p[k][c] - w[k][c]) + carried * moved[c];
                    w[k][c] = p[k][c] + carried * moved[c];
                }
                next[1] -= fall;
                find_close(t, nt, next, NULL, &close);
                for (int turn = 0; turn < 2; ++turn) {
                    sub(next, p[k - 1], d);
                    if (!unit(d)) { d[0] = d[2] = 0.0f; d[1] = -1.0f; }
                    if (k > 1 && turn == 0) {   /* (a cord doesn't fold: a link leans to where the one above it goes) */
                        float above[3];
                        sub(p[k - 1], p[k - 2], above);
                        if (unit(above)) for (int c = 0; c < 3; ++c) d[c] += stiff * above[c];
                        if (!unit(d)) memcpy(d, above, sizeof d);
                    }
                    for (int c = 0; c < 3; ++c) next[c] = p[k - 1][c] + length * d[c];
                    if (nt == 0 || turn != 0) break;
                    const float h = height(t, &close, next, n);
                    if (h >= f.lift || h < -0.06f) break;
                    for (int c = 0; c < 3; ++c) next[c] += (f.lift - h) * n[c];
                    /* (what it had of going into the skin is gone) */
                    float into = 0.0f;
                    for (int c = 0; c < 3; ++c) into += (next[c] - w[k][c]) * n[c];
                    if (into < 0.0f) for (int c = 0; c < 3; ++c) w[k][c] += into * n[c];
                }
                memcpy(p[k], next, 12);
            }
        }
    }
    fringes[own].tick = tick;
    float (*const now)[POINTS][3] = fringes[own].now;
    for (uint32_t i = 0; i < f.bound; ++i) {
        Fold b = {0, 0, 0, 0};
        memcpy(&b, bound + bound_size(&f) * i, bound_size(&f));
        if (b.vertex >= count || b.strand >= f.strands || !(b.down >= 0.0f)) continue;
        float q[8], out[8], other[8];
        memcpy(q, vertices + 32u * b.vertex, sizeof q);
        memcpy(out, q, sizeof out);
        if (!carry(hung[b.strand], now[b.strand], f.points, b.down, q, out)) continue;
        if (b.across > 0.0f) {
            const int next = (b.strand + 1) % f.strands;
            memcpy(other, q, sizeof other);
            if (!carry(hung[next], now[next], f.points, b.down, q, other)) continue;
            for (int a = 0; a < 7; ++a) if (a != 3) out[a] += b.across * (other[a] - out[a]);
        }
        if (isfinite(out[0] + out[1] + out[2]) && unit(out + 4)) memcpy(vertices + 32u * b.vertex, out, sizeof out);
    }
}
