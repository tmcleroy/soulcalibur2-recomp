/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Raphael's lines against Link and Heihachi in his Character Profile.

   Raphael is the one fighter with lines for the guest, the one of each disc: in his sound table (the same on every disc)
   the scene lines (kind 0x800D) 4 and 5 are said to Heihachi, 6 and 7 to Link and 8 to 10 to Spawn. The profile viewer
   (0x80FA0) lists what part 32 + character (64 + character with the English voices) of its pack names, and each disc's
   names its own guest's only: the Xbox's 0-3 and 8-10, the PS2's 0-3, 4 and 5. The recordings and the texts of all of
   them are on the Xbox's disc, so the list gets the loaded guests' lines here.

   A list is a u32 count, that many {u16 kind, u16 line}, a u16 count and that many u16, the order shown; the viewer
   keeps where its lines and order are (+0x68, +0x6C) and the order's count (+0x78) as it is set up, in its first frame.
   A line's text is the same row of a table of {s16 group, s16 text} (0x369510: a pointer a character, 33 for the
   Japanese voices, then 33 for the English), which only the viewer reads. */
#include "sc2_hooks.h"
#include "sc2_guest.h"
#include "sc2_voices.h"
#include "kernel_abi.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

extern void sub_00080FA0(void);
extern uint32_t recomp_kernel_allocate_pool(uint32_t size);

enum {
    SHOWN_FIGHTER = 0x00398A08u, STEP_FRAME = 0x0039896Cu, VIEWERS = 0x003982D4u,
    ENGLISH = 0x00398A88u, TEXTS = 0x00369510u, CHARACTERS = 33,
    LINES = 0x68u, ORDER = 0x6Cu, ORDER_COUNT = 0x78u,
    RAPHAEL = 21, SCENE_LINE = 0x800D, LAST_SHARED = 3,
    MOST = 200,   /* (his lists have 102 and 90 lines) */
};

typedef struct {
    uint16_t kind, line;
} Line;
typedef struct {
    int16_t group, text;
} Text;
typedef struct {
    Line lines[MOST];
    Text texts[MOST];
    uint16_t order[MOST];
} List;

static const struct {
    uint16_t character, line;
    int16_t text[2];   /* with the Japanese voices, with the English */
} added[] = {{28, 4, {41, 33}}, {28, 5, {42, 34}}, {27, 6, {43, 39}}, {27, 7, {44, 40}}};

static uint32_t list_at[2];
static uint32_t own_texts[2];

static void add_lines(uint32_t viewer, unsigned english)
{
    const uint32_t lines_at = *recomp_memory_u32(viewer + LINES), order_at = *recomp_memory_u32(viewer + ORDER);
    const uint32_t shown = *recomp_memory_u32(viewer + ORDER_COUNT);
    const uint32_t texts_at = TEXTS + 4u * (RAPHAEL + CHARACTERS * english);
    const uint32_t count = *recomp_memory_u32(lines_at - 4u);
    const unsigned most = MOST - sizeof added / sizeof *added;
    if (count > most || shown > most) return;
    if (own_texts[english] == 0u) own_texts[english] = *recomp_memory_u32(texts_at);
    if (list_at[english] == 0u) list_at[english] = recomp_kernel_allocate_pool(sizeof(List));
    if (list_at[english] == 0u) return;

    List list = {0};
    memcpy(list.lines, recomp_memory(lines_at, 4u * count), 4u * count);
    memcpy(list.texts, recomp_memory(own_texts[english], 4u * count), 4u * count);
    memcpy(list.order, recomp_memory(order_at, 2u * shown), 2u * shown);
    uint32_t at = 0;
    while (at < count && (list.lines[at].kind != SCENE_LINE || list.lines[at].line != LAST_SHARED)) ++at;
    if (at++ >= count) return;
    Line lines[sizeof added / sizeof *added];
    Text texts[sizeof added / sizeof *added];
    uint32_t more = 0;
    for (size_t i = 0; i < sizeof added / sizeof *added; ++i) {
        if (!sc2_guest_loaded(added[i].character)) continue;
        lines[more] = (Line){SCENE_LINE, added[i].line};
        texts[more++] = (Text){-1, added[i].text[english]};
    }
    memmove(list.lines + at + more, list.lines + at, 4u * (count - at));
    memcpy(list.lines + at, lines, 4u * more);
    memmove(list.texts + at + more, list.texts + at, 4u * (count - at));
    memcpy(list.texts + at, texts, 4u * more);
    /* (the order rises: the new ones go before the first after them) */
    uint32_t place = 0;
    while (place < shown && list.order[place] < at) ++place;
    memmove(list.order + place + more, list.order + place, 2u * (shown - place));
    for (uint32_t i = place + more; i < shown + more; ++i) list.order[i] = (uint16_t)(list.order[i] + more);
    for (uint32_t i = 0; i < more; ++i) list.order[place + i] = (uint16_t)(at + i);

    const uint32_t base = list_at[english];
    memcpy(recomp_memory(base, sizeof list), &list, sizeof list);
    *recomp_memory_u32(texts_at) = base + (uint32_t)offsetof(List, texts);
    *recomp_memory_u32(viewer + LINES) = base + (uint32_t)offsetof(List, lines);
    *recomp_memory_u32(viewer + ORDER) = base + (uint32_t)offsetof(List, order);
    *recomp_memory_u32(viewer + ORDER_COUNT) = shown + more;
}

/* 0x80FA0(): the profile viewer, a frame of it, in the language the fighter shown speaks (sc2_voices.h) */
static void viewer_frame(void)
{
    const bool setup = *recomp_memory_u32(STEP_FRAME) == 0u;
    sub_00080FA0();
    const uint32_t fighter = *recomp_memory_u32(SHOWN_FIGHTER);
    if (!setup || fighter == 0u || (!sc2_guest_loaded(27u) && !sc2_guest_loaded(28u))) return;
    if (*(const int16_t *)(const void *)recomp_memory(fighter + 0x58u, 2u) != RAPHAEL) return;
    const uint32_t viewer = *recomp_memory_u32(VIEWERS + 0x38u * (*recomp_memory(fighter, 1u) ^ 1u));
    add_lines(viewer, *recomp_memory_u32(ENGLISH) != 0u);
}

static void profile_viewer(void)
{
    const uint32_t before = sc2_voices_begin(*recomp_memory_u32(SHOWN_FIGHTER));
    viewer_frame();
    sc2_voices_end(before);
}

RecompFunction sc2_guest_profiles_lookup(uint32_t address)
{
    return address == 0x00080FA0u ? profile_viewer : NULL;
}
