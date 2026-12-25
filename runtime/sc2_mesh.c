/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Smoother fighters (sc2_mesh.h). A new point stands on the middle of an edge and is moved by the edge's two ends alone,
   by the normals that all points at each end's place share, so triangles that meet stay closed whichever draw they are
   in. Ends whose points' normals part (a plate's rim) keep their edges straight. */
#include "sc2_mesh.h"

#include "kernel_abi.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { MODELS = 32, PLANS = 512, POINT = 32, OF_LATE = 64 };
#define BOW 0.75f     /* how far toward the ends' tangent planes */
#define MOST 0.12f    /* of the edge's length, the farthest a point is moved */
#define CREASE 0.6f   /* the cosine past which normals at one place part */

typedef struct {
    uint32_t model, count, signature, buffers[2];
    unsigned at;            /* the posing it was seen at last */
    uint32_t *place;        /* each point's first at the same place */
    float (*normal)[3];     /* by place: the normal shared, 0 where they part */
    unsigned normals_at;
    uint32_t normals_of;    /* the buffer the normals are of */
} Model;
typedef struct {
    uint64_t key;
    uint32_t added, index_count, from;
    uint16_t (*edges)[2], *indices;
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
    free(to->edges);
    free(to->indices);
    memset(to, 0, sizeof *to);
    const uint32_t triangles = strip ? index_count - 2u : index_count / 3u;
    uint32_t size = 1u;
    while (size < triangles * 6u) size *= 2u;
    uint32_t *const table = calloc(size, sizeof *table);
    to->edges = malloc((size_t)triangles * 3u * sizeof *to->edges);
    to->indices = malloc((size_t)triangles * 12u * sizeof *to->indices);
    if (table == NULL || to->edges == NULL || to->indices == NULL) {
        free(table);
        free(to->edges);
        free(to->indices);
        memset(to, 0, sizeof *to);
        return NULL;
    }
    to->key = key;   /* (kept too when there is no room for its points: `added` 0) */
    to->used = ++uses;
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
    return to;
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
        m->normals_at = m->at;
        m->normals_of = start;
    }
    const Plan *const plan = plan_of(indices, index_count, strip, count);
    if (plan == NULL || plan->added == 0u) return false;
    out->count = count + plan->added;
    out->index_count = plan->index_count;
    out->points = malloc((size_t)out->count * stride);
    out->indices = malloc((size_t)out->index_count * sizeof *out->indices);
    if (out->points == NULL || out->indices == NULL) {
        free(out->points);
        free(out->indices);
        return false;
    }
    memcpy(out->points, points, (size_t)count * stride);
    memcpy(out->indices, plan->indices, (size_t)plan->index_count * sizeof *out->indices);
    const uint32_t *const place = m->place + first;
    const uint32_t floats = (stride - 24u - (colour ? 4u : 0u)) / 4u, floats_at = colour ? 28u : 24u;
    uint8_t *to = out->points + (size_t)count * stride;
    for (uint32_t i = 0u; i < plan->added; ++i, to += stride) {
        const uint8_t *const a = points + (size_t)plan->edges[i][0] * stride, *const b = points + (size_t)plan->edges[i][1] * stride;
        const float *const pa = (const float *)(const void *)a, *const pb = (const float *)(const void *)b;
        const float *const na = m->normal[place[plan->edges[i][0]]], *const nb = m->normal[place[plan->edges[i][1]]];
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
        const float by = !both || !isfinite(far) ? 0.0f : far > MOST * length ? MOST * length / far : 1.0f;
        for (int c = 0; c < 3; ++c) p[c] = 0.5f * (pa[c] + pb[c]) + (by != 0.0f ? by * move[c] : 0.0f);
        float n[3] = {pa[3] + pb[3], pa[4] + pb[4], pa[5] + pb[5]};
        const float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        for (int c = 0; c < 3; ++c) p[3 + c] = l > 1e-6f ? n[c] / l : pa[3 + c];
        if (colour) for (int c = 0; c < 4; ++c) to[24 + c] = (uint8_t)((a[24 + c] + b[24 + c] + 1) / 2);
        const float *const fa = (const float *)(const void *)(a + floats_at), *const fb = (const float *)(const void *)(b + floats_at);
        float *const f = (float *)(void *)(to + floats_at);
        for (uint32_t c = 0u; c < floats; ++c) f[c] = 0.5f * (fa[c] + fb[c]);
    }
    return true;
}
