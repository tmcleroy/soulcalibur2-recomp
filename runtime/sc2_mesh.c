/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Polygon smoothing (sc2_mesh.h). A new point stands on the middle of an edge and is moved by the edge's two ends alone,
   by the direction the skin has at each end's place (from the posed triangles there: the points' own normals follow the
   bones and not the bent shape, and left the old corners standing), the same for all points at the place, so triangles that meet stay closed whichever draw they are
   in. Ends whose points' normals part (a plate's rim) keep their edges straight. */
#include "sc2_mesh.h"

#include "kernel_abi.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { MODELS = 32, PLANS = 512, POINT = 32, OF_LATE = 64, DRAWS = 256 };
#define BOW 0.5f      /* how far toward the ends' tangent planes: half is a circle's arc */
#define MOST 0.15f    /* of the edge's length, the farthest a point is moved */
#define NEAR 0.014f   /* closer than this (about 14 mm) two sheets lie on each other */
enum { UNDER = 1, OVER = 2 };
#define AGREE 0.5f    /* the cosine past which the triangles' direction is not believed over the points' own */
#define CREASE 0.6f   /* the cosine past which normals at one place part */

typedef struct {
    uint32_t model, count, signature, buffers[2];
    unsigned at;            /* the posing it was seen at last */
    uint32_t *place;        /* each point's first at the same place */
    float (*normal)[3];     /* by place: the normal shared, 0 where they part */
    unsigned normals_at;
    uint32_t normals_of;    /* the buffer the normals are of */
    uint32_t (*triangles)[3];                   /* by place, those of the draws seen so far */
    uint8_t *layer;         /* by place: UNDER another sheet, OVER one */
    uint32_t layered;       /* how many triangles that was found with */
    uint32_t gathered, room, draws_seen;
    uint32_t *known, known_size;                /* a table of those triangles, by their places */
    uint64_t draws[DRAWS];                      /* the last draws they came from */
} Model;
typedef struct Plan {
    uint64_t key;
    struct Plan *finer;     /* this one's triangles divided once more; its points follow these */
    uint32_t added, index_count, count;
    uint16_t (*edges)[2], *indices;
    uint16_t *points;       /* the draw's points its triangles use, `count` of them: few of those it spans */
    unsigned used;
} Plan;

int sc2_mesh_smooth;
static Model models[MODELS];
static Plan plans[PLANS];
static unsigned posings, uses;

void sc2_mesh_posed(uint32_t model, uint32_t count, const uint32_t buffers[2], uint32_t signature)
{
    ++posings;
    if (count == 0u || count > 65535u || buffers[0] == 0u) return;
    Model *m = NULL, *oldest = &models[0];
    for (unsigned i = 0u; i < MODELS && m == NULL; ++i) {
        if (models[i].model == model) m = &models[i];
        if (posings - models[i].at > posings - oldest->at || models[i].model == 0u) oldest = &models[i];
    }
    if (m == NULL) m = oldest;
    const uint32_t a = buffers[0] & 0x03ffffffu, b = buffers[1] & 0x03ffffffu;
    if (m->model != model || m->count != count || m->signature != signature || m->buffers[0] != a || m->buffers[1] != b) {
        free(m->place);
        free(m->normal);
        free(m->triangles);
        free(m->layer);
        free(m->known);
        memset(m, 0, sizeof *m);
        m->model = model;
        m->count = count;
        m->signature = signature;
        m->buffers[0] = a;
        m->buffers[1] = b;
    }
    m->at = posings;
}

static Model *model_at(uint32_t address)
{
    address &= 0x03ffffffu;
    for (unsigned i = 0u; i < MODELS; ++i) {
        Model *const m = &models[i];
        if (m->model == 0u || posings - m->at >= OF_LATE) continue;
        for (unsigned b = 0u; b < 2u; ++b)
            if (m->buffers[b] != 0u && address - m->buffers[b] < m->count * POINT) return m;
    }
    return NULL;
}
bool sc2_mesh_points(uint32_t address) { return model_at(address) != NULL; }

static uint32_t mix(uint32_t h) { h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; return h ^ h >> 16; }

