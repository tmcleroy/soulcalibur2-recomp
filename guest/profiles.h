/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The Character Profiles viewer's pack (docs/guests.md), with the guests' own parts. */
#ifndef SC2_GUEST_PROFILES_H
#define SC2_GUEST_PROFILES_H

#include "bytes.h"

namespace guest {

/* The Xbox's pack with `character`'s camera and voice lists from that guest's own disc (the GameCube's is
   big-endian), its parts packed to what they hold. */
Bytes profiles_with(const Bytes &xbox, const Bytes &own, bool big_endian, uint32_t character);

} // namespace guest

#endif
