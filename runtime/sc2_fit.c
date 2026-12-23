/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The fit map (sc2_fit.h). A suit's model says in its points' colours what each belongs to (the suit maker's mark.py):
   alpha 0xFE cloth, 0xFD the body's skin, 0xFF anything else. While the map is on, the cloth's texture is put aside
   and its points take the colour of their distance to the nearest skin; the skin itself is never changed. */
#include "sc2_fit.h"

#include "sc2_hooks.h"
#include "kernel_abi.h"
#include "program_manual.h"

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

enum { CLOTH = 0xfe, SKIN = 0xfd, DRAW = 0x28, MAX_DRAWS = 160, MAX_TRIANGLES = 24000, CELLS = 4096, KEPT = 96, MODELS = 8 };
#define CELL 0.03f
#define PLAIN 0x00ddddddu

typedef struct { uint16_t v[3]; int32_t next; } Triangle;
typedef struct { uint32_t material, texture, model; } Kept;

static bool on, asked;
static Triangle *triangles;
static int32_t cells[CELLS];
static Kept kept[KEPT];
static uint32_t coloured[MODELS];   /* the models in the map's colours */

int sc2_fit_on(void)
{
    if (!asked) {
        const char *const set = getenv("SC2_FIT_MAP");
        asked = true;
        if (set != NULL && *set == '1') on = true;
    }
    return on;
}

void sc2_fit_pad(int held)
{
    static int reads;
    reads = held ? reads + 1 : 0;
    if (reads == 60) on = !sc2_fit_on();
}

static uint32_t word(uint32_t at)
{
    const uint8_t *const p = recomp_memory_ram(at, 4u);
    uint32_t v = 0u;
    if (p != NULL) memcpy(&v, p, 4u);
    return v;
}
static const float *point(const uint8_t *points, uint32_t i) { return (const float *)(const void *)(points + 32u * i); }
static float dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static int cell(float v) { return (int)floorf(v / CELL); }
static uint32_t cell_of(int x, int y, int z)
{
    return ((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u) % CELLS;
}

/* The point of a triangle nearest to p, as weights; the squared distance. */
static float nearest_on(const float *a, const float *b, const float *c, const float *p, float *w)
{
    float ab[3], ac[3], ap[3], q[3], v, u;
    for (int i = 0; i < 3; ++i) { ab[i] = b[i] - a[i]; ac[i] = c[i] - a[i]; ap[i] = p[i] - a[i]; }
    const float d1 = dot(ab, ap), d2 = dot(ac, ap), aa = dot(ab, ab), cc = dot(ac, ac), x = dot(ab, ac);
    const float d3 = d1 - aa, d4 = d2 - x, d5 = d1 - x, d6 = d2 - cc;
    const float va = d3 * d6 - d5 * d4, vb = d5 * d2 - d1 * d6, vc = d1 * d4 - d3 * d2;
    if (d1 <= 0 && d2 <= 0) { v = 0; u = 0; }
    else if (d3 >= 0 && d4 <= d3) { v = 1; u = 0; }
    else if (d6 >= 0 && d5 <= d6) { v = 0; u = 1; }
    else if (vc <= 0 && d1 >= 0 && d3 <= 0) { v = d1 / (d1 - d3); u = 0; }
    else if (vb <= 0 && d2 >= 0 && d6 <= 0) { v = 0; u = d2 / (d2 - d6); }
    else if (va <= 0 && d4 >= d3 && d5 >= d6) { u = (d4 - d3) / (d4 - d3 + d5 - d6); v = 1 - u; }
    else {
        const float s = va + vb + vc;
        if (!(fabsf(s) > 1e-20f)) return 1e9f;
        v = vb / s; u = vc / s;
    }
    for (int i = 0; i < 3; ++i) q[i] = ap[i] - v * ab[i] - u * ac[i];
    w[0] = 1 - v - u; w[1] = v; w[2] = u;
    return dot(q, q);
}

/* millimetres over the skin -> 0x00RRGGBB */
static uint32_t colour_of(float mm)
{
    static const struct { float at; int c[3]; } K[] = {
        {-4, {150, 0, 0}}, {-.7f, {255, 20, 20}}, {-.2f, {255, 170, 30}}, {.6f, {40, 210, 40}}, {4, {40, 210, 40}},
        {8, {30, 190, 220}}, {15, {40, 80, 255}}, {30, {120, 40, 220}}};
    enum { N = sizeof K / sizeof *K };
    int i = 0;
    uint32_t o = 0u;
    if (!(mm > K[0].at)) mm = K[0].at;
    if (mm > K[N - 1].at) mm = K[N - 1].at;
    while (i < N - 2 && mm > K[i + 1].at) ++i;
    const float t = (mm - K[i].at) / (K[i + 1].at - K[i].at);
    for (int k = 0; k < 3; ++k) o = o << 8 | (uint32_t)((float)K[i].c[k] + t * (float)(K[i + 1].c[k] - K[i].c[k]) + .5f);
    return o;
}

/* The model's own header lies before its skinning header: +0x2C its draws (right behind it), +0x38 the skinning header. */
static uint32_t header_of(uint32_t model)
{
    for (uint32_t back = 0x4cu; back < 0x8000u && back < model; back += 4u)
        if (word(model - back + 0x38u) == model && word(model - back + 0x2cu) == model - back + 0x4cu) return model - back;
    return 0u;
}

/* The textures put aside: only what is still as it was left, for the memory may hold another model by now. */
static void put_back(uint32_t model)
{
    for (int i = 0; i < KEPT; ++i) {
        if (kept[i].material == 0u || kept[i].model != model) continue;
        uint8_t *const at = recomp_memory_ram(kept[i].material + 8u, 4u);
        if (at != NULL && word(kept[i].material + 8u) == 0u) memcpy(at, &kept[i].texture, 4u);
        kept[i].material = 0u;
    }
}

static void put_aside(uint32_t material, uint32_t model)
{
    const uint32_t texture = word(material + 8u);
    int empty = -1;
    if (texture == 0u) return;
    for (int i = 0; i < KEPT; ++i) {
        if (kept[i].material == material) { empty = i; break; }
        if (kept[i].material == 0u && empty < 0) empty = i;
    }
    uint8_t *const at = recomp_memory_ram(material + 8u, 4u);
    if (empty < 0 || at == NULL) return;
    kept[empty] = (Kept){material, texture, model};
    memset(at, 0, 4u);
}

static uint32_t colour_at(const uint8_t *points, const float *p)
{
    const int x = cell(p[0]), y = cell(p[1]), z = cell(p[2]);
    float best = 1e9f, w[3], bw[3] = {1, 0, 0}, n[3] = {0, 0, 0}, s[3] = {0, 0, 0};
    const Triangle *t = NULL;
    for (int c = 0; c < 27; ++c)
        for (int32_t j = cells[cell_of(x + c % 3 - 1, y + c / 3 % 3 - 1, z + c / 9 - 1)]; j >= 0; j = triangles[j].next) {
            const uint16_t *const v = triangles[j].v;
            const float d = nearest_on(point(points, v[0]), point(points, v[1]), point(points, v[2]), p, w);
            if (d < best) { best = d; t = &triangles[j]; memcpy(bw, w, sizeof bw); }
        }
    if (t == NULL) return 0x808080u;
    for (int e = 0; e < 3; ++e) {
        const float *const v = point(points, t->v[e]);
        for (int f = 0; f < 3; ++f) { s[f] += bw[e] * v[f]; n[f] += bw[e] * v[4 + f]; }
    }
    const float l = sqrtf(dot(n, n)), d[3] = {p[0] - s[0], p[1] - s[1], p[2] - s[2]};
    const float up = l > 1e-9f ? dot(d, n) / l : 0, aside = sqrtf(fmaxf(best - up * up, 0));
    return aside < .006f + .5f * fabsf(up) ? colour_of(1e3f * up) : 0x808080u;   /* (grey: past the skin's cut edge) */
}

void sc2_fit_colour(uint32_t model, const uint8_t *points, uint32_t count)
{
    const uint16_t *lists[MAX_DRAWS];
    uint32_t sizes[MAX_DRAWS], materials[MAX_DRAWS], pieces = 0u;
    uint8_t kinds[MAX_DRAWS], *colours = NULL;
    const bool now = sc2_fit_on() != 0;
    int slot = -1;
    for (int i = 0; i < MODELS; ++i) if (coloured[i] == model) slot = i;
    if (!now && slot < 0) return;
    const uint32_t header = header_of(model);
    if (header == 0u) {
        if (slot >= 0) coloured[slot] = 0u;
        return;
    }
    for (uint32_t i = 0; i < 3u; ++i) {
        const uint8_t *const p = recomp_memory_ram(header + 0xcu + 2u * i, 2u);
        if (p == NULL) return;
        pieces += p[0] | (uint32_t)p[1] << 8;
    }
    if (pieces > MAX_DRAWS) return;
    for (uint32_t k = 0; k < pieces; ++k) {
        const uint32_t at = header + 0x4cu + DRAW * k, n = word(at + 4u), first = word(at + 0x10u);
        kinds[k] = 0u;
        if ((word(at) & 0x10004u) != 4u || n < 4u || n > 65535u || (first & 1u) != 0u) continue;
        const uint8_t *const list = recomp_memory_ram(first, 2u * n);
        if (colours == NULL) colours = recomp_memory_ram(word(at + 0x14u), 12u * (size_t)count);
        if (list == NULL || colours == NULL) continue;
        lists[k] = (const uint16_t *)(const void *)list;
        sizes[k] = n;
        materials[k] = word(at + 0xcu);
        if (lists[k][0] < count) kinds[k] = colours[12u * lists[k][0] + 3u];
    }
    if (colours == NULL) return;
    if (!now) {
        const uint32_t c = PLAIN | (uint32_t)CLOTH << 24;
        for (uint32_t i = 0; i < count; ++i) if (colours[12u * i + 3u] == CLOTH) memcpy(colours + 12u * i, &c, 4u);
        put_back(model);
        coloured[slot] = 0u;
        return;
    }
    for (int i = 0; i < MODELS && slot < 0; ++i) if (coloured[i] == 0u) slot = i;
    if (slot < 0 || (triangles == NULL && (triangles = malloc(MAX_TRIANGLES * sizeof *triangles)) == NULL)) return;
    int32_t total = 0;
    memset(cells, 0xff, sizeof cells);
    for (uint32_t k = 0; k < pieces; ++k) {
        if (kinds[k] != SKIN) continue;
        for (uint32_t i = 0; i + 2u < sizes[k] && total < MAX_TRIANGLES; ++i) {
            const uint16_t a = lists[k][i], b = lists[k][i + 1u], c = lists[k][i + 2u];
            if (a == b || b == c || a == c || a >= count || b >= count || c >= count) continue;
            const float *const p = point(points, a), *const q = point(points, b), *const r = point(points, c);
            const uint32_t h = cell_of(cell((p[0] + q[0] + r[0]) / 3), cell((p[1] + q[1] + r[1]) / 3), cell((p[2] + q[2] + r[2]) / 3));
            triangles[total] = (Triangle){{a, b, c}, cells[h]};
            cells[h] = total++;
        }
    }
    if (total == 0) return;   /* (a suit made before its points were marked) */
    coloured[slot] = model;
    for (uint32_t k = 0; k < pieces; ++k) if (kinds[k] == CLOTH) put_aside(materials[k], model);
    for (uint32_t i = 0; i < count; ++i) {
        if (colours[12u * i + 3u] != CLOTH) continue;
        const uint32_t c = colour_at(points, point(points, i)) | (uint32_t)CLOTH << 24;
        memcpy(colours + 12u * i, &c, 4u);
    }
}
