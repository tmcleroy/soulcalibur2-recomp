/* The guests in the modes' rankings: Arcade, Time Attack, Survival and the others, shown after a result, in Options >
   Records and by the title screen.

   The rankings (0x347218, thiscall `this` of the routines below) are 14 tables of 20 rows of 0x1C bytes, found by kind
   (0xC5230). Two, kinds 5 and 0xD, are Team Battle's, a row for each team. In the other 12 every one of the roster's
   first 20 places (0x19CA20) has its one row, its character's best, and a new best moves that row up (0xC53A0).
   A row: the place (byte +0), the costume (+1), seven bytes only a team's row uses (+2), the player's name (+9, 10
   characters and a 0), minutes, seconds and hundredths (+0x15), and the wins (dword +0x18, Survival's kinds 4 and 0xA
   to 0xC, where more wins go first and then the shorter time; the others go by the time alone).
   The first N rows are shown and take part, N being how many of the 20 places are unlocked.

   Link and Heihachi (places 24 and 25, sc2_hooks.c) had no row, so no result of theirs was ever taken and they were on
   no list. Each has a row in each of the 12 here. The game's tables stay as they are, and so do their bytes in the save:
   a guest's row is kept apart (guest memory; in the save with the other extra bytes, sc2_guest_items.c) with the number
   of the table's rows above it, and the routines that add and read rows work on the two together:
     0xC53A0 takes a result;
     0xC5230 finds a table: for 0xC5EB0, which reads one row for a list, it is one with the guests' rows in it;
     0x6E170 sets the character select up, with each character's most wins for Survival's;
     the lists count two rows more (0xC3070 and 0xC7F20, sc2_records.c).
   Their first rows are the one Spawn has on the Xbox disc, just after his: he is the guest at that place of the roster,
   as Heihachi is on the PlayStation 2 disc and Link on the GameCube's. */
#include "sc2_hooks.h"
#include "sc2_guest.h"
#include "sc2_version.h"
#include "kernel_abi.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

extern void sub_000C5230(void);
extern void sub_000C53A0(void);
extern void sub_0006E170(void);
extern uint32_t recomp_kernel_allocate_pool(uint32_t size);

enum {
    RANKINGS = 0x00347218u,
    CHANGED = 0x1EA4u,        /* a flag of the rankings': something to save */
    KINDS = 14u,
    ROWS = 20u,               /* a table's, and the roster's places that have one */
    GUEST_PLACE = 24u,        /* Link's; Heihachi's is the next */
    GUESTS = 2u,
    ALL = ROWS + GUESTS,
    RANK_NAMES = 0x001A1F08u, /* the result's " 1ST" to "20TH", a pointer each (not in the European release) */
};

typedef struct { uint8_t b[0x1C]; } Row;

enum { PLACE = 0u, COSTUME = 1u, NAME = 9u, NAME_LENGTH = 10u, TIME = 0x15u, WINS = 0x18u };

/* a guest's row and how many of the table's 20 are above it; a ranking's two are in their own order */
typedef struct {
    Row row;
    uint32_t above;
} GuestRow;

/* in guest memory, so that a save state has them */
typedef struct {
    GuestRow guests[KINDS][GUESTS];
    Row merged[ALL];          /* what 0xC5EB0 is given */
    char names[3][8];         /* the ranks 20 to 22 */
} Memory;

static uint32_t memory_at;    /* or 0 before the guests load */
static bool tables_only;      /* the game's tables as they are, for 0x6E170 */

static Memory *memory(void)
{
    return (Memory *)(void *)recomp_memory(memory_at, sizeof(Memory));
}

static uint32_t call_guest(uint32_t address, const uint32_t *args, unsigned count)
{
    const RecompRegisters saved = recomp_runtime.registers;
    kernel_call_guest(address, args, count);
    const uint32_t result = recomp_runtime.registers.eax;
    recomp_runtime.registers = saved;
    return result;
}

bool sc2_rankings_kind(uint32_t kind)
{
    return kind < KINDS && kind != 5u && kind != 0x0Du;
}

