/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SC2_STRAPS_H
#define SC2_STRAPS_H
#include <stddef.h>
#include <stdint.h>
/* A halter strap pulled tight every frame, over the skin as it is posed. A suit that has one carries a block right
   behind its model's skinning header (sc2_straps.c); a model without the block is left as the game made it. */
enum { SC2_STRAP_HEADER = 32 };
/* The block's whole size from its first SC2_STRAP_HEADER bytes, 0 when it is not one. */
size_t sc2_strap_size(const uint8_t *block);
/* vertices: `count` of 32 bytes, position (x y z 1) then normal (x y z 1), just posed by the game. */
/* The other block a suit can carry, before that one: skin evened out over the shoulders after the bones have bent it. */
size_t sc2_smooth_size(const uint8_t *block);
void sc2_smooth_skin(const uint8_t *block, uint8_t *vertices, uint32_t count);
void sc2_strap_pull(const uint8_t *block, uint8_t *vertices, uint32_t count);
#endif
