/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A fighter's voice, English or Japanese, chosen apart from the game's own Voice option.

   The option is one number (LANGUAGE: 1 English, 0 Japanese), which the game reads each time it loads or plays
   something of a fighter that has both (HAS_BOTH, by character: 17 of them). Each reader is about one fighter, so here
   the number is that fighter's while the reader runs, and the game's again after it:

   - 0x47440, a costume's row of root.olk's /4: the English ones are 8 after the Japanese, and differ only in the
     fighter's sounds (parts 4, 5, 6 and 12). sc2_hooks.c wraps it; the fighter takes its character's choice there,
     and keeps it until it is loaded again, so what is played always goes with what is loaded.
   - 0xEFF70, a bank of its lines (intro, win pose, story; rows 0x1E to 0x20, English 4 after), and 0xF0210, the same
     for the profile viewer. The game keeps (BANKS) which bank each player has, by character and number alone, so a
     fighter that changes its voice has that forgotten.
   - 0xEC8B0, 0xEC8E0, 0xEC950 and 0xEECD0: which line is which, and how long.
   - 0xDACA0, a script's question (one is which language the voices are in): sc2_bonus_fighters.c wraps it and 0xEFF70.
   - 0x80FA0, the profile viewer: the lists of lines and the actors' names.
   - 0xF05E0, a bank by character: the title screen's.
   - 0x529A0, the scene before Arcade's destined battle: one pack for its two fighters, a pair (/4 7 + the pair,
     English 16 after), with the bank of each (parts 7 and 8, the lower character first). The pack is the player's
     fighter's; when the other speaks the other language its bank is read from the other pack, as it is given to the
     sound (0xEDE70).

   Only the announcer, the options' screen and what belongs to no fighter are left to the game's option. An online
   match is too: both games must load the same. */
#include "sc2_hooks.h"
#include "sc2_fighter.h"
#include "sc2_voices.h"
#include "kernel_abi.h"

#include <stdio.h>

extern void sub_000529A0(void);
extern void sub_00080FA0(void);
extern void sub_000EC8B0(void);
extern void sub_000EC8E0(void);
extern void sub_000EC950(void);
extern void sub_000EDE70(void);
extern void sub_000EECD0(void);
extern void sub_000F0210(void);
extern void sub_000F05E0(void);

enum {
    LANGUAGE = 0x00398A88u,
    HAS_BOTH = 0x0019F474u,      /* u8 a character */
    BANKS = 0x003E57D8u,         /* a player's bank: character << 8 | number, or -1 */
    PLAYER = 0x00398A08u,        /* the player's fighter, as the last fights and the profile viewer have it */
    OTHER = 0x00398A04u,
    REGION = 0x003984CCu,        /* 2 MB, where the scene's pack is at +0x31000 (0xA0000 at most) */
    FREE = 0x180000u, FREE_SIZE = 512u * 1024u,
    CHARACTERS = 4u, PAIRS = 7u, PAIRS_ENGLISH = 16u,   /* root.olk's /4 and its rows */
};

int sc2_voice_choice[SC2_VOICE_CHARACTERS];
static uint32_t taken[2];        /* (each player's fighter's choice) */
static uint32_t game_language;   /* (the option's own, while LANGUAGE is a fighter's) */
static int inside;

/* A match online, or a game started for one (its first fighters are loaded before it begins) */
static int online(void)
{
    static int met;
    if (sc2_net_live) met = 1;
    return sc2_net_live || (sc2_net_seeded && !met);
}

static uint32_t choice_of(uint32_t character)
{
    if (character >= SC2_VOICE_CHARACTERS || online() || *(const uint8_t *)recomp_memory(HAS_BOTH + character, 1u) == 0u)
        return SC2_VOICE_GAME;
    return (uint32_t)sc2_voice_choice[character];
}

static uint32_t player_of(uint32_t fighter) { return (fighter - SC2_FIGHTER_RECORD) / SC2_FIGHTER_STRIDE; }

static uint32_t option(void) { return inside ? game_language : *recomp_memory_u32(LANGUAGE); }

static uint32_t language_of(uint32_t choice)
{
    return choice == SC2_VOICE_ENGLISH ? 1u : choice == SC2_VOICE_JAPANESE ? 0u : option();
}

static uint32_t fighter_choice(uint32_t fighter)
{
    const uint32_t player = player_of(fighter);
    return player < 2u && !sc2_net_live ? taken[player] : SC2_VOICE_GAME;
}

static uint32_t begin(uint32_t choice)
{
    uint32_t *const language = recomp_memory_u32(LANGUAGE);
    const uint32_t before = *language, now = language_of(choice);
    if (inside++ == 0) game_language = before;
    *language = now;
    return before;
}

uint32_t sc2_voices_begin(uint32_t fighter) { return begin(fighter_choice(fighter)); }
uint32_t sc2_voices_begin_character(uint32_t character) { return begin(choice_of(character)); }

void sc2_voices_end(uint32_t before)
{
    --inside;
    *recomp_memory_u32(LANGUAGE) = before;
}