static bool by_wins(uint32_t kind)
{
    return kind == 4u || (kind >= 0x0Au && kind <= 0x0Cu);
}

static uint32_t row_wins(const Row *row)
{
    uint32_t wins;
    memcpy(&wins, row->b + WINS, 4u);
    return wins;
}

static bool better(uint32_t kind, const Row *a, const Row *b)
{
    if (by_wins(kind) && row_wins(a) != row_wins(b)) return row_wins(a) > row_wins(b);
    return memcmp(a->b + TIME, b->b + TIME, 3u) < 0;
}

static Row *table(uint32_t kind)
{
    const RecompRegisters saved = recomp_runtime.registers;
    recomp_runtime.registers.ecx = RANKINGS;
    const uint32_t args[] = {kind};
    tables_only = true;
    kernel_call_guest(0x000C5230u, args, 1u);
    tables_only = false;
    const uint32_t at = recomp_runtime.registers.eax;
    recomp_runtime.registers = saved;
    return (Row *)(void *)recomp_memory(at, ROWS * sizeof(Row));
}

/* how many of the roster's first 20 places are unlocked (0x56840(character, 0) of 2 or more): the rows shown */
static unsigned rows_shown(void)
{
    unsigned count = 0;
    for (uint32_t place = 0; place < ROWS; ++place) {
        const uint32_t of_place[] = {place};
        const uint32_t args[] = {call_guest(0x00036A40u, of_place, 1u), 0u};
        if ((int32_t)call_guest(0x00056840u, args, 2u) >= 2) ++count;
    }
    return count;
}

static bool guest_here(uint32_t place)
{
    return place >= GUEST_PLACE && place < GUEST_PLACE + GUESTS && sc2_guest_loaded(27u + (place - GUEST_PLACE));
}

/* A ranking with the guests' rows in their places, all 22 (a guest not loaded has its row too, not shown) */
typedef struct {
    Row row[ALL];
    bool shown[ALL];
} Ranking;

static void read_ranking(uint32_t kind, Ranking *out)
{
    const Row *rows = table(kind);
    const GuestRow *guests = memory()->guests[kind];
    const unsigned open = rows_shown();
    unsigned n = 0, g = 0;
    for (unsigned i = 0; i <= ROWS; ++i) {
        for (; g < GUESTS && (guests[g].above <= i || i == ROWS); ++g, ++n) {
            out->row[n] = guests[g].row;
            out->shown[n] = guest_here(guests[g].row.b[PLACE]);
        }
        if (i == ROWS) break;
        out->row[n] = rows[i];
        out->shown[n++] = i < open;
    }
}

static void write_ranking(uint32_t kind, const Ranking *in)
{
    Row *rows = table(kind);
    GuestRow *guests = memory()->guests[kind];
    unsigned i = 0, g = 0;
    for (unsigned n = 0; n < ALL; ++n) {
        const uint8_t place = in->row[n].b[PLACE];
        if (place >= GUEST_PLACE && place < GUEST_PLACE + GUESTS) {
            guests[g].row = in->row[n];
            guests[g++].above = i;
        } else {
            rows[i++] = in->row[n];
        }
    }
}

/* 0xC53A0(only asked, kind, character, costume, name or 0, minutes, seconds, hundredths, wins), thiscall: the rank a
   result gets (0 the first) or -1, and unless only asked, the character's row moved there with it */
