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
   (FIRST is the disc's entry count, 404), its picture the bank's (/2/10's) last pictures from
   sc2_guest_sc3_first_picture() on (after the disc's 148 and the other guests' own), its music track k of the AFS
   archive the guests' builder writes beside the file (guest/sc3.h; runner.cpp maps it as D:\sc3-music.afs). The
   rest of the game sees the cell's own stage: its rules, its name. */
#include "sc2_hooks.h"
#include "sc2_guest.h"
#include "kernel_abi.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

extern void sub_00058980(void);
extern uint32_t recomp_kernel_allocate_pool(uint32_t size);

enum {
    CELLS = 0x0017A7F0u,     /* 16 records of 12 bytes */
    FIRST = 404u,            /* the disc's /3 entries */
    MAX_STAGES = 30u,
    STAGE = 0x00398770u,     /* the stage picked, and at +4 its version (0x58FD0) */
    ADXT_HANDLE = 0x00604630u,
};

static unsigned stages;      /* SC3 stages in the guests' file */

static unsigned stage_count(void)
{
    stages = sc2_guest_sc3_stages();
    if (stages > MAX_STAGES) stages = MAX_STAGES;
    return stages;
}

static uint32_t call_guest(uint32_t address, const uint32_t *args, unsigned count)
{
    const RecompRegisters saved = recomp_runtime.registers;
    kernel_call_guest(address, args, count);
    const uint32_t result = recomp_runtime.registers.eax;
    recomp_runtime.registers = saved;
    return result;
}

static bool music_loaded;
static bool music_ready(void);
static void load_music(void);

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
        cell[4 + count] = (uint8_t)(sc2_guest_sc3_first_picture() + k);   /* (the bank's last) */
        cell[8 + count] = (uint8_t)version;
        cell[2] = (uint8_t)(count + 1u);
    }
    load_music();
    fprintf(stderr, "recomp sc2: %u Soulcalibur III stages on the stage select%s\n", stages,
            music_loaded ? ", with their music" : "");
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

/* The music: Soulcalibur III's stage tracks are an AFS the runner gives the game as D:\sc3-music.afs (beside the
   guests' file), file k stage k's. It is loaded as CRI partition MUSIC_PARTITION (ADXF_LoadPartitionNw, 0x10C830, as
   the game loads bgm.afs as partition 0: 0x84FD0) when the stages are set up; the music start (0xF0360,
   runtime/sc2_guest_music.c) plays an SC3 stage's own where it would play the stage's music (the request's low byte
   1 to 16), streamed with ADXT_StartAfs (0x10C860) as the game's own. */
enum { MUSIC_PARTITION = 2u, PARTITION_INFO_SIZE = 0x1000u };


static void load_music(void)
{
    if (!sc2_sc3_music_given()) return;
    static const char name[] = "D:\\sc3-music.afs";
    const uint32_t at = recomp_kernel_allocate_pool(PARTITION_INFO_SIZE + sizeof name);
    if (at == 0u) return;
    memset(recomp_memory(at, PARTITION_INFO_SIZE + sizeof name), 0, PARTITION_INFO_SIZE + sizeof name);
    memcpy(recomp_memory(at + PARTITION_INFO_SIZE, sizeof name), name, sizeof name);
    const uint32_t args[] = {MUSIC_PARTITION, at + PARTITION_INFO_SIZE, 0u, at};
    call_guest(0x10C830u, args, 4u);
    music_loaded = true;
    music_ready();
}

/* ADXF_GetPtStat (0x10C790): 3 once the partition is read, and polling it finishes the load (the game polls it each
   frame, 0x85090) */
static bool music_ready(void)
{
    static bool ready;
    for (unsigned i = 0; !ready && music_loaded && i < 64u; ++i) {
        const uint32_t args[] = {MUSIC_PARTITION};
        ready = call_guest(0x10C790u, args, 1u) == 3u;
    }
    return ready;
}

int sc2_sc3_music_start(uint32_t request)
{
    const uint32_t low = request & 0xFFu;
    if (!music_loaded || stage_count() == 0u || low < 1u || low > 16u) return 0;
    const int k = sc3_stage(*recomp_memory_u32(STAGE), *recomp_memory_u32(STAGE + 4u));
    if (k < 0) return 0;
    if (!music_ready()) {
        fprintf(stderr, "recomp sc2: Soulcalibur III's music is not loaded\n");
        return 0;
    }
    fprintf(stderr, "recomp sc2: music request %#x: Soulcalibur III stage %d's\n", request, k);
    const uint32_t handle = *recomp_memory_u32(ADXT_HANDLE);
    const uint32_t stop[] = {handle, 1u}, start[] = {handle, MUSIC_PARTITION, (uint32_t)k}, fade[] = {2u, 0x3F800000u};
    call_guest(0x10AF90u, stop, 2u);
    call_guest(0x10C860u, start, 3u);
    *recomp_memory_u32(0x0055C1DCu) = 2u;
    call_guest(0xEE510u, fade, 2u);
    return 1;
}

RecompFunction sc2_sc3_stages_lookup(uint32_t address)
{
    return address == 0x00058980u || address == 0x000589F0u ? stage_entry : NULL;
}