/* The points at one place, found by the places themselves the first time a model is drawn */
static bool find_places(Model *m, const uint8_t *points)
{
    uint32_t size = 1u;
    while (size < m->count * 2u) size *= 2u;
    uint32_t *const table = calloc(size, sizeof *table);
    m->place = malloc(m->count * sizeof *m->place);
    m->normal = malloc(m->count * sizeof *m->normal);
    if (table == NULL || m->place == NULL || m->normal == NULL) {
        free(table);
        free(m->place);
        free(m->normal);
        m->place = NULL;
        m->normal = NULL;
        return false;
    }
    for (uint32_t i = 0u; i < m->count; ++i) {
        uint32_t p[3];
        memcpy(p, points + (size_t)i * POINT, sizeof p);
        uint32_t h = mix(p[0] ^ mix(p[1] ^ mix(p[2]))) & (size - 1u);
        while (table[h] != 0u && memcmp(points + (size_t)(table[h] - 1u) * POINT, p, sizeof p) != 0) h = (h + 1u) & (size - 1u);
        if (table[h] == 0u) table[h] = i + 1u;
        m->place[i] = table[h] - 1u;
    }
    free(table);
    return true;
}

static void share_normals(Model *m, const uint8_t *points)
{
    memset(m->normal, 0, m->count * sizeof *m->normal);
    for (uint32_t i = 0u; i < m->count; ++i) {
        const float *const n = (const float *)(const void *)(points + (size_t)i * POINT + 12u);
        float *const to = m->normal[m->place[i]];
        for (int c = 0; c < 3; ++c) to[c] += n[c];
    }
    for (uint32_t i = 0u; i < m->count; ++i) {
        if (m->place[i] != i) continue;
        float *const n = m->normal[i], l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        const float by = l > 1e-6f && isfinite(l) ? 1.0f / l : 0.0f;
        for (int c = 0; c < 3; ++c) n[c] = by != 0.0f ? n[c] * by : 0.0f;
    }
    /* (a place's first point comes before the others there: a place put to 0 stays so, its other points add nothing) */
    for (uint32_t i = 0u; i < m->count; ++i) {
        const float *const n = (const float *)(const void *)(points + (size_t)i * POINT + 12u);
        float *const s = m->normal[m->place[i]];
        const float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (!(n[0] * s[0] + n[1] * s[1] + n[2] * s[2] >= CREASE * l) || !(l > 1e-6f)) s[0] = s[1] = s[2] = 0.0f;
    }
    if (m->gathered == 0u) return;
    /* The triangles' own direction at each place, each by its corner there (Max's weights: exact on a ball) */
    float (*const sum)[3] = calloc(m->count, sizeof *sum);
    if (sum == NULL) return;
    for (uint32_t t = 0u; t < m->gathered; ++t) {
        const uint32_t *const v = m->triangles[t];
        const float *at[3];
        for (int k = 0; k < 3; ++k) at[k] = (const float *)(const void *)(points + (size_t)v[k] * POINT);
        float e[3][3], l[3];
        for (int k = 0; k < 3; ++k) {
            for (int c = 0; c < 3; ++c) e[k][c] = at[(k + 1) % 3][c] - at[k][c];
            l[k] = e[k][0] * e[k][0] + e[k][1] * e[k][1] + e[k][2] * e[k][2];
        }
        float n[3] = {e[0][1] * e[1][2] - e[0][2] * e[1][1], e[0][2] * e[1][0] - e[0][0] * e[1][2], e[0][0] * e[1][1] - e[0][1] * e[1][0]};
        if (!(l[0] > 1e-12f && l[1] > 1e-12f && l[2] > 1e-12f)) continue;
        /* (which way it faces: as its points say, some are wound the other way) */
        const float *const a = m->normal[v[0]], *const b = m->normal[v[1]], *const d = m->normal[v[2]];
        const float side = n[0] * (a[0] + b[0] + d[0]) + n[1] * (a[1] + b[1] + d[1]) + n[2] * (a[2] + b[2] + d[2]);
        for (int k = 0; k < 3; ++k) {
            const float by = (side < 0.0f ? -1.0f : 1.0f) / (l[k] * l[(k + 2) % 3]);
            for (int c = 0; c < 3; ++c) sum[v[k]][c] += by * n[c];
        }
    }
    for (uint32_t i = 0u; i < m->count; ++i) {
        const float *const g = sum[i], l = sqrtf(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]);
        float *const n = m->normal[i];
        if (l > 1e-6f && isfinite(l) && g[0] * n[0] + g[1] * n[1] + g[2] * n[2] >= AGREE * l)
            for (int c = 0; c < 3; ++c) n[c] = g[c] / l;
    }
    free(sum);
}

