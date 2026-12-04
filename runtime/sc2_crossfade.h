/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SC2_CROSSFADE_H
#define SC2_CROSSFADE_H

#include "d3d_presenter.h"

/* A picture of the screen was copied to the texture at data: narrow, of one shown 4:3. */
void sc2_crossfade_copied(uint32_t data, bool narrow);

/* A draw in a frame shown 16:9, about to be submitted: the picture of a 4:3 screen across the whole width, as a
   cross-fade draws it, is put in the middle in its own shape with black at its sides. The vertices and indices are then
   the crossfade's own, good until the next call. */
void sc2_crossfade_fit(RecompD3dPresenterDrawCommand *draw);

#endif
