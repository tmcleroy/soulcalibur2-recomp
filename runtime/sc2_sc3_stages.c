/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Soulcalibur III's stages as more versions of the stage select's cells.

   The stage select (0x726E0 sets it up) has 16 cells, one 12-byte record each at 0x17A7F0: s16 stage (-1 random),
   s16 count of versions, then four picture bytes and four version numbers, one of each per version. Ten cells (stages
   1-10) have one version; 12 and 13 have two, 14 four, 15 and 16 three (their Weapon Master versions). A pick passes
   stage and version to 0x58FD0, which keeps them at [0x398770] and [0x398774] and the stage word, version << 8 | stage,
   at [0x39876C]. 0x58980(stage, version) gives the stage's first /3 entry: table[stage] (0x1A2348, s16 each) plus 7 a
   version, each version seven entries (its model pack, then a pack at +1 and one at +3 the fight reads with 0x58A30
   and 0x58A50; the rest empty).

   SC3 stage k (from 0) is version 1 + k / 10 of cell 1 + k % 10; its seven entries are /3 from FIRST + 7k on
   (FIRST is the disc's entry count, 404). The rest of the game sees the cell's own stage: its rules, its name. */
#include "sc2_hooks.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void sub_00058980(void);

enum {
    CELLS = 0x0017A7F0u,     /* 16 records of 12 bytes */
    FIRST = 404u,            /* the disc's /3 entries */
    MAX_STAGES = 30u,
};

static unsigned stages;      /* SC3 stages in the file (SC2_SC3_STAGES) */

static unsigned stage_count(void)
{
    static bool read;
    if (!read) {
        read = true;
        const char *given = getenv("SC2_SC3_STAGES");
        stages = given ? (unsigned)atoi(given) : 0u;
        if (stages > MAX_STAGES) stages = MAX_STAGES;
    }
    return stages;
}

void sc2_sc3_stages_init(void)
{
    static bool done;
    if (done || stage_count() == 0u) return;
    done = true;
    for (unsigned k = 0; k < stages; ++k) {
        uint8_t *cell = recomp_memory(CELLS + 12u * (1u + k % 10u), 12u);
        const unsigned version = 1u + k / 10u;
        const uint16_t count = (uint16_t)(cell[2] | cell[3] << 8);
        if (count != version) continue;   /* (one cell's versions in order) */
        cell[4 + count] = cell[4];        /* (the cell's own picture, for now) */
        cell[8 + count] = (uint8_t)version;
        cell[2] = (uint8_t)(count + 1u);
    }
    fprintf(stderr, "recomp sc2: %u Soulcalibur III stages on the stage select\n", stages);
}

/* The SC3 stage at this stage and version, or -1. */
static int sc3_stage(uint32_t stage, uint32_t version)
{
    if (version == 0u || version > 3u) return -1;
    for (unsigned cell = 1; cell <= 10; ++cell) {
        if (*(const int16_t *)(const void *)recomp_memory(CELLS + 12u * cell, 2u) != (int16_t)stage) continue;
        const unsigned k = (version - 1u) * 10u + (cell - 1u);
        return k < stage_count() ? (int)k : -1;
    }
    return -1;
}

/* 0x58980 (cdecl stage, version; version -1: the stage's bits 8 on), and 0x589F0, which only jumps there. */
static void stage_entry(void)
{
    const uint32_t esp = recomp_runtime.registers.esp;
    const uint32_t word = *recomp_memory_u32(esp + 4u);
    uint32_t version = *recomp_memory_u32(esp + 8u);
    if (version == 0xFFFFFFFFu) version = (uint32_t)((int32_t)word >> 8);
    const int k = stage_count() ? sc3_stage(word & 0xFFu, version) : -1;
    if (k < 0) {
        sub_00058980();
        return;
    }
    recomp_runtime.registers.eax = FIRST + 7u * (uint32_t)k;
    recomp_runtime.registers.esp += 4u;   /* (the original's ret) */
}

RecompFunction sc2_sc3_stages_lookup(uint32_t address)
{
    return address == 0x00058980u || address == 0x000589F0u ? stage_entry : NULL;
}
