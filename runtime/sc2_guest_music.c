/* The Legend of Zelda's music for Link, as the GameCube plays it: the theme, and the item jingle when he wins.

   0xF0360(request) starts the music: the request's low byte (1 to 16: a stage's music, else drawn), 4 the destined
   battle's (its track by the final boss's form for the pair, 0x528E0: 0x37-0x39, or 0x1E), 0x8026 and others their
   own. It plays the track it picks from bgm.afs with ADXT_StartAfs (0x10C860, on the handle at 0x604630).
   The GameCube's (0x8007E660) is the same, then, before it plays, puts its track 66 (the theme) in the track's place
   when Link fights, by the mode ([0x398940 + 0x1E], or 3 when [+0x12] is set; the fighters at [+0xC4] and [+0xC8],
   the second the player's own in the one-player modes, their characters at +0x62):
     Arcade (1): the player is Link in a destined battle (0x52E70 here, 0x800B5CC8 there);
     modes 2 (Time Attack), 6 (Survival), 7 and 14: the player is Link and the request's low byte is 1;
     modes 3, 8, 10 and 12: either player is Link and the request's low byte is 1;
     the Exhibition Theater (9) and Character Profiles (15): either fighter is Link, whatever the request. These two look
       at the fighters' records themselves (0x8034D4C0, 0x210A0 each; 0x399220 and 0x10E60 here) and at whether each is
       in use (+0x74): the one not shown keeps the last fight's character.
   Two requests are played before that choice: 0x8026, as Inferno appears, is always its own track (0x26), and 4 is the
   destined battle's.
   The Xbox's bgm.afs has no such track (its tracks from 65 on are the GameCube's from 67), and its destined battle
   for Link's form (9) takes the default, 0x1E. The guests' file has the GameCube's track (guest/build.h,
   LINK_THEME_TRACK); here the same choice plays it from guest memory (ADXT_StartMem2, 0x10C930) where the
   GameCube's plays its track, the rest as the original does.

   0x359E0(the winner) starts the winner's music, track 6 unless the fight ended another way ([0x39894E] 11: 0x19, 13:
   0x18), or, in Weapon Master ([0x39894A] set), by the mission's result ([0x398114] 0: 0x19, 1: 0x18, 2: 0x42, 4: 6, others
   leave it). The GameCube's (0x8008C4CC, and again at 0x8008C5A4 and 0x8008C770) has its track 65, the jingle, in 6's
   place when the winner is Link, before Weapon Master's choice. */
#include "sc2_hooks.h"
#include "sc2_guest.h"
#include "sc2_fighter.h"
#include "kernel_abi.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

extern void sub_000F0360(void);
extern void sub_000359E0(void);
extern uint32_t recomp_kernel_allocate_pool(uint32_t size);

enum {
    STATE = 0x00398940u,     /* the mode at +0x1E, the players at +0xC4 and +0xC8 */
    ADXT_HANDLE = 0x00604630u,
    INFERNO_APPEARS = 0x8026u,
    LINK = 27u,
};

/* A track's copy in guest memory, once it has played */
typedef struct {
    uint32_t at, size;
} Track;
static Track theme_track, win_track;

static uint32_t call_guest(uint32_t address, const uint32_t *args, unsigned count)
{
    const RecompRegisters saved = recomp_runtime.registers;
    kernel_call_guest(address, args, count);
    const uint32_t result = recomp_runtime.registers.eax;
    recomp_runtime.registers = saved;
    return result;
}

static bool is_link(uint32_t player_slot)
{
    const uint32_t player = *recomp_memory_u32(STATE + player_slot);
    return player != 0u && *(const int16_t *)(const void *)recomp_memory(player + 0x62u, 2u) == (int16_t)LINK;
}

/* Whether a fighter now shown is Link */
static bool link_shown(void)
{
    for (uint32_t i = 0; i < 2u; ++i) {
        const uint32_t fighter = SC2_FIGHTER_RECORD + i * SC2_FIGHTER_STRIDE;
        if (*recomp_memory_u32(fighter + 0x74u) != 0u
            && *(const int16_t *)(const void *)recomp_memory(fighter + 0x62u, 2u) == (int16_t)LINK) return true;
    }
    return false;
}