/* From p to the nearest place on a triangle */
static void to_triangle(const float *p, const float *a, const float *b, const float *c, float out[3])
{
    float ab[3], ac[3], ap[3], d1 = 0.0f, d2 = 0.0f, bb = 0.0f, cc = 0.0f, bc = 0.0f;
    for (int k = 0; k < 3; ++k) {
        ab[k] = b[k] - a[k], ac[k] = c[k] - a[k], ap[k] = p[k] - a[k];
        d1 += ab[k] * ap[k], d2 += ac[k] * ap[k], bb += ab[k] * ab[k], cc += ac[k] * ac[k], bc += ab[k] * ac[k];
    }
    const float whole = bb * cc - bc * bc;
    float u = whole > 1e-18f ? (cc * d1 - bc * d2) / whole : -1.0f, v = whole > 1e-18f ? (bb * d2 - bc * d1) / whole : -1.0f;
    if (u < 0.0f || v < 0.0f || u + v > 1.0f) {
        /* the nearest of its three sides */
        float best = 1e30f;
        for (int side = 0; side < 3; ++side) {
            const float su = side == 1 ? 1.0f : 0.0f, sv = side == 2 ? 1.0f : 0.0f;                /* from a, b, c */
            const float eu = side == 0 ? 1.0f : side == 1 ? -1.0f : 0.0f, ev = side == 1 ? 1.0f : side == 2 ? -1.0f : 0.0f;
            float at = 0.0f, l = 0.0f, far = 0.0f;
            for (int k = 0; k < 3; ++k) {
                const float e = eu * ab[k] + ev * ac[k];
                at += e * (ap[k] - su * ab[k] - sv * ac[k]);
                l += e * e;
            }
            at = l > 0.0f ? at / l : 0.0f;
            at = at < 0.0f ? 0.0f : at > 1.0f ? 1.0f : at;
            const float tu = su + at * eu, tv = sv + at * ev;
            for (int k = 0; k < 3; ++k) { const float o = tu * ab[k] + tv * ac[k] - ap[k]; far += o * o; }
            if (far < best) { best = far; u = tu; v = tv; }
        }
    }
    for (int k = 0; k < 3; ++k) out[k] = u * ab[k] + v * ac[k] - ap[k];
}

static uint32_t root_of(uint32_t *up, uint32_t i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; }

/* Which places lie under another sheet and which over one: skin under cloth was fitted with its flat triangles, and
   bowed out it would come through. Found once for the triangles known, not every frame. */
