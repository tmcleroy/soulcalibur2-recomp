/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SC2_FIT_H
#define SC2_FIT_H
#include <stdint.h>
/* The fit map, for making suits: a suit is drawn in plain solid colours that say how far each spot of it is from the
   skin. Red: under it. Green: lying on it. Blue: standing off. Grey: no skin beneath to measure to (it was cut away). */
#ifdef __cplusplus
extern "C" {
#endif
/* Called with each read of a pad, `held` while both sticks are pressed in with Back: about a second of it switches the
   map on or off. */
void sc2_fit_pad(int held);
int sc2_fit_on(void);
/* `model`: a suit's skinning header in guest memory; `points`: its `count` points as just posed, 32 bytes each. */
void sc2_fit_colour(uint32_t model, const uint8_t *points, uint32_t count);
#ifdef __cplusplus
}
#endif
#endif
