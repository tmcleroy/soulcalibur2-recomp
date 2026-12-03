/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The cheat that opens Weapon Master's whole map, and nothing else (the menu's Unlock Weapon Master).

   A profile's progress is in its record (the pointer at 0x605470: 0x230 bytes, saved by Weapon Master's own Save
   Data):
   - +0x24: 16 chapter states, a byte each: 0 not on the map, 1 new (the map shows it appearing and makes it 2), 2 on
     the map, 3 entered (its story has been told), 4 cleared.
   - +0x34: 58 stage words, the chapters' one after another. The top four bits are the roads open out of the stage
     (up, down, left, right); 0x08000000 cleared; 0x04000000 its road has been shown opening; the low twelve bits
     and the twelve above them count its tries and clears. 58 more words at +0x11C are the same for the stage's
     second mission, where the road bits are the roads still to be shown opening.
   - +0x208: the times the last stage has been cleared. Above 0, a cleared stage offers its second mission.
   The chapters are at 0x36A458, 24 bytes each: the stages' number and their table, 28 bytes a stage (+4: the chapter
   and stage each of the four roads leads to, -1 for none).

   The map (scene 28) is built by 0x100600 each time it opens: from the profile or a mission (the selects are drawn
   over it). It makes its sprites for the chapters on the map then, and a profile loaded later replaces the record, so
   the cheat waits for that and fills the record just before. Chosen on the map, it opens the map again.

   The counts are left as they are: the game tells a first clear by them, so the first clears' stories and the ending
   still come when a stage is really cleared. */
#include "sc2_hooks.h"
#include "kernel_abi.h"

#include <stdbool.h>
#include <stdio.h>

extern void sub_00100600(void);

enum {
    RECORD = 0x00605470u,      /* the pointer to the profile's record */
    CHAPTERS = 0x0036A458u,
    CHAPTER_COUNT = 16, CHAPTER_SIZE = 24,
    STAGE_COUNT = 58, STAGE_SIZE = 28, STAGE_ROADS = 4,
    STATES = 0x24, STAGES = 0x34, TIMES_FINISHED = 0x208,
    ON_THE_MAP = 2,
    SCENE = 0x00398700u, NEXT_SCENE = 0x00398704u, SCENE_TASK = 0x0039871Cu,
    MAP_SCENE = 28,
    MAP_STATE = 0x00605478u,   /* the map's: 0x103 to 0x105 while the player moves about it */
    MAP_FIRST = 0x103, MAP_LAST = 0x105,
};
#define ROAD_UP 0x80000000u    /* down, left and right are the bits below it */
#define CLEARED 0x08000000u
#define ROAD_SHOWN 0x04000000u

static bool asked;

void sc2_wm_unlock(void)
{
    asked = true;
    /* On the map: the scene asked for again and its task ended, as the game's scene switch (0x502A0) does */
    const uint32_t state = *recomp_memory_u32(MAP_STATE);
    const uint32_t task = *recomp_memory_u32(SCENE_TASK);
    if (*recomp_memory_u32(SCENE) == MAP_SCENE && task != 0u && state >= MAP_FIRST && state <= MAP_LAST) {
        *recomp_memory_u32(NEXT_SCENE) = MAP_SCENE;
        *(uint16_t *)(void *)recomp_memory(task + 0x28u, 2u) = 1u;
    }
}

static void open_everything(uint32_t record)
{
    unsigned word = 0;
    for (unsigned c = 0; c < CHAPTER_COUNT; ++c) {
        const uint32_t chapter = CHAPTERS + c * CHAPTER_SIZE;
        const uint32_t stages = *recomp_memory_u32(chapter);
        const uint32_t table = *recomp_memory_u32(chapter + 4u);
        uint8_t *state = recomp_memory(record + STATES + c, 1u);
        if (*state < ON_THE_MAP) *state = ON_THE_MAP;
        for (uint32_t s = 0; s < stages && word < STAGE_COUNT; ++s, ++word) {
            const int8_t *roads = (const int8_t *)recomp_memory(table + s * STAGE_SIZE + STAGE_ROADS, 8u);
            uint32_t open = CLEARED | ROAD_SHOWN;
            for (unsigned way = 0; way < 4u; ++way)
                if (roads[2u * way] >= 0 && roads[2u * way + 1u] >= 0) open |= ROAD_UP >> way;
            *recomp_memory_u32(record + STAGES + 4u * word) |= open;
        }
    }
    uint32_t *finished = recomp_memory_u32(record + TIMES_FINISHED);
    if (*finished == 0u) *finished = 1u;
    fprintf(stderr, "recomp sc2: Weapon Master's map opened: %u stages\n", word);
}

/* 0x100600: the map opens */
static void map_opens(void)
{
    const uint32_t record = *recomp_memory_u32(RECORD);
    if (asked && record != 0u && !sc2_net_live) {
        asked = false;
        open_everything(record);
    }
    sub_00100600();
}

RecompFunction sc2_wm_unlock_lookup(uint32_t address)
{
    return address == 0x00100600u ? map_opens : NULL;
}