static void find_layers(Model *m, const uint8_t *points)
{
    enum { CELLS = 1 << 14 };
    m->layered = m->gathered;
    if (m->layer == NULL) m->layer = malloc(m->count);
    uint32_t *const up = malloc(m->count * sizeof *up), *const head = calloc(CELLS, sizeof *head);
    uint32_t (*list)[2] = NULL, used = 1u, room = 0u;   /* triangle, next */
    if (m->layer == NULL || up == NULL || head == NULL) goto done;
    memset(m->layer, 0, m->count);
    for (uint32_t i = 0u; i < m->count; ++i) up[i] = i;
    for (uint32_t t = 0u; t < m->gathered; ++t)
        for (int k = 1; k < 3; ++k) up[root_of(up, m->triangles[t][k])] = root_of(up, m->triangles[t][0]);
#define AT(i) ((const float *)(const void *)(points + (size_t)(i) * POINT))
#define CELL(x, y, z) (mix((uint32_t)(x) * 73856093u ^ (uint32_t)(y) * 19349663u ^ (uint32_t)(z) * 83492791u) & (CELLS - 1u))
    const float size = 0.03f;
    for (uint32_t t = 0u; t < m->gathered; ++t) {
        int lo[3], hi[3];
        bool sound = true;
        for (int c = 0; c < 3; ++c) {
            float a = 1e30f, b = -1e30f;
            for (int k = 0; k < 3; ++k) { const float x = AT(m->triangles[t][k])[c]; a = x < a ? x : a; b = x > b ? x : b; }
            if (!(b - a < 0.4f) || !(fabsf(a) < 1e5f)) { sound = false; break; }
            lo[c] = (int)floorf((a - NEAR) / size);
            hi[c] = (int)floorf((b + NEAR) / size);
        }
        if (!sound) continue;
        for (int x = lo[0]; x <= hi[0]; ++x) for (int y = lo[1]; y <= hi[1]; ++y) for (int z = lo[2]; z <= hi[2]; ++z) {
            if (used >= room) {
                room = room != 0u ? room * 2u : 65536u;
                void *const grown = room <= 1u << 22 ? realloc(list, (size_t)room * sizeof *list) : NULL;
                if (grown == NULL) goto done;
                list = grown;
            }
            const uint32_t h = CELL(x, y, z);
            list[used][0] = t;
            list[used][1] = head[h];
            head[h] = used++;
        }
    }
    for (uint32_t i = 0u; i < m->count; ++i) {
        const float *const n = m->normal[i], *const p = AT(i);
        if (m->place[i] != i || (n[0] == 0.0f && n[1] == 0.0f && n[2] == 0.0f)) continue;
        if (!(fabsf(p[0]) < 1e5f && fabsf(p[1]) < 1e5f && fabsf(p[2]) < 1e5f)) continue;
        const uint32_t own = root_of(up, i);
        for (uint32_t e = head[CELL((int)floorf(p[0] / size), (int)floorf(p[1] / size), (int)floorf(p[2] / size))]; e != 0u; e = list[e][1]) {
            const uint32_t *const v = m->triangles[list[e][0]];
            const bool joined = root_of(up, v[0]) == own;
            if (joined && (v[0] == i || v[1] == i || v[2] == i)) continue;
            float o[3];
            to_triangle(p, AT(v[0]), AT(v[1]), AT(v[2]), o);
            const float far = sqrtf(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]), out = o[0] * n[0] + o[1] * n[1] + o[2] * n[2];
            if (!(far < NEAR && fabsf(out) > (joined ? 0.9f : 0.5f) * far)) continue;
            /* (hair joined to the scalp at a few points is a sheet of its own too: straight above it and facing the same way,
               which a sheet's own bend or fold never is) */
            if (joined) {
                float same = 0.0f;
                for (int k = 0; k < 3; ++k) for (int c = 0; c < 3; ++c) same += m->normal[v[k]][c] * n[c];
                if (!(same > 1.8f && far > 0.0005f)) continue;
            }
            m->layer[i] |= out > 0.0f ? UNDER : OVER;
            /* (a strap crosses the middle of a large triangle whose own points are far from it) */
            if (out < 0.0f) for (int k = 0; k < 3; ++k) m->layer[v[k]] |= UNDER;
        }
    }
#undef CELL
#undef AT
done:
    free(up);
    free(head);
    free(list);
}

static void sort3(uint32_t v[3])
{
    for (int k = 0; k < 3; ++k) {
        const int a = k == 1 ? 1 : 0;
        if (v[a] > v[a + 1]) { const uint32_t t = v[a]; v[a] = v[a + 1]; v[a + 1] = t; }
    }
}

/* Where a triangle is in the table, or the free entry it would go to */
static uint32_t *known_at(const Model *m, const uint32_t v[3])
{
    uint32_t a[3] = {v[0], v[1], v[2]};
    sort3(a);
    uint32_t h = mix(a[0] ^ mix(a[1] ^ mix(a[2] + 1u))) & (m->known_size - 1u);
    for (; m->known[h] != 0u; h = (h + 1u) & (m->known_size - 1u)) {
        const uint32_t *const t = m->triangles[m->known[h] - 1u];
        uint32_t b[3] = {t[0], t[1], t[2]};
        sort3(b);
        if (memcmp(a, b, sizeof a) == 0) break;
    }
    return &m->known[h];
}

/* A draw's triangles are added the first time each is seen: by the triangle, for hair is drawn in a new order every
   frame. They count from the next posing on, so that all draws of one posing go by the same directions. */
