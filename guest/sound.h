/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Sound banks, GameCube 'mmg' (DSP-ADPCM) to Xbox 'mmx' (Xbox ADPCM): the port
   of tools/guests/sound.py. */
#ifndef SC2_GUEST_SOUND_H
#define SC2_GUEST_SOUND_H

#include "bytes.h"

namespace guest {

/* An 'mmx' container from an 'mmg' (GameCube) or 'mmp' (PlayStation 2) one. */
Bytes convert_sound_container(const Bytes &mmg);
/* A Soulcalibur III stage's sound bank (its /4 pack's part 10, 'mmp', one bank) as an SC2 Xbox stage's ('mmx', three). */
Bytes convert_sc3_stage_sounds(const Bytes &mmp);

} // namespace guest

#endif
