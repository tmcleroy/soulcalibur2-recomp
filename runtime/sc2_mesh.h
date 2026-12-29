/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SC2_MESH_H
#define SC2_MESH_H

/* Polygon smoothing: as a fighter's model is drawn each of its triangles becomes four, or sixteen, the new points bowed out along the
   points' normals (Phong tessellation), so outlines and shoulders are round instead of cornered. Only the picture. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 0 off, 1 each triangle as four, 2 as sixteen (a draw past 65,535 points then: as four) */
extern int sc2_mesh_smooth;

/* A model was just posed: its points' number and two buffers (32 bytes a point: place, normal), and a number that
   changes with the model there. */
void sc2_mesh_posed(uint32_t model, uint32_t count, const uint32_t buffers[2], uint32_t signature);
/* Whether an address is where a model posed of late has its points; `first`, unless NULL, the point's number there. */
bool sc2_mesh_points(uint32_t address);

/* A draw's points (packed, `stride` bytes each: place, normal, then a colour if `colour`, then floats) and its indices, a
   triangle list or strip, made denser. `buffer`: its posed points' address; `first`: the number there of points[0].
   False: left as it is. The two results are malloc'd. */
typedef struct {
    uint8_t *points;
    uint16_t *indices;
    uint32_t count, index_count;
} Sc2Denser;
bool sc2_mesh_denser(uint32_t buffer, uint32_t first, const uint8_t *points, uint32_t count, uint32_t stride, bool colour,
    const uint16_t *indices, uint32_t index_count, bool strip, Sc2Denser *out);

#ifdef __cplusplus
}
#endif
#endif