int sc2_voices_take(uint32_t player, uint32_t character)
{
    if (player >= 2u) return 0;
    const uint32_t choice = choice_of(character);
    if (choice == taken[player]) return 0;
    taken[player] = choice;
    *recomp_memory_u32(BANKS + 4u * player) = 0xFFFFFFFFu;
    fprintf(stderr, "recomp sc2: player %u's fighter (%u) speaks %s\n", player + 1u, character,
            choice == SC2_VOICE_ENGLISH ? "English" : choice == SC2_VOICE_JAPANESE ? "Japanese" : "as the game's option says");
    return 1;
}

int sc2_voices_english(uint32_t character) { return language_of(choice_of(character)) == 1u; }

uint32_t sc2_voices_state(void) { return taken[0] | taken[1] << 8; }
void sc2_voices_state_set(uint32_t state)
{
    taken[0] = state & 0xFFu;
    taken[1] = state >> 8 & 0xFFu;
}

static uint32_t argument(uint32_t n) { return *recomp_memory_u32(recomp_runtime.registers.esp + 4u + 4u * n); }

/* (fighter, ...): its first argument */
#define FOR_FIGHTER(name, routine) \
    static void name(void) \
    { \
        const uint32_t before = sc2_voices_begin(argument(0)); \
        routine(); \
        sc2_voices_end(before); \
    }
FOR_FIGHTER(speaks_english, sub_000EC8B0)
FOR_FIGHTER(line_shown, sub_000EC950)
FOR_FIGHTER(line_plays, sub_000EECD0)
FOR_FIGHTER(viewer_bank, sub_000F0210)

/* 0xEC8E0(esi: fighter; eax, ebx: a line) */
static void line_number(void)
{
    const uint32_t before = sc2_voices_begin(recomp_runtime.registers.esi);
    sub_000EC8E0();
    sc2_voices_end(before);
}

/* 0x80FA0(): the profile viewer, a frame of it */
static void profile_viewer(void)
{
    const uint32_t before = sc2_voices_begin(*recomp_memory_u32(PLAYER));
    sub_00080FA0();
    sc2_voices_end(before);
}

/* 0xF05E0(which, place, character): loads one of the banks that are no fighter's; the character matters to 4, 5 and 6 */
static void bank_load(void)
{
    const uint32_t which = argument(0);
    const uint32_t before = begin(which >= 4u && which <= 6u ? choice_of(argument(2)) : SC2_VOICE_GAME);
    sub_000F05E0();
    sc2_voices_end(before);
}

/* 0x529A0(scene): loads a scene of the last fights */
static void scene_load(void)
{
    const uint32_t before = sc2_voices_begin(*recomp_memory_u32(PLAYER));
    sub_000529A0();
    sc2_voices_end(before);
}

/* 0xEDE70(fighter, 2, bank): gives a bank in memory to a fighter. From 0x52B40, as the scene before the destined battle
   starts, the scene's parts 7 and 8 */
static void bank_give(void)
{
    const uint32_t from = *recomp_memory_u32(recomp_runtime.registers.esp), fighter = argument(0);
    const uint32_t part = from == 0x00052C4Cu ? 7u : from == 0x00052C64u ? 8u : 0u;
    const uint32_t player = *recomp_memory_u32(PLAYER), other = *recomp_memory_u32(OTHER);
    if (part != 0u && fighter == other) {
        const uint32_t now = language_of(fighter_choice(player)) == 1u, wanted = language_of(fighter_choice(fighter)) == 1u;
        if (now != wanted) {
            const uint32_t ask[2] = {*recomp_memory_u16(other + 0x58u), *recomp_memory_u16(player + 0x58u)};
            const RecompRegisters saved = recomp_runtime.registers;
            kernel_call_guest(0x000528E0u, ask, 2u);
            const uint32_t pair = recomp_runtime.registers.eax;
            recomp_runtime.registers = saved;
            const uint32_t place = *recomp_memory_u32(REGION) + FREE;
            const size_t size = sc2_disc_part(CHARACTERS, PAIRS + pair + (wanted ? PAIRS_ENGLISH : 0u), part,
                                              recomp_memory(place, FREE_SIZE), FREE_SIZE);
            if (size != 0u) *recomp_memory_u32(saved.esp + 12u) = place;
            fprintf(stderr, "recomp sc2: the scene's part %u in %s: %zu bytes\n", part, wanted ? "English" : "Japanese", size);
        }
    }
    sub_000EDE70();
}

RecompFunction sc2_voices_lookup(uint32_t address)
{
    switch (address) {
    case 0x000529A0u: return scene_load;
    case 0x00080FA0u: return profile_viewer;
    case 0x000EC8B0u: return speaks_english;
    case 0x000EC8E0u: return line_number;
    case 0x000EC950u: return line_shown;
    case 0x000EDE70u: return bank_give;
    case 0x000EECD0u: return line_plays;
    case 0x000F0210u: return viewer_bank;
    case 0x000F05E0u: return bank_load;
    default: return NULL;
    }
}