static bool theme_wanted(uint32_t request)
{
    if (!sc2_guest_loaded(LINK) || request == INFERNO_APPEARS) return false;
    uint32_t mode = (uint32_t)(int32_t) * (const int16_t *)(const void *)recomp_memory(STATE + 0x1Eu, 2u);
    if (*recomp_memory(STATE + 0x12u, 1u) != 0u) mode = 3u;
    const bool first = (request & 0xFFu) == 1u;
    const bool player = is_link(0xC8u), either = player || is_link(0xC4u);
    switch (mode) {
    case 1: return player && call_guest(0x52E70u, NULL, 0u) != 0u;
    case 2: case 6: case 7: case 14: return player && first;
    case 3: case 8: case 10: case 12: return either && first;
    case 9: case 15: return link_shown();
    default: return false;
    }
}

/* Plays one of the guests' file's tracks from guest memory, as 0xF05A0 and 0xF0360 do one of bgm.afs; false for no room */
static bool play(Track *track, const uint8_t *adx, uint32_t size)
{
    if (track->at == 0u) {
        const uint32_t at = recomp_kernel_allocate_pool(size);
        if (at == 0u) {
            fprintf(stderr, "recomp sc2: no room for Link's music (%u bytes)\n", size);
            return false;
        }
        memcpy(recomp_memory(at, size), adx, size);
        *track = (Track){at, size};
    }
    const uint32_t handle = *recomp_memory_u32(ADXT_HANDLE);
    const uint32_t stop[] = {handle, 1u}, start[] = {handle, track->at, track->size}, fade[] = {2u, 0x3F800000u};
    call_guest(0x10AF90u, stop, 2u);
    call_guest(0x10C930u, start, 3u);
    *recomp_memory_u32(0x0055C1DCu) = 2u;
    call_guest(0xEE510u, fade, 2u);
    return true;
}

static void music_start(void)
{
    const uint32_t request = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    uint32_t size = 0u;
    const uint8_t *theme = theme_wanted(request) ? sc2_guest_link_theme(&size) : NULL;
    if (theme == NULL || !play(&theme_track, theme, size)) {
        sub_000F0360();
        return;
    }
    fprintf(stderr, "recomp sc2: music request %#x: Link's theme\n", request);
    recomp_runtime.registers.esp += 4u;   /* (the original's ret) */
}

static bool win_jingle_wanted(uint32_t winner)
{
    if (winner == 0u || !sc2_guest_loaded(LINK)) return false;
    if (*(const int16_t *)(const void *)recomp_memory(winner + 0x58u, 2u) != (int16_t)LINK) return false;
    const uint8_t ending = *recomp_memory(0x0039894Eu, 1u);
    if (ending == 11u || ending == 13u) return false;
    if (*(const int16_t *)(const void *)recomp_memory(0x0039894Au, 2u) == 0) return true;
    const uint32_t result = *recomp_memory_u32(0x00398114u);   /* (Weapon Master's) */
    return result == 3u || result > 4u;
}

static void win_music(void)
{
    const uint32_t winner = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    uint32_t size = 0u;
    const uint8_t *jingle = win_jingle_wanted(winner) ? sc2_guest_link_win(&size) : NULL;
    if (jingle != NULL) {
        const uint32_t volume[] = {0x3F800000u};
        call_guest(0xEE410u, volume, 1u);
        call_guest(0xEE400u, NULL, 0u);
        if (play(&win_track, jingle, size)) {
            fprintf(stderr, "recomp sc2: Link wins: the item jingle\n");
            recomp_runtime.registers.esp += 4u;   /* (the original's ret) */
            return;
        }
    }
    sub_000359E0();
}

RecompFunction sc2_guest_music_lookup(uint32_t address)
{
    switch (address) {
    case 0x000F0360u: return music_start;
    case 0x000359E0u: return win_music;
    default: return NULL;
    }
}
