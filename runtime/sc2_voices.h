/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A fighter's voice, English or Japanese, chosen apart from the game's own Voice option (sc2_voices.c). */
#ifndef SC2_VOICES_H
#define SC2_VOICES_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { SC2_VOICE_GAME, SC2_VOICE_JAPANESE, SC2_VOICE_ENGLISH };
/* The choice for each character (the menu's Voices page), which a fighter takes as it is loaded */
enum { SC2_VOICE_CHARACTERS = 33 };
extern int sc2_voice_choice[SC2_VOICE_CHARACTERS];

/* The player's fighter is loaded, or about to be: it takes its character's choice. Whether that is another than it had:
   what it has loaded is then to be loaded again */
int sc2_voices_take(uint32_t player, uint32_t character);
/* Whether a fighter loaded now speaks English, by its character's choice */
int sc2_voices_english(uint32_t character);

/* Around a routine of the game that reads the voices' language for one fighter (its record), or for a character: the
   language is the fighter's until sc2_voices_end, which takes what the begin gave */
uint32_t sc2_voices_begin(uint32_t fighter);
uint32_t sc2_voices_begin_character(uint32_t character);
void sc2_voices_end(uint32_t before);

/* What the two fighters took, for a save state (Sc2HostState) */
uint32_t sc2_voices_state(void);
void sc2_voices_state_set(uint32_t state);

/* A part of a numbered pack (u32 count, where each part starts and the last ends) in the game's root.olk, or the file
   in its place, by its container and entry there: its size, 0 when it isn't there or is over `room` (sc2_pictures.cpp) */
size_t sc2_disc_part(uint32_t container, uint32_t entry, uint32_t part, void *to, size_t room);

#ifdef __cplusplus
}
#endif

#endif
