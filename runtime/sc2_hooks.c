/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Soulcalibur II game hooks: bindings that wrap a converted game function and
   then run it, unlike the library replacements. tools/build_game.py leaves
   the addresses in recomp_sc2_hooks_lookup_manual out of the lifter's
   --manual-functions, so the original bodies stay converted. */
#include "sc2_hooks.h"
#include "kernel_abi.h"
#include "program_manual.h"
#include "sc2_guest.h"
#include "sc2_suits.h"
#include "sc2_voices.h"
#include "sc2_straps.h"
#include "sc2_fit.h"
#include "sc2_mesh.h"
#include "sc2_fighter.h"
#include "sc2_version.h"
#include "scene_freeze_adapter.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint64_t xbox_ReadTimeStampCounter(void);

extern void sub_00090280(void);
extern void sub_00044360(void);
extern void sub_0004E150(void);
extern void sub_0004B420(void);
extern void sub_00036BA0(void);
extern void sub_00036C50(void);
extern void sub_0003BED0(void);
extern void sub_000502A0(void);
extern void sub_0002ABC0(void);
extern void sub_0006A190(void);
extern void sub_0006B000(void);
extern void sub_000331B0(void);
extern void sub_0002ED80(void);
extern void sub_0002EC90(void);
extern void sub_000569B0(void);
extern void sub_00032630(void);
extern void sub_00029E50(void);
extern void sub_000566F0(void);
extern void sub_00036A70(void);
extern void sub_00036A40(void);
extern void sub_000F1390(void);
extern void sub_000D24F0(void);
extern void sub_000D29A0(void);
extern void sub_000D2C90(void);
extern void sub_000569F0(void);
extern void sub_000DCFA0(void);
extern void sub_000DD5B0(void);
extern void sub_000528E0(void);
extern void sub_0001C2B0(void);
extern void sub_00145A40(void);
extern void sub_000344D0(void);
extern void sub_0002A350(void);
extern void sub_000DE480(void);
extern void sub_00056A00(void);
extern void sub_00055010(void);
extern void sub_00046550(void);
extern void sub_00146610(void);
extern void sub_0006A6E0(void);
extern void sub_00056250(void);
extern void sub_000523A0(void);
extern void sub_00053B40(void);
extern void sub_000F3F90(void);
extern void sub_000594D0(void);
extern void sub_00052B40(void);
/* memmove (0x146610; memcpy calls it too): the C library's, copied natively. Its last bytes go through small jump
   tables, and on the European disc (0x14B810) the lift lost the arm for none left (the table at 0x14BAA8 reads from
   -7 to 0 and slot 0 was not found), so a copy ending on a whole dword stopped the game ("unresolved indirect call
   to 0x0014baef", in Arcade and Survival as fighters attacked). */
static void memory_move(void)
{
    const uint32_t esp = recomp_runtime.registers.esp;
    const uint32_t to = *recomp_memory_u32(esp + 4u), from = *recomp_memory_u32(esp + 8u),
                   count = *recomp_memory_u32(esp + 12u);
    uint8_t *const out = recomp_memory_ram(to, count), *const in = recomp_memory_ram(from, count);
    if (count != 0u && (out == NULL || in == NULL)) {
        sub_00146610();   /* (memory the runtime watches: the game's own copy) */
        return;
    }
    if (count != 0u) memmove(out, in, count);
    recomp_runtime.registers.eax = to;
    recomp_runtime.registers.esp += 4u;   /* the original's ret (cdecl: the caller pops the arguments) */
}
extern void sub_000843B0(void);
/* Chest movement (Graphics): how far the fighters' chest joints swing, as a multiple of the game's own.
   0x843B0 (thiscall, the matrices of the fighter's joints) moves one swinging joint (hair, cloth, chest) a frame: its
   spring keeps its own state (+0x60 on), then the joint's matrix is made to point at it. The matrix alone is turned
   further from (or nearer to) where the joint rests, so the spring runs as ever and 1 is the game's own to the bit.
   The object doesn't name its joint, so theirs are known by where they sit (+0x10) and their length (+0x54): a pair
   sits alike on the two sides, y (or z, hung from the lower trunk) turned about. */
float sc2_chest_motion = 1.0f;
float sc2_chest_size = 1.0f;
/* 0 or 1, the side of the chest, or -1: another joint */
static int chest_joint(const float *at, float length)
{
    static const struct { float at[3], length; int across; } joints[] = {
        {{0.12506f, 0.04026f, -0.14878f}, 0.27360f, 1}, {{0.10294f, 0.04629f, -0.13724f}, 0.25619f, 1},   /* Taki */
        {{0.12564f, 0.01833f, -0.11799f}, 0.24458f, 1}, {{0.09985f, 0.04490f, -0.13312f}, 0.24850f, 1},   /* Sophitia */
        {{0.11433f, 0.01297f, -0.11608f}, 0.22358f, 1}, {{0.11531f, 0.03408f, -0.14413f}, 0.26265f, 1},   /* Cassandra */
        {{0.08626f, -0.07996f, 0.07535f}, 0.23523f, 2}, {{0.10575f, 0.03523f, -0.12077f}, 0.23523f, 1},   /* Xianghua */
        {{0.04850f, 0.01601f, -0.13483f}, 0.24250f, 1},                                                  /* Mina */
        {{0.05150f, 0.01699f, -0.14317f}, 0.28840f, 1},                                                  /* Ivy */
        {{0.26388f, 0.03853f, -0.21457f}, 0.43460f, 1}, {{0.17280f, -0.23745f, 0.14748f}, 0.46864f, 2},   /* Astaroth */
        {{0.18894f, -0.23860f, 0.15332f}, 0.53266f, 2},                                                  /* Berserker */
    };
    for (size_t i = 0; i < sizeof joints / sizeof *joints; ++i) {
        const int across = joints[i].across, other = 3 - across;
        if (fabsf(at[0] - joints[i].at[0]) < 2e-4f && fabsf(at[other] - joints[i].at[other]) < 2e-4f &&
            fabsf(fabsf(at[across]) - fabsf(joints[i].at[across])) < 2e-4f && fabsf(length - joints[i].length) < 2e-4f)
            return at[across] < 0.0f;
    }
    return -1;
}
/* The chest joints of the fighters being moved, by the matrices they are in: for the size (skin_pose). One not moved again
   within a few frames of the others is forgotten (another fighter's matrices are there now); a pause moves none. */