static void result_taken(void)
{
    const uint32_t esp = recomp_runtime.registers.esp;
    const uint32_t kind = *recomp_memory_u32(esp + 8u);
    if (memory_at == 0u || !sc2_rankings_kind(kind)) {
        sub_000C53A0();
        return;
    }
    const uint32_t character = *recomp_memory_u32(esp + 12u) & 0xFFu;
    const uint32_t name = *recomp_memory_u32(esp + 20u);
    const uint32_t wins = *recomp_memory_u32(esp + 36u);
    const uint32_t of_character[] = {character};
    static const uint8_t most[3] = {99u, 59u, 99u};
    Row result = {{0}};
    result.b[PLACE] = (uint8_t)call_guest(0x00036A70u, of_character, 1u);
    result.b[COSTUME] = *recomp_memory(esp + 16u, 1u);
    if (name != 0u) memcpy(result.b + NAME, recomp_memory(name, NAME_LENGTH), NAME_LENGTH);
    for (unsigned k = 0; k < 3u; ++k) {
        const uint8_t part = *recomp_memory(esp + 24u + 4u * k, 1u);
        result.b[TIME + k] = part < most[k] ? part : most[k];
    }
    const uint32_t kept = wins < 99999u ? wins : 99999u;
    memcpy(result.b + WINS, &kept, 4u);

    Ranking ranking;
    read_ranking(kind, &ranking);
    unsigned own = 0;
    while (own < ALL && !(ranking.shown[own] && ranking.row[own].b[PLACE] == result.b[PLACE])) ++own;
    uint32_t rank = 0xFFFFFFFFu;
    if (own < ALL && better(kind, &result, &ranking.row[own])) {
        unsigned to = 0;
        rank = 0u;
        for (; to < own; ++to) {
            if (!ranking.shown[to]) continue;
            if (better(kind, &result, &ranking.row[to])) break;
            ++rank;
        }
        if (*recomp_memory_u32(esp + 4u) == 0u) {
            for (unsigned k = own; k > to; --k) {
                ranking.row[k] = ranking.row[k - 1u];
                ranking.shown[k] = ranking.shown[k - 1u];
            }
            ranking.row[to] = result;
            write_ranking(kind, &ranking);
            *recomp_memory_u32(recomp_runtime.registers.ecx + CHANGED) |= 1u;
        }
        /* The result's screens take a rank past the 20th for the 20th (0x53580): its name is the rank's own now. (The
           European release has the names among its texts, and says 20th for the two after it.) */
        if (!SC2_PAL) *recomp_memory_u32(RANK_NAMES + 4u * (ROWS - 1u)) =
            memory_at + (uint32_t)offsetof(Memory, names) + 8u * (rank < ROWS ? 0u : rank - (ROWS - 1u));
    }
    recomp_runtime.registers.eax = rank;
    recomp_runtime.registers.esp += 4u + 36u;
}

/* 0xC5230(kind), thiscall: a ranking's table. 0xC5EB0(row out, kind, rank) asks for the row it reads. */
static void table_found(void)
{
    const uint32_t esp = recomp_runtime.registers.esp;
    const uint32_t kind = *recomp_memory_u32(esp + 4u);
    if (memory_at == 0u || tables_only || *recomp_memory_u32(esp) != 0x000C5EBDu || !sc2_rankings_kind(kind)) {
        sub_000C5230();
        return;
    }
    Ranking ranking;
    read_ranking(kind, &ranking);
    Row *merged = memory()->merged;
    memset(merged, 0, sizeof memory()->merged);
    for (unsigned n = 0, k = 0; n < ALL; ++n)
        if (ranking.shown[n]) merged[k++] = ranking.row[n];
    recomp_runtime.registers.eax = memory_at + (uint32_t)offsetof(Memory, merged);
    recomp_runtime.registers.esp += 8u;
}

/* 0x6E170, thiscall: the character select set up. In Survival (the mode at 0x39895E is 6) it keeps each character's
   most wins (a word each at +0x148, by ID, up to 999) from the 20 rows of the course's ranking (0x398964). */
static void select_set_up(void)
{
    const uint32_t select = recomp_runtime.registers.ecx;
    tables_only = true;
    sub_0006E170();
    tables_only = false;
    if (memory_at == 0u || *(const int16_t *)(const void *)recomp_memory(0x0039895Eu, 2u) != 6) return;
    const uint32_t course = *recomp_memory_u32(0x00398964u);
    const uint32_t kind = course >= 8u && course <= 10u ? 0x0Au + (course - 8u) : 4u;
    for (unsigned g = 0; g < GUESTS; ++g) {
        const Row *row = &memory()->guests[kind][g].row;
        const uint32_t wins = row_wins(row), character = 27u + (row->b[PLACE] - GUEST_PLACE);
        if (!guest_here(row->b[PLACE])) continue;
        *(uint16_t *)(void *)recomp_memory(select + 0x148u + 2u * character, 2u) = (uint16_t)(wins < 999u ? wins : 999u);
    }
}