static void gather(Model *m, const Plan *plan, uint32_t first)
{
    const uint64_t key = plan->key ^ (uint64_t)first << 20;
    for (uint32_t i = 0u; i < DRAWS; ++i) if (m->draws[i] == key) return;
    /* (a plan's triangles are fours: the corners' three, then the middle one) */
    const uint32_t more = plan->index_count / 12u;
    if (m->gathered + more > m->room) {
        const uint32_t room = (m->gathered + more) * 2u;
        void *const grown = realloc(m->triangles, (size_t)room * sizeof *m->triangles);
        if (grown == NULL) return;
        m->triangles = grown;
        m->room = room;
    }
    if ((m->gathered + more) * 2u > m->known_size) {
        uint32_t size = 4096u;
        while (size < (m->gathered + more) * 4u) size *= 2u;
        uint32_t *const table = calloc(size, sizeof *table);
        if (table == NULL) return;
        free(m->known);
        m->known = table;
        m->known_size = size;
        for (uint32_t t = 0u; t < m->gathered; ++t) *known_at(m, m->triangles[t]) = t + 1u;
    }
    m->draws[m->draws_seen++ % DRAWS] = key;
    for (uint32_t t = 0u; t < more; ++t) {
        const uint16_t *const four = plan->indices + 12u * t;
        uint32_t *const v = m->triangles[m->gathered];
        v[0] = m->place[first + plan->points[four[0]]];
        v[1] = m->place[first + plan->points[four[4]]];
        v[2] = m->place[first + plan->points[four[8]]];
        if (v[0] == v[1] || v[1] == v[2] || v[2] == v[0]) continue;
        uint32_t *const entry = known_at(m, v);
        if (*entry == 0u) *entry = ++m->gathered;
    }
}

static void let_go(Plan *p)
{
    if (p->finer != NULL) {
        let_go(p->finer);
        free(p->finer);
    }
    free(p->edges);
    free(p->points);
    free(p->indices);
    memset(p, 0, sizeof *p);
}

static bool divide(Plan *to, const uint16_t *indices, uint32_t index_count, bool strip, uint32_t count)
{
    const uint32_t triangles = strip ? index_count - 2u : index_count / 3u;
    uint32_t size = 1u;
    while (size < triangles * 6u) size *= 2u;
    uint32_t *const table = calloc(size, sizeof *table);
    to->edges = malloc((size_t)triangles * 3u * sizeof *to->edges);
    to->indices = malloc((size_t)triangles * 12u * sizeof *to->indices);
    if (table == NULL || to->edges == NULL || to->indices == NULL) {
        free(table);
        let_go(to);
        return false;
    }
    bool room = true;
    for (uint32_t t = 0u; t < triangles && room; ++t) {
        uint16_t v[3], e[3];
        if (strip) {
            v[0] = indices[t];
            v[1] = indices[t + 1u + (t & 1u)];
            v[2] = indices[t + 2u - (t & 1u)];
        } else memcpy(v, indices + 3u * t, sizeof v);
        if (v[0] == v[1] || v[1] == v[2] || v[2] == v[0]) continue;
        for (int k = 0; k < 3; ++k) {
            const uint16_t a = v[k] < v[(k + 1) % 3] ? v[k] : v[(k + 1) % 3], b = v[k] < v[(k + 1) % 3] ? v[(k + 1) % 3] : v[k];
            uint32_t h = mix((uint32_t)a << 16 | b) & (size - 1u);
            while (table[h] != 0u && (to->edges[table[h] - 1u][0] != a || to->edges[table[h] - 1u][1] != b)) h = (h + 1u) & (size - 1u);
            if (table[h] == 0u) {
                if (count + to->added >= 65535u) { room = false; break; }
                to->edges[to->added][0] = a;
                to->edges[to->added][1] = b;
                table[h] = ++to->added;
            }
            e[k] = (uint16_t)(count + table[h] - 1u);
        }
        const uint16_t four[12] = {v[0], e[0], e[2], e[0], v[1], e[1], e[2], e[1], v[2], e[0], e[1], e[2]};
        memcpy(to->indices + to->index_count, four, sizeof four);
        to->index_count += 12u;
    }
    if (!room) to->added = 0u;
    free(table);
    return true;
}

