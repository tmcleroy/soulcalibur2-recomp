/* SPDX-License-Identifier: GPL-3.0-or-later */
/* From a screen shown 4:3 into a 16:9 fight (a player's report, 2026-12-01).

   The versus screen, Weapon Master's mission and the loading picture fade into the stage: the game copies the screen it
   shows to a texture (CopyRects from the front buffer) and draws that over the stage, its alpha going down. The stage is
   shown 16:9 from its first frame, so the copy, which would be stretched over the whole width, is drawn 3/4 as wide in
   the middle, where the 4:3 screen was, and the black that was beside it is drawn at its sides and fades with it. */
#include "sc2_crossfade.h"

#include <math.h>
#include <string.h>

#define COPIES 8u
static struct { uint32_t data; bool narrow; } copies[COPIES];

void sc2_crossfade_copied(uint32_t data, bool narrow)
{
    static uint32_t next;
    data &= 0x7fffffffu;
    for (uint32_t i = 0u; i < COPIES; ++i) {
        if (copies[i].data == data) {
            copies[i].narrow = narrow;
            return;
        }
    }
    copies[next].data = data;
    copies[next].narrow = narrow;
    next = (next + 1u) % COPIES;
}

static bool narrow_copy(const RecompD3dTextureDesc *texture)
{
    for (uint32_t i = 0u; i < COPIES; ++i)
        if (copies[i].narrow && copies[i].data == (texture->data & 0x7fffffffu)) return true;
    return false;
}

void sc2_crossfade_fit(RecompD3dPresenterDrawCommand *draw)
{
    /* (the cross-fade's quad: position, colour, one texture coordinate, through an orthographic transform) */
    enum { CORNERS = 4, STRIDE = 24, COLOUR = 12, INDICES = 6 };
    if (!draw->has_texture || draw->target.offscreen || !narrow_copy(&draw->texture) || draw->fvf != 0x142u ||
        draw->program_count != 0u || !draw->has_transform || draw->vertex_count != CORNERS ||
        draw->vertex_stride != STRIDE || draw->index_count != INDICES)
        return;
    const uint8_t *from = draw->vertex_bytes;
    const float *t = draw->transform;
    if (t[1] != 0.0f || t[3] != 0.0f || t[7] != 0.0f || t[11] != 0.0f || t[15] == 0.0f) return;
    float x[CORNERS], low = INFINITY, high = -INFINITY, clip_low = INFINITY, clip_high = -INFINITY;
    for (uint32_t i = 0u; i < CORNERS; ++i) {
        float position[3];
        memcpy(position, from + i * STRIDE, sizeof position);
        const float clip = (position[0] * t[0] + position[1] * t[4] + position[2] * t[8] + t[12]) / t[15];
        x[i] = position[0];
        low = fminf(low, x[i]);
        high = fmaxf(high, x[i]);
        clip_low = fminf(clip_low, clip);
        clip_high = fmaxf(clip_high, clip);
    }
    if (clip_low > -0.99f || clip_high < 0.99f) return;

    /* The picture, then the black at its left and at its right. */
    static uint8_t vertices[3][CORNERS * STRIDE];
    static uint16_t indices[3][INDICES];
    const float side = (high - low) / 8.0f, middle = (low + high) * 0.5f;
    for (uint32_t part = 0u; part < 3u; ++part) {
        memcpy(vertices[part], from, sizeof vertices[part]);
        for (uint32_t i = 0u; i < CORNERS; ++i) {
            uint8_t *vertex = vertices[part] + i * STRIDE;
            const bool right = x[i] > middle;
            const float moved = part == 0u ? middle + (x[i] - middle) * 0.75f
                                : part == 1u ? (right ? low + side : low) : (right ? high : high - side);
            memcpy(vertex, &moved, sizeof moved);
            if (part == 0u) continue;
            uint32_t colour;
            memcpy(&colour, vertex + COLOUR, sizeof colour);
            colour &= 0xff000000u;
            memcpy(vertex + COLOUR, &colour, sizeof colour);
        }
        for (uint32_t i = 0u; i < INDICES; ++i)
            indices[part][i] = (uint16_t)(((const uint16_t *)draw->index_bytes)[i] + part * CORNERS);
    }
    draw->vertex_bytes = vertices;
    draw->vertex_count = 3u * CORNERS;
    draw->index_bytes = indices;
    draw->index_count = 3u * INDICES;
    draw->triangle_count *= 3u;
}