/* The guests' first rows. Every table starts as 3 wins and 20'07"65, a minute more for each row down, and Spawn's is
   the 14th (0xC5A20, which goes by 0x3471E8). `loaded`: into tables read from a save, where they go by their result. */
static void first_rows(bool loaded)
{
    for (uint32_t kind = 0; kind < KINDS; ++kind) {
        for (unsigned g = 0; g < GUESTS; ++g) {
            GuestRow *guest = &memory()->guests[kind][g];
            memset(guest, 0, sizeof *guest);
            guest->row.b[PLACE] = (uint8_t)(GUEST_PLACE + g);
            guest->row.b[TIME] = 20u + 13u;
            guest->row.b[TIME + 1u] = 7u;
            guest->row.b[TIME + 2u] = 65u;
            if (by_wins(kind)) guest->row.b[WINS] = 3u;
            guest->above = 14u;
            if (!loaded || !sc2_rankings_kind(kind)) continue;
            const Row *rows = table(kind);
            unsigned above = 0;
            while (above < ROWS && !better(kind, &guest->row, &rows[above])) ++above;
            guest->above = above;
        }
    }
}

void sc2_rankings_setup(void)
{
    if (memory_at == 0u) memory_at = recomp_kernel_allocate_pool(sizeof(Memory));
    if (memory_at == 0u) return;
    static const char names[3][8] = {"20TH", "21ST", "22ND"};
    memset(memory(), 0, sizeof(Memory));
    memcpy(memory()->names, names, sizeof names);
    first_rows(false);
}

/* In the save (sc2_guest_items.c): SC2_RANKINGS_SAVE_BYTES bytes, a mark, then for each kind the two guests' rows, each
   after the byte of how many are above it. A save without them (made before this, or without the guests) gives the
   guests their first rows. */
enum { RANKINGS_MARK = 0x5Du };

void sc2_rankings_save(uint8_t *at)
{
    if (memory_at == 0u) return;
    *at++ = RANKINGS_MARK;
    for (uint32_t kind = 0; kind < KINDS; ++kind) {
        for (unsigned g = 0; g < GUESTS; ++g) {
            const GuestRow *guest = &memory()->guests[kind][g];
            *at++ = (uint8_t)guest->above;
            memcpy(at, &guest->row, sizeof guest->row);
            at += sizeof guest->row;
        }
    }
}

void sc2_rankings_load(const uint8_t *at)
{
    if (memory_at == 0u) return;
    first_rows(true);
    if (*at++ != RANKINGS_MARK) return;
    for (uint32_t kind = 0; kind < KINDS; ++kind, at += GUESTS * (1u + sizeof(Row))) {
        const uint8_t *second = at + 1u + sizeof(Row);
        const bool both = (at[1u + PLACE] == GUEST_PLACE && second[1u + PLACE] == GUEST_PLACE + 1u) ||
                          (at[1u + PLACE] == GUEST_PLACE + 1u && second[1u + PLACE] == GUEST_PLACE);
        if (!both || at[0] > second[0] || second[0] > ROWS) continue;
        for (unsigned g = 0; g < GUESTS; ++g) {
            const uint8_t *from = g ? second : at;
            GuestRow *guest = &memory()->guests[kind][g];
            guest->above = from[0];
            memcpy(&guest->row, from + 1u, sizeof guest->row);
            guest->row.b[NAME + NAME_LENGTH] = 0u;
        }
    }
}

RecompFunction sc2_rankings_lookup(uint32_t address)
{
    switch (address) {
    case 0x000c53a0u: return result_taken;
    case 0x000c5230u: return table_found;
    case 0x0006e170u: return select_set_up;
    default: return NULL;
    }
}
