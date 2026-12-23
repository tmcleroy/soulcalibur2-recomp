/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The wardrobe: any number of suits for a fighter, kept in suits.pack beside the game's root.olk in place of the disc's
   (--disc-file), of which the player wears one and has up to kMostFavourites more under the outfit button. */
#ifndef SC2_SUITS_H
#define SC2_SUITS_H

#include <stdint.h>

#ifdef __cplusplus
#include <cstddef>
#include <string>
#include <vector>

namespace sc2 {

constexpr size_t kMostFavourites = 12; /* (16 outfits: the one worn, the game's three, these) */

/* Reads suits.pack beside `root_olk` (none: nothing changes) and the choices in settings.ini's [suits]; the fighters'
   outfit counts follow. Call once the XBE is in memory. */
void LoadSuits(const std::string &root_olk, const std::string &settings_path);
bool HaveSuits();

size_t SuitFighters();
const std::string &SuitFighterName(size_t fighter);
size_t SuitCount(size_t fighter);
int SuitNumber(size_t fighter, size_t suit);
const std::string &SuitName(size_t fighter, size_t suit);
/* Its picture (0xAABBGGRR), read when first asked for; empty when it can't be */
const std::vector<uint32_t> &SuitPicture(size_t fighter, size_t suit);
int SuitPictureWidth();
int SuitPictureHeight();

size_t SuitWorn(size_t fighter);
/* The outfit (1 to 16, as the player counts them) a favourite is, or 0 */
int SuitOutfit(size_t fighter, size_t suit);
size_t SuitFavourites(size_t fighter);
/* Kept in settings.ini; in the game from the next time the fighter is loaded */
void WearSuit(size_t fighter, size_t suit);
/* False: there are kMostFavourites already */
bool MarkSuit(size_t fighter, size_t suit, bool favourite);

} // namespace sc2

extern "C" {
#endif

/* Nonzero when the character's outfits are the wardrobe's */
int sc2_suits_character(uint32_t character);
/* The /4 row to load for an outfit, its suit put there first; 0: the game's own, for *outfit (which may change) */
uint32_t sc2_suits_row(uint32_t character, uint32_t *outfit);

#ifdef __cplusplus
}
#endif
#endif