/* The edges and triangles of one draw, kept: they stay the same from frame to frame. */
static Plan *plan_of(const uint16_t *indices, uint32_t index_count, bool strip, uint32_t count)
{
    uint64_t key = 0xcbf29ce484222325ull ^ index_count ^ (uint64_t)count << 32 ^ (strip ? 1ull << 63 : 0ull);
    uint32_t i = 0u;
    for (; i + 4u <= index_count; i += 4u) {
        uint64_t four;
        memcpy(&four, indices + i, 8u);
        key = (key ^ four) * 0x9e3779b97f4a7c15ull;
        key ^= key >> 32;
    }
    for (; i < index_count; ++i) key = (key ^ indices[i]) * 0x9e3779b97f4a7c15ull, key ^= key >> 32;
    key |= 1u;
    Plan *to = &plans[(key >> 8) % PLANS];
    for (unsigned way = 0u; way < 8u; ++way) {
        Plan *const p = &plans[((key >> 8) + way) % PLANS];
        if (p->key == key) { p->used = ++uses; return p; }
        if (uses - p->used > uses - to->used || (p->key == 0u && to->key != 0u)) to = p;
    }
    let_go(to);
    uint32_t *const now = calloc(count, sizeof *now);
    uint16_t *const own = malloc(index_count * sizeof *own), *const points = malloc(index_count * sizeof *points);
    bool sound = now != NULL && own != NULL && points != NULL;
    uint32_t used = 0u;
    for (uint32_t n = 0u; n < index_count && sound; ++n) {
        if (indices[n] >= count) { sound = false; break; }
        if (now[indices[n]] == 0u) {
            points[used] = indices[n];
            now[indices[n]] = ++used;
        }
        own[n] = (uint16_t)(now[indices[n]] - 1u);
    }
    sound = sound && divide(to, own, index_count, strip, used);
    free(now);
    free(own);
    if (!sound) {
        free(points);
        return NULL;
    }
    to->points = points;
    to->count = used;
    to->key = key;   /* (kept too when there is no room for its points: `added` 0) */
    to->used = ++uses;
    return to;
}

/* The same divided again, or NULL: made when first asked for */
static const Plan *finer_of(Plan *plan, uint32_t count)
{
    if (plan->finer == NULL) {
        plan->finer = calloc(1u, sizeof *plan->finer);
        if (plan->finer != NULL && !divide(plan->finer, plan->indices, plan->index_count, false, count + plan->added)) return NULL;
    }
    return plan->finer != NULL && plan->finer->added != 0u ? plan->finer : NULL;
}

