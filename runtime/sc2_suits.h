/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The wardrobe: any number of suits for a fighter, kept in suits.pack beside the game's root.olk in place of the disc's
   (--disc-file), of which the player wears one and has kOutfitFavourites more under the outfit button. */
#ifndef SC2_SUITS_H
#define SC2_SUITS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#include "input_model.h"
}
#include <cstddef>
#include <string>
#include <vector>

namespace sc2 {

/* Any number may be favourites; the newest of them are outfits (16: the one worn, the game's three, these) */
constexpr size_t kOutfitFavourites = 12;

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
/* The outfit (1 to 16, as the player counts them) a favourite is, or 0: not one, or older than the newest kOutfitFavourites */
int SuitOutfit(size_t fighter, size_t suit);
bool SuitFavourite(size_t fighter, size_t suit);
size_t SuitFavourites(size_t fighter);
/* Kept in settings.ini; in the game from the next time the fighter is loaded */
void WearSuit(size_t fighter, size_t suit);
void MarkSuit(size_t fighter, size_t suit, bool favourite);

/* Off: every fighter in the game's own outfits, at once, and nothing of this shown; kept in settings.ini ([suits] on) */
bool SuitsOn();
void SetSuitsOn(bool on);
/* On: RB's list and the right stick go through a fighter's favourites alone, every suit for one with none; kept in
   settings.ini ([suits] favourites_only) */
bool SuitFavouritesOnly();
void SetSuitFavouritesOnly(bool only);
/* Every suit in its own colours again; no fighter with a favourite. How many there were. */
size_t ClearSuitColours();
size_t ClearSuitFavourites();

/* Character select's own chooser: a button (White: RB, or Q) opens a fighter's suits beside the grid while the game goes
   on, and the fighter puts each on as it is chosen. SuitsPad takes the player's controls while it is open (call with
   each read of them); SuitsPanel says what to show, false for nothing. */
struct SuitsList {
    static constexpr int kRows = 13;
    int rows = 0, at = 0;         /* (rows shown, and which is the one worn) */
    std::string title, row[kRows], foot;
    bool edge = false;            /* (in a fight: at the screen's side, clear of the fighters) */
    bool favourite[kRows] = {};
    bool wheel = false;           /* (the suit's colours in place of the list: Sc2Panel's wheel) */
    float x = 0.0f, y = 0.0f, light = 1.0f;
    unsigned color = 0u;
};
bool SuitsPad(uint32_t port, RecompInputGamepad *gamepad, bool sampled);
bool SuitsPanel(int player, SuitsList &list, std::string &hint);
/* In a fight: the suit is put on at once (the fighter is gone for the few frames its costume takes to load). True when a
   fight is on and one of its fighters is that one. Also by the right stick (SuitsPad): left and right the player's own
   fighter's, up and down the other's; held it runs through the list, the suit stopped at is put on, and the stick's
   click makes it a favourite. */
bool WearSuitNow(size_t fighter, size_t suit);

} // namespace sc2

extern "C" {
#endif

/* Nonzero when the character's outfits are the wardrobe's */
int sc2_suits_character(uint32_t character);
/* The /4 row to load for an outfit, its suit put there first; 0: the game's own, for *outfit (which may change) */
uint32_t sc2_suits_row(uint32_t character, uint32_t *outfit);

/* Nonzero when `player`'s fighter is to be loaded again: another suit was put on since it was. *outfit becomes 0 (the
   one worn) when the player chose the suit on character select while on another outfit. */
/* A press the game gave a side's cursor on character select (0x6B000's: 0x40 A; it gives none to a side whose fighter is
   chosen) */
void sc2_suits_cursor_pressed(uint32_t player, uint32_t pressed);
int sc2_suits_changed(uint32_t player, uint32_t character, uint32_t *outfit);
/* In a fight, once a frame for each fighter's record: starts its costume's load again when another suit was put on. */
void sc2_suits_fight(uint32_t record);
int sc2_suits_browsing(void);

#ifdef __cplusplus
}
#endif
#endif
