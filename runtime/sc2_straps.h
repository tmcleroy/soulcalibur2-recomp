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
/* And after it: the cloth that lies on the skin, put back on it where the smoothing has left it. */
size_t sc2_wrap_size(const uint8_t *block);
void sc2_wrap_cloth(const uint8_t *block, uint8_t *vertices, uint32_t count);
/* The third block, after the straps: a fringe or tassels, each strand a little chain that swings. key: this model's own (its
   address), for the chains' state; tick: changes with each new frame. */
size_t sc2_tassel_size(const uint8_t *block);
void sc2_tassel_swing(const uint8_t *block, uint8_t *vertices, uint32_t count, uint32_t key, uint32_t tick);
/* Chest size (Graphics): the points the two chest joints (left, right) carry, skin and cloth alike, made larger or smaller
   about a spot on the chest behind them. influences: the model's own table, 32 bytes each (position x weight, weight,
   normal x weight, joint); per: how many points have 1, 2, 3, and 4 or more of them; hangs: the parents of the joints that
   swing, 0xff for the others. */
void sc2_chest_resize(const uint8_t *influences, size_t influences_size, const uint32_t per[4], const int joints[2],
                      const uint8_t hangs[256], float size, uint8_t *vertices);
void sc2_strap_pull(const uint8_t *block, uint8_t *vertices, uint32_t count);
#endif