bool sc2_mesh_denser(uint32_t buffer, uint32_t first, const uint8_t *points, uint32_t count, uint32_t stride, bool colour,
    const uint16_t *indices, uint32_t index_count, bool strip, Sc2Denser *out)
{
    if (sc2_mesh_smooth == 0 || index_count < 3u || stride < 24u) return false;
    Model *const m = model_at(buffer);
    if (m == NULL) return false;
    buffer &= 0x03ffffffu;
    const uint32_t start = buffer - m->buffers[0] < m->count * POINT ? m->buffers[0] : m->buffers[1];
    if ((buffer - start) % POINT != 0u) return false;
    first += (buffer - start) / POINT;
    if (first >= m->count || count > m->count - first) return false;
    const uint8_t *const posed = recomp_memory_ram(start, (size_t)m->count * POINT);
    if (posed == NULL || (m->place == NULL && !find_places(m, posed))) return false;
    if (m->normals_at != m->at || m->normals_of != start) {
        share_normals(m, posed);
        if (m->layered != m->gathered) find_layers(m, posed);
        m->normals_at = m->at;
        m->normals_of = start;
    }
    Plan *const plan = plan_of(indices, index_count, strip, count);
    if (plan == NULL || plan->added == 0u) return false;
    gather(m, plan, first);
    count = plan->count;
    const Plan *const finer = sc2_mesh_smooth > 1 ? finer_of(plan, count) : NULL, *const last = finer != NULL ? finer : plan;
    const uint32_t first_added = plan->added;
    out->count = count + first_added + (finer != NULL ? finer->added : 0u);
    out->index_count = last->index_count;
    out->points = malloc((size_t)out->count * stride);
    out->indices = malloc((size_t)out->index_count * sizeof *out->indices);
    /* (each point's shared normal: a new one's is its ends' together, straight if either end's is) */
    float (*const shared)[3] = malloc((size_t)out->count * sizeof *shared);
    uint8_t *const layer = calloc(out->count, 1u);
    if (out->points == NULL || out->indices == NULL || shared == NULL || layer == NULL) {
        free(shared);
        free(layer);
        free(out->points);
        free(out->indices);
        return false;
    }
    for (uint32_t i = 0u; i < count; ++i) memcpy(out->points + (size_t)i * stride, points + (size_t)plan->points[i] * stride, stride);
    memcpy(out->indices, last->indices, (size_t)last->index_count * sizeof *out->indices);
    const uint32_t *const place = m->place + first;
    for (uint32_t i = 0u; i < count; ++i) memcpy(shared[i], m->normal[place[plan->points[i]]], sizeof shared[i]);
    if (m->layer != NULL) for (uint32_t i = 0u; i < count; ++i) layer[i] = m->layer[place[plan->points[i]]];
    const uint32_t floats = (stride - 24u - (colour ? 4u : 0u)) / 4u, floats_at = colour ? 28u : 24u;
    uint8_t *to = out->points + (size_t)count * stride;
    for (uint32_t i = 0u; i < out->count - count; ++i, to += stride) {
        const uint16_t *const edge = i < first_added ? plan->edges[i] : finer->edges[i - first_added];
        const uint8_t *const a = out->points + (size_t)edge[0] * stride, *const b = out->points + (size_t)edge[1] * stride;
        const float *const pa = (const float *)(const void *)a, *const pb = (const float *)(const void *)b;
        const float *const na = shared[edge[0]], *const nb = shared[edge[1]];
        float *const p = (float *)(void *)to;
        const float d[3] = {pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]};
        const float length = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        /* The middle brought onto both ends' planes, and the mean of the two */
        const float along_a = d[0] * na[0] + d[1] * na[1] + d[2] * na[2], along_b = d[0] * nb[0] + d[1] * nb[1] + d[2] * nb[2];
        float move[3], far = 0.0f;
        for (int c = 0; c < 3; ++c) {
            move[c] = BOW * 0.25f * (along_b * nb[c] - along_a * na[c]);
            far += move[c] * move[c];
        }
        far = sqrtf(far);
        const bool both = na[0] * na[0] + na[1] * na[1] + na[2] * na[2] > 0.0f && nb[0] * nb[0] + nb[1] * nb[1] + nb[2] * nb[2] > 0.0f;
        float *const ns = shared[count + i];
        const float s[3] = {na[0] + nb[0], na[1] + nb[1], na[2] + nb[2]}, ls = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
        for (int c = 0; c < 3; ++c) ns[c] = both && ls > 1e-6f ? s[c] / ls : 0.0f;
        /* (under another sheet: as it was fitted; over one: outward only) */
        const uint8_t lies = layer[count + i] = layer[edge[0]] | layer[edge[1]];
        const bool stay = (lies & UNDER) != 0 || ((lies & OVER) != 0 && move[0] * s[0] + move[1] * s[1] + move[2] * s[2] < 0.0f);
        const float by = !both || stay || !isfinite(far) ? 0.0f : far > MOST * length ? MOST * length / far : 1.0f;
        for (int c = 0; c < 3; ++c) p[c] = 0.5f * (pa[c] + pb[c]) + (by != 0.0f ? by * move[c] : 0.0f);
        float n[3] = {pa[3] + pb[3], pa[4] + pb[4], pa[5] + pb[5]};
        const float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        for (int c = 0; c < 3; ++c) p[3 + c] = l > 1e-6f ? n[c] / l : pa[3 + c];
        if (colour) for (int c = 0; c < 4; ++c) to[24 + c] = (uint8_t)((a[24 + c] + b[24 + c] + 1) / 2);
        const float *const fa = (const float *)(const void *)(a + floats_at), *const fb = (const float *)(const void *)(b + floats_at);
        float *const f = (float *)(void *)(to + floats_at);
        for (uint32_t c = 0u; c < floats; ++c) f[c] = 0.5f * (fa[c] + fb[c]);
    }
    free(shared);
    free(layer);
    return true;
}