enum { CHESTS = 8 };
static struct { uint32_t matrices, moved; int joints[2]; uint8_t hangs[256]; } chests[CHESTS];   /* (hangs: a swinging joint's parent) */
static uint32_t swings;
static int chest_of(uint32_t matrices)
{
    int at = 0;
    for (int i = 0; i < CHESTS; ++i) {
        if (chests[i].matrices == matrices) { at = i; break; }
        if (swings - chests[i].moved > swings - chests[at].moved) at = i;
    }
    if (chests[at].matrices != matrices) {
        chests[at].matrices = matrices;
        chests[at].joints[0] = chests[at].joints[1] = -1;
        memset(chests[at].hangs, 0xff, sizeof chests[at].hangs);
    }
    chests[at].moved = swings;
    return at;
}
static void swing_update(void)
{
    const uint32_t object = recomp_runtime.registers.ecx;
    const uint32_t matrices = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    const float strength = sc2_chest_motion;
    sub_000843B0();
    ++swings;
    if ((strength == 1.0f && sc2_chest_size == 1.0f) || sc2_net_live) return;
    const uint8_t *const o = recomp_memory_ram(object, 0x80u);
    if (o == NULL) return;
    float at[3], q[4], length;
    memcpy(at, o + 0x10, sizeof at);
    memcpy(&length, o + 0x54, sizeof length);
    int16_t joint, parent;
    memcpy(&joint, o + 0x20, 2);
    memcpy(&parent, o + 0x22, 2);
    if (joint < 0 || joint > 0xff || parent < 0 || parent >= 0xff) return;
    const int whose = chest_of(matrices), side = chest_joint(at, length);
    chests[whose].hangs[joint] = (uint8_t)parent;
    if (side < 0) return;
    chests[whose].joints[side] = joint;
    if (strength == 1.0f) return;
    float *const m = (float *)recomp_memory_ram(matrices + (uint32_t)joint * 64u, 64u);
    const float *const p = (const float *)recomp_memory_ram(matrices + (uint32_t)parent * 64u, 64u);
    if (m == NULL || p == NULL) return;
    /* Where the joint's own axis (its first row) points at rest: the rest turn (+0x30, x y z w), then the parent's */
    memcpy(q, o + 0x30, sizeof q);
    const float r[3] = {1.0f - 2.0f * (q[1] * q[1] + q[2] * q[2]), 2.0f * (q[0] * q[1] + q[2] * q[3]),
                        2.0f * (q[0] * q[2] - q[1] * q[3])};
    float rest[3];
    for (int i = 0; i < 3; ++i) rest[i] = r[0] * p[i] + r[1] * p[4 + i] + r[2] * p[8 + i];
    float axis[3] = {rest[1] * m[2] - rest[2] * m[1], rest[2] * m[0] - rest[0] * m[2], rest[0] * m[1] - rest[1] * m[0]};
    const float sine = sqrtf(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    const float angle = atan2f(sine, rest[0] * m[0] + rest[1] * m[1] + rest[2] * m[2]);
    if (!(sine > 1e-5f) || !isfinite(angle)) return;
    const float most = 0.7f;   /* (as far as it goes, unless the game's own swing is further) */
    float wanted = angle * strength;
    if (strength > 1.0f && wanted > most) wanted = angle > most ? angle : most;
    const float turn = wanted - angle, c = cosf(turn), s = sinf(turn);
    for (int i = 0; i < 3; ++i) axis[i] /= sine;
    for (int row = 0; row < 3; ++row) {
        float *const v = m + 4 * row;
        const float along = (axis[0] * v[0] + axis[1] * v[1] + axis[2] * v[2]) * (1.0f - c);
        const float turned[3] = {v[0] * c + (axis[1] * v[2] - axis[2] * v[1]) * s + axis[0] * along,
                                 v[1] * c + (axis[2] * v[0] - axis[0] * v[2]) * s + axis[1] * along,
                                 v[2] * c + (axis[0] * v[1] - axis[1] * v[0]) * s + axis[2] * along};
        memcpy(v, turned, sizeof turned);
    }
}
extern void sub_0004A090(void);
/* rand (0x145A40). Online, the calls from 0x140730 and 0x141840 (sound and effects, run as often as the host's
   audio and timing have them, so not as often on both machines) draw from a state of their own, so that the
   game's numbers stay alike on both. */
static uint32_t own_rand_state = 1u;
static void rand_hook(void)
{
    const uint32_t from = *recomp_memory_u32(recomp_runtime.registers.esp);
    if (sc2_net_seeded && (from == 0x00141032u || from == 0x00141983u)) {
        own_rand_state = own_rand_state * 0x343fdu + 0x269ec3u;
        recomp_runtime.registers.eax = (own_rand_state >> 16) & 0x7fffu;
        recomp_runtime.registers.esp += 4u;
        return;
    }
    sub_00145A40();
}

void sc2_host_state_get(Sc2HostState *state)
{
    state->net_reads = sc2_net_reads;
    state->own_rand = own_rand_state;
    state->voices = sc2_voices_state();
}

void sc2_host_state_set(const Sc2HostState *state)
{
    sc2_net_reads = state->net_reads;
    own_rand_state = state->own_rand;
    sc2_voices_state_set(state->voices);
}

/* 0x4E150(pick), as the title screen loads: with -1 it draws at random what the title and the character select load
   beside the rest ([0x398762], 0 for nothing). The draw is at boot, before a match online shares its random numbers, so
   the two games could load different things and came apart as the character select began: online it is always 0. */
static void title_pick(void)
{
    uint32_t *const pick = recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    if (sc2_net_seeded && *pick == 0xffffffffu) *pick = 0u;
    sub_0004E150();
}

/* 0x44360(player), called by the fighter setup at 0x47A09 just after its
   per-character switch has set the fighter's weapon-bone modes (+0xb54, nine
   bytes; esi is the fighter). The guest's own modes go in before it runs
   (sc2_guest.cpp). */
static void weapon_bones_set(void)
{
    const uint32_t esp = recomp_runtime.registers.esp;
    if (*recomp_memory_u32(esp) == 0x00047a0eu)
        sc2_guest_weapon_bones(*recomp_memory_u32(esp + 4u), recomp_runtime.registers.esi);
    sub_00044360();
}

/* 0x4B420(player): changes Soul Edge's and Soul Calibur's shape in the pose just made, once a frame (0x4C7BE) and once a
   replayed frame (0x4D120, the fight's step 4), where the GameCube's program also hides the items Link isn't using. A
   replayed frame's pose is the last one by then (+0x27d4), the next being the current one (+0x27d0) already. */
static void weapon_shape(void)
{
    const uint32_t player = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    const bool replay = *recomp_memory_u32(0x00398B28u) == 4u;
    sc2_guest_item_weapons(player, *recomp_memory_u32(player + SC2_FIGHTER_FIELD(replay ? 0x27D4u : 0x27D0u)));
    sub_0004B420();
    if (!replay) sc2_suits_fight(player);   /* (the wardrobe: another suit in the fight) */
}

/* 0x36BA0(frame, player) and 0x36C50(frame, player): a player's state into a replay's frame, and back out of it. */
static void replay_state(void (*original)(void), bool record)
{
    const uint32_t esp = recomp_runtime.registers.esp;
    const uint32_t frame = *recomp_memory_u32(esp + 4u), player = *recomp_memory_u32(esp + 8u);
    original();
    sc2_guest_replay_stance(player, frame, record);
}
static void replay_record(void) { replay_state(sub_00036BA0, true); }
static void replay_play(void) { replay_state(sub_00036C50, false); }

/* The movie scene's update (0x90280, thiscall). It asks its player for the
   status (vtable +0x20); 3, finished, sets the done flag at +0xfc, and with
   that flag set the update calls 0x90260(1) and the scene ends. --skip-intro
   sets the flag on the first update of the first movie scene after boot, the
   opening, so it ends the way a finished movie does. Later movies (attract,
   endings) play. The opening cannot be skipped with Start on this boot path
   (the game enumerates controllers only once its menus run), so a press seen
   by the host (sc2_menu.cpp) sets the flag too: any movie skips. */
static void movie_scene_update(void)
{
    static bool opening_done;
    const uint32_t scene = recomp_runtime.registers.ecx;
    if (recomp_skip_intro && !opening_done) {
        opening_done = true;
        *recomp_memory_u32(scene + 0xfcu) = 1u;
        fprintf(stderr, "recomp sc2: opening movie skipped\n");
    }
    /* (a press skips any movie, the opening's at boot too: sc2_menu.cpp) */
    if (sc2_movie_skip) {
        sc2_movie_skip = 0;
        *recomp_memory_u32(scene + 0xfcu) = 1u;
        fprintf(stderr, "recomp sc2: movie skipped\n");
    }
    /* The picture's size (0x8FCD0, from the update's 0x90080 every frame) by the display's mode byte 0x38F909, its
       widescreen byte 0x38F908 and, in the progressive mode, the word 0x38F90C (set with widescreen) that fits the
       picture to the area's height instead of its width. The movies are 640x368 MPEG with NTSC pixels (taller than
       wide), and only the progressive mode (2) with the word clear draws them so: 15/14 taller, 394 lines of 480, as
       an Xbox shows them. The mode we boot with (0) drew 368 lines, a little flat, and with widescreen on the game
       left the picture its whole 640x448 area, a 4:3-shown frame of it far too tall and narrow (Discord: "Opening
       FMV uses incorrect aspect ratio"); the word set too, it is 726 wide, past the screen's edges. The movie scene
       is shown 4:3 either way (d3d8_adapter.c scene_wide), so it is drawn as the 4:3 progressive game draws it,
       the three put back after. */
    uint8_t *const display = (uint8_t *)recomp_memory(0x0038f908u, 6u);
    uint8_t kept[6];
    memcpy(kept, display, sizeof kept);
    display[0] = 0u;
    display[1] = 2u;
    display[4] = display[5] = 0u;
    sub_00090280();
    memcpy(display, kept, sizeof kept);
}

/* 0x3BED0, the fight setup (cdecl): mode, mode, kind, then per player id,
   costume, flag, then the stage. The attract demo (0x4E840) calls it from
   0x4E8DF with two fighters of its own choosing and the first one's home
   stage. RECOMP_QUICK_MATCH="P1:C1:P2:C2[:STAGE]" (runner --quick-match)
   replaces those, so a test reaches a chosen fight on the title screen's
   first demo: character ids as in the select grid's cells (Link 27,
   Heihachi 28, Spawn 29), costumes from 0. */
static void fight_setup(void)
{
    const uint32_t esp = recomp_runtime.registers.esp;
    const char *quick = getenv("RECOMP_QUICK_MATCH");
    if (quick && *recomp_memory_u32(esp) == 0x0004e8e4u) {
        int v[5] = {-1, -1, -1, -1, -1};
        const int n = sscanf(quick, "%d:%d:%d:%d:%d", &v[0], &v[1], &v[2], &v[3], &v[4]);
        if (n >= 4) {
            *recomp_memory_u32(esp + 0x10u) = (uint32_t)v[0];
            *recomp_memory_u32(esp + 0x14u) = (uint32_t)v[1];
            *recomp_memory_u32(esp + 0x1cu) = (uint32_t)v[2];
            *recomp_memory_u32(esp + 0x20u) = (uint32_t)v[3];
            if (n == 5) *recomp_memory_u32(esp + 0x28u) = (uint32_t)v[4];
            fprintf(stderr, "recomp sc2: quick match %d/%d vs %d/%d on stage %d\n", v[0], v[1], v[2], v[3],
                    (int)*recomp_memory_u32(esp + 0x28u));
        }
    }
    sub_0003BED0();
}

uint32_t sc2_scene;
uint32_t sc2_scene_switches;
int sc2_movie_skip;

/* 0x502A0(scene, fade): asks for the next scene ([0x398704]); the main loop
   switches to it once the fade is done. */
static void scene_switch(void)
{
    const uint32_t esp = recomp_runtime.registers.esp;
    /* The Arcade ending (scene 13, after the last fight) for the bonus fighters, who have none: it is left out, and the
       game goes on to the scene the ending ends with (15, 0x4F160). (The ending scene's mode 16 plays it over and over;
       there arcade_ending, below, ends it at once.) */
    if (*recomp_memory_u32(esp + 4u) == 13u && *(const uint16_t *)recomp_memory(0x0039895Eu, 2u) != 16u) {
        const uint32_t record = *recomp_memory_u32(0x00398A08u);
        const int16_t character = record ? *(const int16_t *)recomp_memory(record + 0x58u, 2u) : 1;
        if (character >= 30 && character <= 32) *recomp_memory_u32(esp + 4u) = 15u;
    }
    sc2_scene = *recomp_memory_u32(esp + 4u);
    ++sc2_scene_switches;
    fprintf(stderr, "recomp sc2: scene %u\n", sc2_scene);
    sub_000502A0();
}

/* 0x2ABC0(sprite), the menus' sprite draw. */
static void sprite_draw(void)
{
    const uint32_t sprite = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    /* (the free camera's clean view leaves out the menus' sprites too: the Museum's profile viewer draws its caption
       strip with them, outside the 2D layer) */
    if (recomp_scene_freeze_overlay_hidden()) {
        recomp_runtime.registers.esp += 4u;   /* the original's ret */
        return;
    }
    sub_0002ABC0();
}

/* 0x6A190(position, cell): a select cell's place, x = its column x a column's width (0x17774C) plus the grid's
   left; y by its row. With a guest in the fifth column the grid is half a column wider on the right than the
   panel the game centres, so every cell goes half a column left (the panel too, sprite_draw): the grid centred,
   clear of player 2's model. The cursor and the 1P/2P marks follow the cells. */
static void cell_place(void)
{
    const uint32_t position = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    const uint32_t cell = *recomp_memory_u32(recomp_runtime.registers.esp + 8u);
    sub_0006A190();
    if (!sc2_guest_fifth_column()) return;
    float *f = (float *)recomp_memory(position, 4u), step;
    memcpy(&step, recomp_memory(0x0017774Cu, 4u), 4u);
    *f -= step * 0.5f;
    /* (with the grid in rows of five, Random, cell 26 in the second column, stands alone under the middle one) */
    if (cell == 26u && sc2_select_grid_balanced()) *f += step;
}



/* 0x6A6E0, a select cell's frame (thiscall: ECX the cell; its state at +0x7C, its place in the grid at +0x78, its x
   offset at +0x54). As the select screen closes each card leaves (state 5, its progress at +0x60 rising by the frame
   time [0x373F48] a 40th): the first four columns slide off the screen, 12.5 a frame time, and stop (6) once the
   progress is past 1; the fifth column's turn in place and never stop, which on the Xbox's own grid stays out of sight
   behind player 2's fighter. With the grid in rows of five the cells stand half a column left (cell_place), so the
   fifth column's card of a character both players chose (the one card still drawn) went on turning beside player 2's
   fighter on the stage select. Those slide off to the right too, as the third and fourth columns' do, and stop. */
static void cell_frame(void)
{
    const uint32_t cell = recomp_runtime.registers.ecx;
    sub_0006A6E0();
    if (!sc2_select_grid_balanced() || *recomp_memory_u32(cell + 0x7cu) != 5u ||
        *recomp_memory_u32(cell + 0x78u) % 5u != 4u) return;
    float progress, x, step;
    memcpy(&progress, recomp_memory(cell + 0x60u, 4u), 4u);
    memcpy(&x, recomp_memory(cell + 0x54u, 4u), 4u);
    memcpy(&step, recomp_memory(0x00373f48u, 4u), 4u);
    x += step * 12.5f;
    memcpy(recomp_memory(cell + 0x54u, 4u), &x, 4u);
    if (progress > 1.0f) *recomp_memory_u32(cell + 0x7cu) = 6u;
}

/* 0x6B000(player, pressed), a select cursor's move (thiscall: the cursor's cell at +8, the cells it may take +4 to
   +6, live while +0x14). Up and Down go five cells (a column), Left and Right one (a row), each wrapping and passing
   over empty and locked cells. With the grid in rows of five (sc2_guest.cpp, BalanceGrid), Random (cell 26) stands
   alone under the middle column: Down from the lowest character a column has, or Up from the highest, goes to it,
   and from it Up and Down go into the middle column, as on the screen. The cell changes through 0x6B380 (the cells'
   highlights with it), and the original then runs without the vertical press (Left and Right, the cursor's place,
   and its return, by which the caller sounds the move). */
enum { CELL_RANDOM = 26, PAD_UP = 0x2000u, PAD_DOWN = 0x1000u };

static bool cell_open(int cell)
{
    const uint32_t at = *recomp_memory_u32(0x003CA00Cu) + 36u * (uint32_t)cell;
    const int16_t character = *(const int16_t *)recomp_memory(at, 2u);
    const uint32_t check = *recomp_memory_u32(at + 4u);
    if (character == -1) return false;
    if (!check) return true;
    const RecompRegisters saved = recomp_runtime.registers;
    const uint32_t args[2] = {(uint32_t)(int32_t)character, 0u};
    kernel_call_guest(check, args, 2u);
    const bool open = (recomp_runtime.registers.eax & 0xffu) != 0u;
    recomp_runtime.registers = saved;
    return open;
}

/* The first open cell from `cell` on in steps of `step` while in the five rows, or -1 */
static int open_in_column(int cell, int step)
{
    for (; cell >= 0 && cell < 25; cell += step)
        if (cell_open(cell)) return cell;
    return -1;
}

static void cursor_move(void)
{
    const uint32_t esp = recomp_runtime.registers.esp, cursor = recomp_runtime.registers.ecx;
    const uint32_t player = *recomp_memory_u32(esp + 4u), pressed = *recomp_memory_u32(esp + 8u);
    const int16_t *c = (const int16_t *)recomp_memory(cursor + 4u, 0x12u);   /* +4 first, +6 last, +8 cell, +0x14 live */
    if (player < 2u) sc2_suits_cursor_pressed(player, pressed);
    if (!sc2_select_grid_balanced() || !c[8] || c[0] != 0 || c[1] < 29 || !(pressed & (PAD_UP | PAD_DOWN))) {
        sub_0006B000();
        return;
    }
    const int cell = c[2];
    int to = -1;
    if (pressed & PAD_UP)
        to = cell == CELL_RANDOM ? open_in_column(22, -5) : open_in_column(cell - 5, -5) < 0 ? CELL_RANDOM : -1;
    else
        to = cell == CELL_RANDOM ? open_in_column(2, 5) : open_in_column(cell + 5, 5) < 0 ? CELL_RANDOM : -1;
    if (to < 0 || to == cell) {
        sub_0006B000();
        return;
    }
    const RecompRegisters saved = recomp_runtime.registers;
    const uint32_t args[2] = {player, (uint32_t)to};
    kernel_call_guest(0x0006B380u, args, 2u);   /* (thiscall: ECX the cursor, as on entry) */
    recomp_runtime.registers = saved;
    *recomp_memory_u32(esp + 8u) = pressed & ~(uint32_t)(PAD_UP | PAD_DOWN);
    sub_0006B000();
}

uint32_t sc2_net_seed;
int sc2_net_seeded;
int sc2_net_live;
uint64_t sc2_net_reads;
uint64_t sc2_net_clock; /* (what the clock says at the match's first frame) */

/* QueryPerformanceCounter (0x103A75, stdcall, the timestamp counter at 733 MHz). Online, from the match's start
   (sc2_net_live), the game's clock moves on a 60th of a second for each read of the controls, alike on both
   machines: the game times its updates by it (each object's step, in frames). After a match it goes on from there. */
static void query_performance_counter(void)
{
    static uint64_t base, last;
    static int64_t after; /* (after a match: the clock goes on from where the match's left it) */
    const uint32_t out = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    uint64_t now;
    if (sc2_net_live) {
        if (!base) base = sc2_net_clock ? sc2_net_clock : xbox_ReadTimeStampCounter();
        now = base + sc2_net_reads * (733333333ull / 60u);
        last = now;
    } else {
        if (last) { after = (int64_t)(last - xbox_ReadTimeStampCounter()); last = 0; }
        now = xbox_ReadTimeStampCounter() + (uint64_t)after;
    }
    *recomp_memory_u32(out) = (uint32_t)now;
    *recomp_memory_u32(out + 4u) = (uint32_t)(now >> 32);
    recomp_runtime.registers.eax = 1u;
    recomp_runtime.registers.esp += 8u;
}

/* 0x1C2B0(seed): seeds rand (0x145A36, with seed >> 4) and draws seed & 0xfff numbers from it; the game calls it
   once, with a clock (0x103A75), and seeds its Mersenne Twister from rand. Online, both games use the host's seed. */
static void random_seed(void)
{
    if (sc2_net_seeded) {
        *recomp_memory_u32(recomp_runtime.registers.esp + 4u) = sc2_net_seed;
        fprintf(stderr, "recomp sc2: the match's seed %08x\n", sc2_net_seed);
    }
    sub_0001C2B0();
}

/* 0x528E0(id, opponent): which of the final boss's forms (Inferno takes a fighting style from the one it fights:
   its /4 entry 7 + the form, or 23 + it) goes with the opponent's character, by a table of IDs 1-29 (0x52978).
   The guests beside Spawn (27, 28) and bonus fighters (30..32) are not in it and get form 0, whose entries are empty
   on the disc: loading one is the game's own endless loop (0x20ED0), before the final stage of Arcade. Each
   version's program has a form for its own guest alone: 10 for Spawn here, 9 for Link on the GameCube, 11 for
   Heihachi on the PS2. The guests' file brings those two from their discs (tools/guests/forms.py) and Link and
   Heihachi take them (issue #90); with a file built before that, and for the bonus fighters, the guest slot's
   (Spawn's, form 10), as Spawn in their place would. */
static void boss_form(void)
{
    const int32_t opponent = (int32_t)*recomp_memory_u32(recomp_runtime.registers.esp + 8u);
    if (opponent == 27 || opponent == 28 || (opponent >= 30 && opponent <= 32)) {
        recomp_runtime.registers.eax = sc2_guest_boss_form((uint32_t)opponent);
        recomp_runtime.registers.esp += 4u;
        return;
    }
    sub_000528E0();
}

/* 0x55010(...): sets up a fight's second fighter, among them the final boss's fighting style. Against Inferno
   (character 19) the style is its opponent's, except for the characters that came from elsewhere, whose moves
   Inferno does not take: those it fights with Nightmare's (17). The test (0x55180) names Spawn and Necrid, with
   Inferno and Charade (0x46600) and the bonus fighters (0x46550, IDs 30 and over). Each version names its own guest
   there: the GameCube's program Link (27, 0x800B4A60), the PS2's Heihachi (28, 0x15F908), so on their consoles
   Inferno meets them with Nightmare's moves the first time (issue #90). Here, while 0x55010 runs, 0x46550 answers
   yes for both: it is called once in it, for that test. */
static int inferno_style_test;
static int arcade_guest_draw;   /* next_opponent: Extra Arcade's draw with a guest in it */
static void second_fighter(void)
{
    ++inferno_style_test;
    sub_00055010();
    --inferno_style_test;
}

/* 0x46550(character): a bonus fighter (30 and over) */
static void bonus_fighter(void)
{
    const uint32_t character = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    if ((inferno_style_test || arcade_guest_draw) && (character == 27u || character == 28u)) {
        recomp_runtime.registers.eax = 1u;
        recomp_runtime.registers.esp += 4u;   /* the original's ret */
        return;
    }
    sub_00046550();
}

/* 0xDE480(ending), the Arcade ending's first step: loads its picture and text by the character's row in the table
   at 0x34ED88 (the /2 entry of its picture, the lines of its text plus one, its first text in /2/87). The bonus
   fighters (Lizardman 30, Assassin 31, Berserker 32) have no rows (-1: /2/-1 is loaded and the game stops).
   Their ending scene is left out (scene_switch); where it still starts (mode 16), it goes straight to its last step
   (3, done). (The other consoles do this for Lizardman and Assassin, and give Berserker Astaroth's, 18.) */
static void arcade_ending(void)
{
    const uint32_t ending = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    const uint32_t character = *recomp_memory_u32(ending + 0x74u);
    if (character >= 30u && character <= 32u) {
        *recomp_memory_u32(ending + 0x7cu) = 3u;
        recomp_runtime.registers.esp += 4u;   /* the original's ret */
        return;
    }
    sub_000DE480();
}

/* 0x698D0(character, costume), availability callback for bonus characters
   (Lizardman 30, Assassin 31, Berserker 32). In the original it only allowed
   them in VS, Team Battle and Practice (returning 0 for Arcade, Survival, and
   Time Attack). Unlocked everywhere: available in all modes once unlocked. */
static void character_available_bonus(void)
{
    const uint32_t esp = recomp_runtime.registers.esp;
    const uint32_t character = *recomp_memory_u32(esp + 4u);
    const uint32_t costume = *recomp_memory_u32(esp + 8u);
    /* The Museum's selects (the Exhibition Theater, mode 9; Character Profiles, 15; Character Ending, 16) have nothing
       for them, and show their cells locked, the metal box, as the other consoles do. */
    const uint16_t mode = *(const uint16_t *)recomp_memory(0x0039895Eu, 2u);
    if (mode == 9u || mode == 15u || mode == 16u) {
        recomp_runtime.registers.eax = 0u;
        recomp_runtime.registers.esp += 4u;
        return;
    }
    const uint32_t args[3] = {character, 1u, 0u};
    kernel_call_guest(0x000464e0u, args, 3u);
    if ((recomp_runtime.registers.eax & 0xffu) == 0u) {
        recomp_runtime.registers.eax = 0u;
        recomp_runtime.registers.esp += 4u;
        return;
    }
    const uint32_t c_args[2] = {character, costume};
    kernel_call_guest(0x00056920u, c_args, 2u);
    recomp_runtime.registers.eax = (recomp_runtime.registers.eax != 0u) ? 1u : 0u;
    recomp_runtime.registers.esp += 4u;
}

/* 0x566F0 (character in esi, weapon in edi): the item that unlocks a character's weapon 2-11 (86 + 10 x its
   place in the 24-character roster, 0x36A70, + the weapon), or -1 (the weapon it starts with, or a mode that gives
   every weapon). The guests beside Spawn have no place there, so theirs came out as items 78-87, which are other
   things. They have items of their own past the game's (sc2_guest_items.c), where the guest slot's has one. */
static void weapon_item(void)
{
    const uint32_t character = recomp_runtime.registers.esi;
    if (character != 27u && character != 28u) {
        sub_000566F0();
        return;
    }
    recomp_runtime.registers.esi = 29u;
    sub_000566F0();
    recomp_runtime.registers.esi = character;
    if (recomp_runtime.registers.eax != 0xFFFFFFFFu) {
        const int own = sc2_guest_weapon_item(character, recomp_runtime.registers.edi);
        if (own >= 0) recomp_runtime.registers.eax = (uint32_t)own;
    }
}

/* 0x569F0 (character in eax): the character's own item (its roster place + 0x116), which the game checks
   (0x56690) and sets (0x57680): clearing Arcade gets it, and with it had the Museum's Character Ending shows the
   character's ending. With no place the guests had item 277, another's; they take Spawn's. The bonus fighters
   (30-32) have the roster's last three places, so items 299-301, though no endings of their own: 299 is one of the
   save's spare states, which hold Heihachi's last weapons (sc2_guest_items.c), and 300 and 301 are past the states
   altogether. Clearing Arcade with Lizardman so gave Heihachi a weapon, and with those weapons had the Museum
   offered Lizardman's ending, which does not exist (issue #91). They have no item (-1, the game's "none": nothing
   sets it), and for the Museum it is not had (character_ending, below). */
static void character_item(void)
{
    if (recomp_runtime.registers.eax >= 30u && recomp_runtime.registers.eax <= 32u) {
        recomp_runtime.registers.eax = 0xffffffffu;
        recomp_runtime.registers.esp += 4u;   /* the original's ret */
        return;
    }
    if (recomp_runtime.registers.eax == 27u || recomp_runtime.registers.eax == 28u) recomp_runtime.registers.eax = 29u;
    sub_000569F0();
}

/* 0x56A00(character): the state of the character's own item (0 not had, 3 had), by which the Museum lists its
   Character Ending entry (0x775E0) and opens each cell of that entry's character select (0x6A28A). The bonus
   fighters have none (character_item): not had, where the game's "none" counts as had. */
static void character_ending(void)
{
    const uint32_t character = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    if (character >= 30u && character <= 32u) {
        recomp_runtime.registers.eax = 0u;
        recomp_runtime.registers.esp += 4u;   /* the original's ret */
        return;
    }
    sub_00056A00();
}

/* The guests' places beside the 24-character roster (0x19CA20): Link 24, Heihachi 25. 0x36A70(character) gives a
   character's place, -1 for the guests before; 0x36A40(place) the character at a place (above 23: the 24th's). The
   records keep a character as its place in a byte (0xC53A0, 0xC5A20, 0xC5FF0: Arcade, Survival and the others, 0xFF
   for none), so with places of their own a guest's records name them. Where a place indexes a 24-entry array the
   guests keep Spawn's (own item 0x569F0, weapons 0x566F0, above) or none (0xF1390, below); the Records have
   entries of their own for them (sc2_records.c). */
enum { GUEST_PLACE = 24u };
static void roster_place(void)
{
    const uint32_t character = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    if ((character == 27u || character == 28u) && sc2_guest_loaded(character)) {
        recomp_runtime.registers.eax = GUEST_PLACE + (character - 27u);
        recomp_runtime.registers.esp += 4u;
        return;
    }
    sub_00036A70();
}

static void roster_character(void)
{
    const uint32_t place = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    if (place == GUEST_PLACE || place == GUEST_PLACE + 1u) {
        recomp_runtime.registers.eax = 27u + (place - GUEST_PLACE);
        recomp_runtime.registers.esp += 4u;
        return;
    }
    sub_00036A40();
}

/* 0xF1390(character): a float of the character's from a 24-entry table (0x604B70) by its place, or 0 with none.
   The guests' places are past it: they have none, as before. */
static void character_float(void)
{
    uint32_t *character = recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    const uint32_t was = *character;
    if (was == 27u || was == 28u) *character = 0u;
    sub_000F1390();
    *character = was;
}

/* 0xD24F0(character, ...): the result screens' (Survival, Time Attack and the others) caption, the character's
   name from a table of 24 (0x34A9E0: an ID byte, then the name, 0x22 bytes each). The guests are not in it, so their
   name was whatever the buffer held before (RAPHAEL). For a guest, Spawn's row (14) holds the guest's while it runs. */
static void result_name(void)
{
    const uint32_t character = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    if ((character != 27u && character != 28u) || !sc2_guest_loaded(character)) {
        sub_000D24F0();
        return;
    }
    uint8_t *row = recomp_memory(0x34A9E0u + 14u * 0x22u, 0x22u), kept[0x22];
    memcpy(kept, row, sizeof kept);
    memset(row, 0, sizeof kept);
    row[0] = (uint8_t)character;
    memcpy(row + 1, character == 27u ? "LINK" : "HEIHACHI", character == 27u ? 4u : 8u);
    sub_000D24F0();
    memcpy(recomp_memory(0x34A9E0u + 14u * 0x22u, 0x22u), kept, sizeof kept);
}

/* The result screens read the characters beaten in a run (counts by ID at 0x398B8C, a word each, raised as each
   falls) through the rows of the name table's second copy (0x34AD10, 24 rows of 0x22 bytes, an ID byte first). The
   guests have counts but no rows: while such a routine runs, each beaten guest takes the row of a character beaten
   0 times (shown by nobody, adding nothing), the table given back after. */
typedef struct BeatenRows {
    uint32_t lent[2];
    uint8_t kept[2];
    unsigned count;
} BeatenRows;

static BeatenRows lend_beaten_rows(void)
{
    enum { ROWS = 0x34AD10u, ROW = 0x22u, COUNTS = 0x398B8Cu };
    BeatenRows rows = {{0u, 0u}, {0u, 0u}, 0u};
    for (uint32_t guest = 27u; guest <= 28u; ++guest) {
        if (!sc2_guest_loaded(guest) || *(uint16_t *)(void *)recomp_memory(COUNTS + guest * 2u, 2u) == 0u) continue;
        for (int row = 23; row >= 0; --row) {
            const uint32_t at = ROWS + (uint32_t)row * ROW;
            const uint8_t id = *recomp_memory(at, 1u);
            if (id == 27u || id == 28u || *(uint16_t *)(void *)recomp_memory(COUNTS + id * 2u, 2u) != 0u) continue;
            rows.lent[rows.count] = at;
            rows.kept[rows.count] = id;
            *recomp_memory(at, 1u) = (uint8_t)guest;
            ++rows.count;
            break;
        }
    }
    return rows;
}

static void give_back_beaten_rows(const BeatenRows *rows)
{
    for (unsigned i = 0; i < rows->count; ++i) *recomp_memory(rows->lent[i], 1u) = rows->kept[i];
}

/* 0xD29A0: a result screen's list of the characters beaten in the run, those with a count of 1 or more, in the
   table's order. The results screens reach it through 0xD2980, a jmp to it, which the conversion makes a direct
   call: that address is hooked too (as the same function), or the guests were never shown. */
static void beaten_list(void)
{
    const BeatenRows rows = lend_beaten_rows();
    sub_000D29A0();
    give_back_beaten_rows(&rows);
}

/* 0xD2C90: a result screen's frame (Survival's and the others'), run as a task through the jmp at 0xD2990. Its total
   of wins (0xD2FDF) adds the counts of the table's 24 rows, so a beaten guest's wins were left out of it (8 wins,
   one of them over Link, showed 7). */
static void results_frame(void)
{
    const BeatenRows rows = lend_beaten_rows();
    sub_000D2C90();
    give_back_beaten_rows(&rows);
}

/* 0xDCFA0(gallery object, gallery): sets the Art Gallery's grid, columns at +0x7e and rows at +0x7d (Hi-Res 5 x 4,
   Illustrations 9 x 5, Special 5 x 2) and their product at +0x7c. With the guests' pictures each gallery has more
   cells (Hi-Res a fifth row, Illustrations a tenth column, Special a third row; sc2_guest.cpp, ApplyGallery and
   sc2_guest_gallery_open). */
static void gallery_grid(void)
{
    const uint32_t object = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    const uint32_t gallery = *recomp_memory_u32(recomp_runtime.registers.esp + 8u);
    sub_000DCFA0();
    sc2_guest_gallery_open(object, gallery);
}

/* 0xDD5B0(gallery object): loads the opened gallery's thumbnails and clears its cells' sprites, 45 of them; with a
   tenth column of Illustrations, the rest too (sc2_guest_gallery_cells). */
static void gallery_cells(void)
{
    const uint32_t object = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    sub_000DD5B0();
    sc2_guest_gallery_cells(object);
}

/* 0x331B0 draws the frame's 2D layer (the life bars, timer, names, round and stage text, menus) from a list, each
   item through its table entry (0x19BDC0); the free camera's clean view (H or the black button) leaves it out. */
static void layer_2d(void)
{
    sc2_training_hit_boxes(); /* (the 3D scene drawn: training's hit boxes as it shows them) */
    if (recomp_scene_freeze_overlay_hidden()) {
        recomp_runtime.registers.esp += 4u;   /* the original's ret */
        return;
    }
    sub_000331B0();
}

/* 0x569B0, a character's profile item (EAX the character, in a table at 0x1A2300 that has none for 27 and 28):
   the guests' are 48 and 49 (sc2_guest.cpp), so that clearing Arcade with one unlocks their profile. */
static void profile_item(void)
{
    const int item = sc2_guest_profile_item(recomp_runtime.registers.eax);
    if (item >= 0) {
        recomp_runtime.registers.eax = (uint32_t)item;
        recomp_runtime.registers.esp += 4u;   /* the original's ret */
        return;
    }
    sub_000569B0();
}

/* 0x77520, one of the states Mode Select's Museum entry is shown by (0x77760): the highest of the characters'
   (1 to 32) unlock states, 0x56980, 3 at the first that is 3. That reads the character's unlock item from a table
   (0x1A22B8) that has none (-1) for 27 and 28, and an item -1 is had (0x56690), so with a guest selectable the
   Museum showed on a fresh save with none of its own entries, and Down in it looked for one forever (0x77860).
   The guests count for nothing here; character select and the others still take them as had. */
static void museum_characters(void)
{
    const RecompRegisters saved = recomp_runtime.registers;
    uint32_t state = 0u;
    for (uint32_t character = 1u; character < 0x21u && state != 3u; ++character) {
        if (character == 27u || character == 28u) continue;
        kernel_call_guest(0x00056980u, &character, 1u);
        const uint32_t own = recomp_runtime.registers.eax;
        recomp_runtime.registers = saved;
        if (own == 3u || own == 2u) state = own;
    }
    recomp_runtime.registers.eax = state;
    recomp_runtime.registers.esp += 4u;   /* the original's ret */
}

/* The menus' boxes, drawn outside the 2D layer: 0x2ED80 their fill and 0x2EC90 their frame (the caption strip of
   the Museum's profile viewer, the character select's name box). The free camera's clean view leaves them out too. */
static void box_fill(void)
{
    if (recomp_scene_freeze_overlay_hidden()) {
        recomp_runtime.registers.esp += 4u;   /* the original's ret */
        return;
    }
    sub_0002ED80();
}

static void box_frame(void)
{
    if (recomp_scene_freeze_overlay_hidden()) {
        recomp_runtime.registers.esp += 4u;   /* the original's ret */
        return;
    }
    sub_0002EC90();
}

/* 0x4A090, the fight step (the fighters' collisions and updates, once a frame of a fight): counted, so training
   can tell a frame the fight moved on from one the game's own pause (Start) held (sc2_training.cpp). It is called
   on every frame of a fight, paused too: the pause holds both fighters (the byte at +4 of each record), and the step
   then returns at once. Only a step with neither held is counted. */
uint32_t sc2_fight_steps;
static void fight_step(void)
{
    if (*recomp_memory(SC2_FIGHTER_RECORD + 4u, 1u) == 0u &&
        *recomp_memory(SC2_FIGHTER_RECORD + SC2_FIGHTER_STRIDE + 4u, 1u) == 0u) ++sc2_fight_steps;
    sub_0004A090();
}

/* 0x29E50, once a frame: the game's load check. Its meter (0x2FE40) adds up, from the clock (0x103A75), how much of
   the last frame the CPU and the GPU took (0x38F9BC, 0x38F9C0); past its budget the frame is marked heavy (0x38F9AC),
   and while it is, the fighters' shadows fade out (0x60F70: their darkness times 0.75 each heavy frame, back by 1/18
   a light one) and other effects step down, to spare the Xbox's GPU. Here those times are the host's: a slower
   machine (the Steam Deck, an older PC) crossed the budget at full speed, and the shadows went faint or flickered
   (issue #78). The loads are taken as none, as on a console with time to spare. */
static void load_check(void)
{
    *recomp_memory_u32(0x0038F9BCu) = 0u;
    *recomp_memory_u32(0x0038F9C0u) = 0u;
    sub_00029E50();
}

/* 0x32630, the frame routine's (0x2DD40) first call: the start of a frame (sc2_frame.cpp).
   The game counts vertical blanks at 0x373F58 in its vblank callback (0x2DA40, given to D3D by 0x14F9F0), which the
   Xbox's GPU interrupt ran; nothing here runs it, so the count stayed 0. It is the clock of the Records' total play
   time (0xC4780 adds what it moved each frame) and of the blinking and cycling of several screens' effects. It moves
   here, a frame a blank, as at full speed (the callback's other work, the frame pacing's, sc2_frame.cpp does). */
enum { VBLANK_COUNT = 0x00373F58u };
static void frame_begins(void)
{
    ++*recomp_memory_u32(VBLANK_COUNT);
    sc2_frame_begins();
    sub_00032630();
}

/* What data_region (below) makes longer for added outfits, and the heap's share of it. */
enum { REGIONS_SIZE = 0x1E2B080u, MODEL_MORE = 0x100000u };
static uint32_t region_place(uint32_t offset)   /* (the ends of the two fighters' models) */
{
    return offset + (offset >= 0x9D6880u ? (uint32_t)MODEL_MORE : 0u) + (offset >= 0xF6E880u ? (uint32_t)MODEL_MORE : 0u);
}
/* 0x20080(size): the game's heap. 0x34A50 takes the memory of all its regions from it at once. */
extern void sub_00020080(void);
static void heap_allocate(void)
{
    uint32_t *const size = recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    if (*size == REGIONS_SIZE && sc2_more_outfits()) *size += 2u * MODEL_MORE;   /* (data_region) */
    sub_00020080();
}

/* 0x344D0(region, name, base, size): one of the regions the game splits its data memory into (0x34520 makes them,
   each a fixed size at a fixed place). The first, "SYSTEM_DATA", holds /2/5 alone (the select screens' small icons
   and, on the European disc, the weapons' effect icons after them); "COMMON MOTION" follows it. The US disc's /2/5
   is 0x123A00 bytes in a region of 0x140000. The European disc's is 0x14B000 in one of 0x14E000, and the guests'
   six icons make it 0x152900: its end, the last effect icons' pictures, lay in the next region and was written
   over, so one effect icon was noise for every character (issue #77). With the guests the European program's first
   region is 0x8000 longer and the second, which has 0x49000 to spare, starts and ends that much later. */
static void data_region(void)
{
#if SC2_PAL
    enum { MORE = 0x8000u };
    const uint32_t esp = recomp_runtime.registers.esp;
    if (sc2_guest_loaded(27u) || sc2_guest_loaded(28u)) {
        const char *name = (const char *)recomp_memory(*recomp_memory_u32(esp + 8u), 16u);
        if (strncmp(name, "SYSTEM_DATA", 12u) == 0) {
            *recomp_memory_u32(esp + 0x10u) += MORE;
        } else if (strncmp(name, "COMMON MOTION", 14u) == 0) {
            *recomp_memory_u32(esp + 0xCu) += MORE;
            *recomp_memory_u32(esp + 0x10u) -= MORE;
        }
    }
#endif
    /* The fighters' models ("MODEL", 0x260000 bytes each, their motions right after): the disc's largest costume is
       2.2 MB, but added outfits (sc2_guest.cpp) can be larger with what else goes in there, and wrote over the
       motions. With any, both areas are longer and all that follows is that much later. */
    if (sc2_more_outfits()) {
        const uint32_t frame = recomp_runtime.registers.esp, data = *recomp_memory_u32(0x00398018u);
        const uint32_t from = *recomp_memory_u32(frame + 0xCu) - data, to = from + *recomp_memory_u32(frame + 0x10u);
        *recomp_memory_u32(frame + 0xCu) = data + region_place(from);
        *recomp_memory_u32(frame + 0x10u) = region_place(to) - region_place(from);
    }
    sub_000344D0();
}

/* 0x2A350(request): the game leaves for the Xbox Dashboard (request: what for; 3 is its memory screen, with the
   drive and the blocks wanted). It fades the sound out, stops its threads and calls XLaunchNewImage with no program.
   The one way there in play is "SOULCALIBUR II game data is unusable. Press B to delete unusable data": a save it
   cannot read (the other release's: the European program finds the US disc's save and the other way round), which
   the player was to delete in the Dashboard. There is no Dashboard, and the game's own way out hung with a black
   screen (issue #77). The save is set aside and the game started over, as the player would have it after
   (runner.cpp, sc2_dashboard: it comes back only when it could not, and the game then goes on as before). */
void sc2_dashboard(void);
static void leave_for_dashboard(void)
{
    const uint32_t request = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    const uint32_t reason = request != 0u ? *recomp_memory_u32(request) : 0u;
    /* (in the log for the reports of a stop here, issues #57, #236 and #246: which request it was, and from where) */
    fprintf(stderr, "recomp sc2: the game leaves for the Dashboard: request %u, from 0x%08X, scene %u\n", (unsigned)reason,
            (unsigned)*recomp_memory_u32(recomp_runtime.registers.esp), (unsigned)sc2_scene);
    if (reason == 3u) sc2_dashboard();
    sub_0002A350();
}

/* Weapon Master's character select with the guests' row (sc2_wm_select.c) */
RecompFunction sc2_wm_select_lookup(uint32_t address);
/* Weapon Master's map opened whole, the cheat (sc2_wm_unlock.c) */
RecompFunction sc2_wm_unlock_lookup(uint32_t address);
/* The guests' weapons as items of their own (sc2_guest_items.c) */
RecompFunction sc2_guest_items_lookup(uint32_t address);
RecompFunction sc2_records_lookup(uint32_t address);
RecompFunction sc2_rankings_lookup(uint32_t address);
/* ... the bonus fighters at the end of Arcade (sc2_bonus_fighters.c) */
RecompFunction sc2_bonus_fighters_lookup(uint32_t address);
RecompFunction sc2_guest_music_lookup(uint32_t address);
/* ... and their rows in the Museum's weapon gallery (sc2_guest_gallery.c) */
RecompFunction sc2_guest_gallery_lookup(uint32_t address);
/* ... and Raphael's lines against them in his profile (sc2_guest_profiles.c) */
RecompFunction sc2_guest_profiles_lookup(uint32_t address);

/* Each fighter's voice (sc2_voices.c) */
RecompFunction sc2_voices_lookup(uint32_t address);

/* Calls a guest routine (cdecl) with the registers kept; its EAX. */
static uint32_t call_guest(uint32_t address, const uint32_t *args, unsigned count)
{
    const RecompRegisters saved = recomp_runtime.registers;
    kernel_call_guest(address, args, count);
    const uint32_t result = recomp_runtime.registers.eax;
    recomp_runtime.registers = saved;
    return result;
}

/* 0x56250(cost-out): the next opponent, by mode. Survival's courses (0x52FE0 of the fight, [0x398B30]: 8-byte rows of
   character, level, stage, health) draw most opponents (-2) and set some: Spawn (29) at fights 10 and 40 of the
   courses beyond the first, on stage 4, Necrid on 6, Inferno on 11. The GameCube's courses have Link (27) there and the
   PS2's Heihachi (28), on the same stage 4, the guest slot's. With the guests loaded, each of those fights is one of
   the three, one not yet met in the run if there is one, by the game's random number (0x1B660); the outfit is chosen
   again for it as the original chooses one (0x52270: the player's character and outfit, the opponent, -1). The stage
   is the row's, whoever it is. Time Attack (mode 2) does the same with its courses (0x53890 of the fight: 4-byte rows
   of character, level, stage): courses 4 and 6 have Spawn where the PS2's have Heihachi. Its fights are the same on
   every run (the mode is raced against the clock), so there the guest is not drawn: it is Heihachi, as Soulcalibur
   II HD Online has it, or Spawn without the PS2's disc (Link came up every time: the draw's number is the same at
   the same point of a run).
   Arcade (mode 1) draws its first six opponents from a 9-byte row by the fight (Extra Arcade's, [0x398990] set, at
   0x1A0E27, fights 1 to 6), one not yet met that the mode (0x464E0, column 1) or the bonus fighter test (0x46550) lets
   in. Extra Arcade's rows for fights 3 and 6 have Spawn, where the GameCube's have Link and the PS2's Heihachi.
   With the guests loaded, Spawn's place in those draws is one of the three, one not yet met in the run and not the
   player's (by the game's random number), and 0x46550 lets the guests in. */
static void next_opponent(void)
{
    enum { EXTRA_ARCADE_ROWS = 0x1a0e27u, ROW_LENGTH = 9u };
    const uint32_t esp = recomp_runtime.registers.esp;
    const uint32_t outfit_out = *recomp_memory_u32(esp + 4u);
    const uint32_t fight = *recomp_memory_u32(0x398b30u);
    uint8_t *guest_place = NULL;
    if (*(int16_t *)(void *)recomp_memory(0x39895eu, 2u) == 1 && *recomp_memory_u32(0x398990u) != 0u &&
        (fight == 3u || fight == 6u) && (sc2_guest_loaded(27u) || sc2_guest_loaded(28u))) {
        uint8_t *row = recomp_memory(EXTRA_ARCADE_ROWS + fight * ROW_LENGTH, ROW_LENGTH);
        for (unsigned i = 0; i < ROW_LENGTH && guest_place == NULL; ++i)
            if (row[i] == 29u) guest_place = row + i;
    }
    if (guest_place != NULL) {
        const uint32_t player = *recomp_memory_u32(0x398a08u);
        const uint32_t own = (uint32_t)(int32_t)*(int16_t *)(void *)recomp_memory(player + 0x58u, 2u);
        uint32_t fresh[3];
        unsigned n_fresh = 0;
        for (uint32_t character = 27u; character <= 29u; ++character) {
            if ((character != 29u && !sc2_guest_loaded(character)) || character == own) continue;
            if (*(uint16_t *)(void *)recomp_memory(0x3bb1a8u + character * 2u, 2u) == 0u) fresh[n_fresh++] = character;
        }
        if (n_fresh != 0u) *guest_place = (uint8_t)fresh[call_guest(0x1b660u, NULL, 0u) % n_fresh];
        ++arcade_guest_draw;
        sub_00056250();
        --arcade_guest_draw;
        fprintf(stderr, "recomp sc2: Extra Arcade's fight %u: the guest's place %u, character %u\n", fight,
                *guest_place, recomp_runtime.registers.eax);
        *guest_place = 29u;
        return;
    }
    sub_00056250();
    const int16_t mode = *(int16_t *)(void *)recomp_memory(0x39895eu, 2u);
    if ((mode != 6 && mode != 2) || recomp_runtime.registers.eax != 29u) return;
    const uint32_t row_args[] = {*recomp_memory_u32(0x398b30u)};
    const uint32_t row = call_guest(mode == 6 ? 0x52fe0u : 0x53890u, row_args, 1u);
    if (row == 0u) return;
    if (mode == 6 ? *(int16_t *)(void *)recomp_memory(row, 2u) != 29 : *recomp_memory(row, 1u) != 29u) return;
    uint32_t all[3], fresh[3];
    unsigned n_all = 0, n_fresh = 0;
    for (uint32_t character = 27u; character <= 29u; ++character) {
        if (character != 29u && !sc2_guest_loaded(character)) continue;
        all[n_all++] = character;
        if (*(uint16_t *)(void *)recomp_memory(0x3bb1a8u + character * 2u, 2u) == 0u) fresh[n_fresh++] = character;
    }
    if (n_all < 2u) { recomp_runtime.registers.eax = 29u; return; }
    if (mode == 2) {
        recomp_runtime.registers.eax = sc2_guest_loaded(28u) ? 28u : 29u;
        if (recomp_runtime.registers.eax == 28u && outfit_out != 0u) {
            const uint32_t player = *recomp_memory_u32(0x398a08u);
            const uint32_t outfit_args[] = {(uint32_t)(int32_t)*(int16_t *)(void *)recomp_memory(player + 0x58u, 2u),
                (uint32_t)(int32_t)*(int16_t *)(void *)recomp_memory(player + 0x64u, 2u), 28u, 0xffffffffu};
            *(uint16_t *)(void *)recomp_memory(outfit_out, 2u) = (uint16_t)call_guest(0x52270u, outfit_args, 4u);
        }
        fprintf(stderr, "recomp sc2: Time Attack's guest fight %u: character %u\n", *recomp_memory_u32(0x398b30u),
                recomp_runtime.registers.eax);
        return;
    }
    const uint32_t *pool = n_fresh != 0u ? fresh : all;
    const unsigned count = n_fresh != 0u ? n_fresh : n_all;
    const uint32_t chosen = pool[call_guest(0x1b660u, NULL, 0u) % count];
    if (chosen != 29u && outfit_out != 0u) {
        const uint32_t player = *recomp_memory_u32(0x398a08u);
        const uint32_t outfit_args[] = {(uint32_t)(int32_t)*(int16_t *)(void *)recomp_memory(player + 0x58u, 2u),
            (uint32_t)(int32_t)*(int16_t *)(void *)recomp_memory(player + 0x64u, 2u), chosen, 0xffffffffu};
        const uint32_t outfit = call_guest(0x52270u, outfit_args, 4u);
        *(uint16_t *)(void *)recomp_memory(outfit_out, 2u) = (uint16_t)outfit;
    }
    fprintf(stderr, "recomp sc2: the guest slot's fight %u (mode %d): character %u\n", *recomp_memory_u32(0x398b30u), mode, chosen);
    recomp_runtime.registers.eax = chosen;
}

/* 0x523A0(character in EAX): whether a drawn opponent may be that character, by mode. Survival's draws (0x52480)
   leave out Inferno, Necrid, the guest slot (Spawn, 29), the bonus fighters and two more; the PS2's leave out its
   own guest, Heihachi (28), the same way, so on every console the guest and Necrid are only met at the fixed
   battles of the Extra courses, the guest's on the Chapel (stage 4) and Necrid's on the Egyptian Crypt (6)
   (next_opponent). Link (27) and Heihachi (28) were never available on the Xbox, so its table lets them through:
   with the guests loaded they came up as drawn opponents, on whatever stage the run was on. Left out here too. */
static void survival_draw_allowed(void)
{
    const uint32_t character = recomp_runtime.registers.eax;
    if (*(int16_t *)(void *)recomp_memory(0x39895eu, 2u) == 6 && (character == 27u || character == 28u)) {
        fprintf(stderr, "recomp sc2: Survival's draw leaves out character %u\n", character);
        recomp_runtime.registers.eax = 0u;
        recomp_runtime.registers.esp += 4u;   /* the original's ret */
        return;
    }
    sub_000523A0();
}

/* 0x53B40(fighter, place, character, outfit, 0): one member of a Team Battle team (+0x4120 + place x 8). The mode's
   computer teams (mode 4, 0x56150 of the fight) are 8-byte rows of three characters and a used flag: 16 at 0x1A1CC0
   (Extra: 13 at 0x1A1D48) for fights 1 to 4, 4 at 0x1A1DB8 (0x1A1DE0) for the last, each outfit drawn from the
   character's (0x47080). Rows 15 and 16, Extra's 12 and the last fight's 4th have Spawn (29), the guest slot, where
   the GameCube's rows have Link (27) and the PS2's Heihachi (28); with the guests loaded they were never met there.
   There Spawn's place is one of the three loaded, by the game's random number (0x1B660), with an outfit of its own.
   The team is set again each time the fight's opponent is asked for (the row kept by fight at 0x3BAFD8), so the draw
   is kept for that fight, row and place: the versus screen and the fight show the same team. */
static void team_member_set(void)
{
    static struct { uint32_t key, character, outfit; } kept[3];
    const uint32_t esp = recomp_runtime.registers.esp;
    uint32_t *character = recomp_memory_u32(esp + 12u);
    const uint32_t place = *recomp_memory_u32(esp + 8u);
    if (*recomp_memory_u32(esp) == 0x0005623Cu && *character == 29u && place < 3u &&
        (sc2_guest_loaded(27u) || sc2_guest_loaded(28u))) {
        const uint32_t fight = *recomp_memory_u32(0x398b30u);
        const uint32_t row = (uint16_t)*(int16_t *)(void *)recomp_memory(0x3bafd8u + (fight < 5u ? fight : 5u) * 2u, 2u);
        const uint32_t key = 0x80000000u | fight << 16 | row;
        if (kept[place].key != key) {
            uint32_t pool[3];
            unsigned n = 0;
            for (uint32_t c = 27u; c <= 29u; ++c)
                if (c == 29u || sc2_guest_loaded(c)) pool[n++] = c;
            kept[place].key = key;
            kept[place].character = pool[call_guest(0x1b660u, NULL, 0u) % n];
            kept[place].outfit = *recomp_memory_u32(esp + 16u);
            if (kept[place].character != 29u) {
                const uint32_t outfit_args[] = {kept[place].character};
                const uint32_t outfits = call_guest(0x47080u, outfit_args, 1u);
                kept[place].outfit = outfits != 0u ? call_guest(0x1b660u, NULL, 0u) % outfits : 0u;
            }
        }
        *character = kept[place].character;
        *recomp_memory_u32(esp + 16u) = kept[place].outfit;
        fprintf(stderr, "recomp sc2: Team Battle's guest place %u: character %u outfit %u\n",
                *recomp_memory_u32(esp + 8u), *character, *recomp_memory_u32(esp + 16u));
    }
    sub_00053B40();
}

/* 0xF3F90(fighter, the player's character, its outfit, which, flags, place, two of the mission's lists): draws one
   member of a Weapon Master mission's team: its character | its outfit << 8. `which` is 0x50 (the player's own), 0x30
   (the profile's), 0x51 (one of 102 named fighters, 0x36ACE0), 0x40 + a list of characters (0x36A750), or a character.
   Flags: 0xff00 an outfit + 1; 0x01000000 not the player's character; 0x10000000 and 0x02000000 nobody already in the
   fighter's own team and in the opponent's.
   The lists and the named fighters have the guest slot's character in the same places on every console: Spawn (29)
   here, Link (27) on the GameCube (boot.dol at file offset 0x28850C) and Heihachi (28) on the PS2 (SLUS_206.43 at
   0x34BA80), UNKNOWN or nameless on all of them. With the guests loaded the missions still only ever had Spawn (issue
   #167): an opponent drawn there is one of those loaded, by the game's random number (0x1BF60), with an outfit of its
   own by the same rules. Where a list leaves out the player's character and that is Spawn, it would leave out the slot
   and the others with it: there the slot is drawn all the same, and is one of the others. */
static void mission_fighter(void)
{
    enum { NOT_THE_PLAYER = 0x01000000, NOT_IN_A_TEAM = 0x10000000 | 0x02000000 };
    uint32_t *const args = recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    const uint32_t opponent = *recomp_memory_u32(0x398a04u);
    const uint32_t team = opponent + SC2_FIGHTER_FIELD(0x4120u);
    const uint32_t own = args[1], which = args[3], flags = args[4], place = args[5];
    if (args[0] != opponent || which == 0x50u || which == 0x30u || place >= 8u ||
        (!sc2_guest_loaded(27u) && !sc2_guest_loaded(28u))) {
        sub_000F3F90();
        return;
    }
    uint32_t pool[3];
    unsigned n = 0;
    for (uint32_t c = 27u; c <= 29u; ++c) {
        if ((c != 29u && !sc2_guest_loaded(c)) || ((flags & NOT_THE_PLAYER) != 0u && c == own)) continue;
        bool met = false;
        for (uint32_t i = 0; i < place && (flags & NOT_IN_A_TEAM) != 0u; ++i)
            if (*(int16_t *)(void *)recomp_memory(team + 8u * i, 2u) == (int16_t)c) met = true;
        if (!met) pool[n++] = c;
    }
    if (own == 29u && n != 0u) args[4] = flags & ~(uint32_t)NOT_THE_PLAYER;
    sub_000F3F90();
    args[4] = flags;
    if ((recomp_runtime.registers.eax & 0xffu) != 29u || n == 0u) return;
    const uint32_t character = pool[call_guest(0x1bf60u, NULL, 0u) % n];
    if (character != 29u) {
        /* as the original: the outfit asked for, or one of the first two, or any the character has */
        const uint32_t asked = flags >> 8 & 0xffu;
        uint32_t outfit_args[] = {character, asked != 0u ? asked - 1u : call_guest(0x1bf60u, NULL, 0u) % 6u};
        if (asked != 0u && call_guest(0x56920u, outfit_args, 2u) == 0u) outfit_args[1] &= 1u;
        for (unsigned tries = 0; tries < 64u && call_guest(0x56920u, outfit_args, 2u) == 0u; ++tries)
            outfit_args[1] = tries < 63u ? call_guest(0x1bf60u, NULL, 0u) % 6u : 0u;
        recomp_runtime.registers.eax = outfit_args[1] << 8 | character;
    }
    fprintf(stderr, "recomp sc2: Weapon Master's guest place %u (%02x, %08x): character %u outfit %u\n", place, which,
            flags, character, recomp_runtime.registers.eax >> 8);
}

/* 0x594D0(character in EAX): the picture (/3) shown while a mode's fight or a profile loads, by character: one of seven
   group pictures, the default (0x1F8: Raphael, Talim and Yunsung) for any it has no row for. The guests were past its
   table and came out with the default. On the GameCube Link's shows the black-and-white Soul Edge picture, which here
   is the guest slot's (Spawn's, 0x1FD): the guests now have the guest slot's. */
static void loading_picture(void)
{
    const uint32_t character = recomp_runtime.registers.eax;
    if (character == 27u || character == 28u) recomp_runtime.registers.eax = 29u;
    sub_000594D0();
}

/* 0x52B40(scene): starts one of the scenes round the last fight from the pack loaded for it. Scene 4 is the winner's in
   the chapel after Inferno, and its camera is one of two tracks of the pack (/4/41): part 4 ends on the place where the
   sword lies, part 5 goes past the winner and up to the windows, for those who take no sword. The Xbox has part 5 for
   Taki (3), 11 and Talim (22); the GameCube's program adds Link (27, its table at 0x8027BE40) and the PS2's Heihachi
   (28, 0x160730), the rest of the scene being the same. The bonus fighters (30 to 32) take no sword either: their own
   script of the scene has them with these (docs/guests.md). For all of them part 4's place in the pack is part 5's
   while the scene starts (not in mode 14, which has no such choice on any of them). */
static void final_scene(void)
{
    const uint32_t scene = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    uint32_t *track = NULL, kept = 0u;
    if (scene == 4u && *(const uint16_t *)recomp_memory(0x0039895Eu, 2u) != 14u) {
        const uint16_t winner = *(const uint16_t *)recomp_memory(*recomp_memory_u32(0x00398A08u) + 0x58u, 2u);
        const uint32_t pack = *recomp_memory_u32(0x003984CCu) + 0x31000u;   /* its count of parts, then their places */
        if ((winner == 27u || winner == 28u || (winner >= 30u && winner <= 32u)) && *recomp_memory_u32(pack) > 5u) {
            track = recomp_memory_u32(pack + 4u + 4u * 4u);
            kept = *track;
            *track = *recomp_memory_u32(pack + 4u + 4u * 5u);
        }
    }
    sub_00052B40();
    if (track != NULL) *track = kept;
}

/* 0x47440(character, outfit; esi: the fighter being loaded): the outfit's row of /4 */
extern void sub_00047440(void);
static void outfit_row(void)
{
    const uint32_t esp = recomp_runtime.registers.esp, character = *recomp_memory_u32(esp + 4u);
    const uint32_t fighter = recomp_runtime.registers.esi;
    (void)sc2_voices_take((fighter - SC2_FIGHTER_RECORD) / SC2_FIGHTER_STRIDE, character);
    uint32_t row = sc2_suits_row(character, recomp_memory_u32(esp + 8u));   /* (the wardrobe, sc2_suits.h) */
    if (row == 0u && !sc2_suits_character(character)) row = sc2_more_outfits_row(character, *recomp_memory_u32(esp + 8u));
    if (row == 0u) {
        const uint32_t before = sc2_voices_begin(fighter);
        sub_00047440();
        sc2_voices_end(before);
        return;
    }
    recomp_runtime.registers.eax = row;
    recomp_runtime.registers.esp += 4u;   /* the original's ret */
}

/* 0x43AB0(model, player, character, outfit): whether the costume that player has loaded is that one. The fighters'
   loaders (0x4C8C0 on character select, each frame; 0x4D610) start again when it is not, giving up a load under way, so
   a suit put on while the fighter is shown is worn a few frames later; a voice chosen there is loaded too. */
extern void sub_00043AB0(void);
static void costume_is(void)
{
    const uint32_t esp = recomp_runtime.registers.esp, player = *recomp_memory_u32(esp + 8u);
    const uint32_t before = *recomp_memory_u32(esp + 16u);
    const int changed = sc2_suits_changed(player, *recomp_memory_u32(esp + 12u), recomp_memory_u32(esp + 16u));
    if (player < 2u && *recomp_memory_u32(esp + 16u) != before)
        *recomp_memory_u16(SC2_FIGHTER_RECORD + player * SC2_FIGHTER_STRIDE + 0x64u) = 0u;
    const int voice = sc2_voices_take(player, *recomp_memory_u32(esp + 12u));
    if (!changed && !voice) {
        sub_00043AB0();
        return;
    }
    recomp_runtime.registers.eax = 0u;
    recomp_runtime.registers.esp += 4u;   /* the original's ret */
}

/* 0x23C30(skinning header): poses a model's skinned points into one of its two buffers (+0x14, +0x18; 0x38C4B4 says
   which), 32 bytes a point, from the joint matrices at *0x38C668. A suit's skin is evened out over the shoulders and
   its straps pulled tight right after (sc2_straps.c). */
extern void sub_00023C30(void);
static uint32_t posed_with[12];   /* (the matrices of the models posed last) */
/* (test pictures, free_camera_adapter.c) Where a joint of the fighter standing at `by` is, in the world, and which way the front
   of the chest is turned (its own second axis). */
int sc2_joint_at(const float *by, int joint, float *at, float *front)
{
    float best = 1.0f;
    for (int i = 0; i < 12; ++i) {
        const float *const m = posed_with[i] != 0u ? (const float *)(const void *)recomp_memory_ram(posed_with[i], 256u * 64u) : NULL;
        if (m == NULL || joint < 0 || joint >= 256) continue;
        const float d = fabsf(m[12] - by[0]) + fabsf(m[14] - by[2]);
        if (!(d < best)) continue;
        best = d;
        memcpy(at, m + 16 * joint + 12, 12);
        front[0] = m[16 + 4];
        front[1] = m[16 + 6];
    }
    return best < 1.0f;
}
/* A model posed: told to sc2_mesh.c, with a number made of a few of its points' own records */
static void posed_note(uint32_t model)
{
    const uint32_t per[4] = {*recomp_memory_u32(model), *recomp_memory_u32(model + 4u), *recomp_memory_u32(model + 8u),
                             *recomp_memory_u32(model + 12u)};
    const uint32_t count = per[0] + per[1] + per[2] + per[3];
    if (count == 0u || count > 65535u) return;
    const uint32_t buffers[2] = {*recomp_memory_u32(model + 0x14u), *recomp_memory_u32(model + 0x18u)};
    const uint32_t records = per[0] + 2u * per[1] + 3u * per[2] + 8u * per[3];
    const uint8_t *const table = recomp_memory_ram(*recomp_memory_u32(model + 0x10u), (size_t)records * 32u);
    uint32_t signature = 0u;
    for (uint32_t i = 0u; table != NULL && i < records; i += records / 64u + 1u) {
        uint32_t words[3];
        memcpy(words, table + (size_t)i * 32u, sizeof words);
        for (int c = 0; c < 3; ++c) signature = (signature ^ words[c]) * 0x01000193u;
    }
    sc2_mesh_posed(model, count, buffers, signature);
}
static void skin_pose(void)
{
    enum { HEADER = 0x1c };
    const uint32_t model = *recomp_memory_u32(recomp_runtime.registers.esp + 4u);
    sub_00023C30();
    posed_note(model);
    const uint8_t *smooth = recomp_memory_ram(model + HEADER, SC2_STRAP_HEADER);
    const size_t smooth_size = smooth != NULL ? sc2_smooth_size(smooth) : 0u;
    if (smooth_size != 0u) smooth = recomp_memory_ram(model + HEADER, smooth_size);
    const uint8_t *wrap = recomp_memory_ram(model + HEADER + (uint32_t)smooth_size, SC2_STRAP_HEADER);
    const size_t wrap_size = wrap != NULL ? sc2_wrap_size(wrap) : 0u;
    if (wrap_size != 0u) wrap = recomp_memory_ram(model + HEADER + (uint32_t)smooth_size, wrap_size);
    uint32_t at = model + HEADER + (uint32_t)(smooth_size + wrap_size);
    const uint8_t *block = recomp_memory_ram(at, SC2_STRAP_HEADER);
    size_t size = block != NULL ? sc2_strap_size(block) : 0u;
    if (size == 0u && block != NULL) size = sc2_tassel_size(block);   /* (a suit may have a fringe and no strap) */
    const uint32_t bones = *recomp_memory_u32(0x0038c668u);
    static unsigned poses;
    for (int i = 0; i < 12; ++i) if (posed_with[i] == bones) posed_with[i] = 0u;
    posed_with[poses++ % 12u] = bones;
    const int *chest = NULL;
    const uint8_t *hangs = NULL;
    for (int i = 0; i < CHESTS && sc2_chest_size != 1.0f && !sc2_net_live; ++i)
        if (chests[i].matrices == bones && bones != 0u && chests[i].joints[0] >= 0 && chests[i].joints[1] >= 0 &&
            swings - chests[i].moved < 600u) { chest = chests[i].joints; hangs = chests[i].hangs; }
    if ((size + smooth_size + wrap_size == 0u || smooth == NULL) && chest == NULL) return;
    uint32_t count = 0u;
    for (uint32_t i = 0; i < 4u; ++i) count += *recomp_memory_u32(model + 4u * i);
    const uint32_t which = *recomp_memory_u32(0x0038c4b4u);
    if (which > 1u || count > 65535u) return;
    uint8_t *const points = recomp_memory_ram(*recomp_memory_u32(model + 0x14u + 4u * which), (size_t)count * 32u);
    if (points == NULL) return;
    /* SC2_POSE_DUMP=<file> (the suit maker's tests): for every model posed that has a block, "POSE", the matrices' address,
       points, 256 joint matrices; for the 24 after the first SC2_POSE_DUMP_POINTS its points too, as the bones alone put them
       and in the end */
    static FILE *dump;
    static int asked, calls, from = -1;
    if (!asked) {
        const char *const name = getenv("SC2_POSE_DUMP");
        asked = 1;
        if (getenv("SC2_POSE_DUMP_POINTS") != NULL) from = atoi(getenv("SC2_POSE_DUMP_POINTS"));
        if (name != NULL) dump = fopen(name, "wb");
    }
    const bool whole = dump != NULL && from >= 0 && ++calls > from && calls <= from + 24;
    if (dump != NULL) {
        const uint8_t *const joints = recomp_memory_ram(bones, 256u * 64u);
        const uint32_t head[4] = {0x45534f50u, bones, count, (uint32_t)whole};
        if (joints != NULL) {
            fwrite(head, 4u, 4u, dump);
            fwrite(joints, 64u, 256u, dump);
            if (whole) fwrite(points, 32u, count, dump);
        }
    }
    if (chest != NULL) {
        const uint32_t per[4] = {*recomp_memory_u32(model), *recomp_memory_u32(model + 4u), *recomp_memory_u32(model + 8u),
                                 *recomp_memory_u32(model + 12u)};
        const uint32_t table = *recomp_memory_u32(model + 0x10u), points_at = *recomp_memory_u32(model + 0x14u);
        size_t room = ((size_t)per[0] + 2u * (size_t)per[1] + 3u * (size_t)per[2] + 8u * (size_t)per[3]) * 32u;
        const uint8_t *influences = recomp_memory_ram(table, room);
        if (influences != NULL && points_at != 0u) sc2_chest_resize(influences, room, per, chest, hangs, sc2_chest_size, points);
    }
    if (size + smooth_size + wrap_size == 0u || smooth == NULL) return;
    if (smooth_size != 0u) sc2_smooth_skin(smooth, points, count);
    if (wrap_size != 0u && wrap != NULL) sc2_wrap_cloth(wrap, points, count);
    for (int straps = 0; size != 0u && straps < 8; ++straps) {   /* one block after another, each filled up to 4 bytes */
        block = recomp_memory_ram(at, size);
        if (block == NULL) return;
        if (sc2_strap_size(block) == 0u) break;
        sc2_strap_pull(block, points, count);
        at += (uint32_t)((size + 3u) & ~(size_t)3u);
        block = recomp_memory_ram(at, SC2_STRAP_HEADER);
        size = block != NULL ? sc2_strap_size(block) : 0u;
    }
    block = recomp_memory_ram(at, SC2_STRAP_HEADER);
    size = block != NULL ? sc2_tassel_size(block) : 0u;
    for (int parts = 0; size != 0u && parts < 2; ++parts) {   /* a fringe, a skirt */
        if ((block = recomp_memory_ram(at, size)) == NULL) break;
        sc2_tassel_swing(block, points, count, at, which);
        at += (uint32_t)((size + 3u) & ~(size_t)3u);
        block = recomp_memory_ram(at, SC2_STRAP_HEADER);
        size = block != NULL ? sc2_tassel_size(block) : 0u;
    }
    if (dump != NULL) {
        if (whole) fwrite(points, 32u, count, dump);
        fflush(dump);
    }
    sc2_fit_colour(model, points, count);
}

RecompFunction recomp_sc2_hooks_lookup_manual(uint32_t address)
{
    switch (address) {
    case 0x00023c30u: return skin_pose;
    case 0x00043ab0u: return costume_is;
    case 0x00047440u: return outfit_row;
    case 0x00052b40u: return final_scene;
    case 0x00053b40u: return team_member_set;
    case 0x000f3f90u: return mission_fighter;
    case 0x000594d0u: return loading_picture;
    case 0x00056250u: return next_opponent;
    case 0x000523a0u: return survival_draw_allowed;
    case 0x00090280u: return movie_scene_update;
    case 0x000843b0u: return swing_update;
    case 0x00044360u: return weapon_bones_set;
    case 0x0004E150u: return title_pick;
    case 0x0004b420u: return weapon_shape;
    case 0x00036ba0u: return replay_record;
    case 0x00036c50u: return replay_play;
    case 0x0003bed0u: return fight_setup;
    case 0x000502a0u: return scene_switch;
    case 0x0002abc0u: return sprite_draw;
    case 0x0006a190u: return cell_place;
    case 0x0006a6e0u: return cell_frame;
    case 0x0006b000u: return cursor_move;
    case 0x000698d0u: return character_available_bonus;
    case 0x000566f0u: return weapon_item;
    case 0x00036a70u: return roster_place;
    case 0x00036a40u: return roster_character;
    case 0x000f1390u: return character_float;
    case 0x000d24f0u: return result_name;
    case 0x000d29a0u: return beaten_list;
    case 0x000d2980u: return beaten_list;
    case 0x000d2c90u: return results_frame;
    case 0x000d2990u: return results_frame;
    case 0x000569f0u: return character_item;
    case 0x00056a00u: return character_ending;
    case 0x00055010u: return second_fighter;
    case 0x00046550u: return bonus_fighter;
    case 0x000dcfa0u: return gallery_grid;
    case 0x000dd5b0u: return gallery_cells;
    case 0x000528e0u: return boss_form;
    case 0x0001c2b0u: return random_seed;
    case 0x00103a75u: return query_performance_counter;
    case 0x00145a40u: return rand_hook;
    case 0x00146610u: return memory_move;
    case 0x000331b0u: return layer_2d;
    case 0x0002ed80u: return box_fill;
    case 0x000569b0u: return profile_item;
    case 0x00077520u: return museum_characters;
    case 0x0002ec90u: return box_frame;
    case 0x00032630u: return frame_begins;
    case 0x00029e50u: return load_check;
    case 0x000344d0u: return data_region;
    case 0x00020080u: return heap_allocate;
    case 0x0002a350u: return leave_for_dashboard;
    case 0x000de480u: return arcade_ending;
    case 0x0004a090u: return fight_step;
    default: break;
    }
    const RecompFunction voices = sc2_voices_lookup(address);
    if (voices) return voices;
    const RecompFunction movie = sc2_movie_lookup(address);
    if (movie) return movie;
    const RecompFunction items = sc2_guest_items_lookup(address);
    if (items) return items;
    const RecompFunction records = sc2_records_lookup(address);
    if (records) return records;
    const RecompFunction rankings = sc2_rankings_lookup(address);
    if (rankings) return rankings;
    const RecompFunction bonus = sc2_bonus_fighters_lookup(address);
    if (bonus) return bonus;
    const RecompFunction music = sc2_guest_music_lookup(address);
    if (music) return music;
    const RecompFunction gallery = sc2_guest_gallery_lookup(address);
    if (gallery) return gallery;
    const RecompFunction profiles = sc2_guest_profiles_lookup(address);
    if (profiles) return profiles;
    const RecompFunction unlock = sc2_wm_unlock_lookup(address);
    return unlock ? unlock : sc2_wm_select_lookup(address);
}
