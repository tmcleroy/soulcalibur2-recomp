/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The movies' decoder, its busy parts done natively. The game plays its movies (movie.afs, MPEG-1 640x368) with CRI's
   decoder on the game's own thread, and the converted code of a few small routines was nearly all of a movie's work:
   each x86 instruction in them goes through the guest's registers and memory, MMX and SSE ones too. A slow processor,
   which holds 60 in a fight, fell to under 30 in the opening, and the sound with it (issue #227). These do the same
   arithmetic on the same tables, to the bit: SC2_MOVIE_CHECK=1 runs the game's routine after each and compares what
   they wrote.

   0x134930  a block of an intra macroblock: the DC, then run/level codes to the end of the block
   0x13BE20  a block of a predicted macroblock: run/level codes
   0x134560  a macroblock's six inverse DCTs (0x134200), or the flat block when only the DC is there; 0x1346D0 goes on
             to it with the blocks that are coded
   0x16BEA0, 0x16BE00, 0x16BD50, 0x16BC30  a block's prediction from an earlier picture: copied, or half a pixel
             across, down, or both
   0x16A8C0, 0x16AB70, 0x16AE50  its pixels: the DCT's alone, added to one prediction, or to the mean of two
   0x1292C0  the finished picture from YCbCr 4:2:0 to 32-bit colour

   (0x138390, the intra block of a plain MPEG-1 stream, is not used by these movies and stays the game's.) */
#include "sc2_hooks.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#define MOVIE_SSE2 1
#elif defined(__aarch64__) || defined(_M_ARM64)
#include <arm_neon.h>
#define MOVIE_NEON 1
#endif

extern void sub_00134930(void);
extern void sub_0013BE20(void);
extern void sub_00134560(void);
extern void sub_001346D0(void);
extern void sub_0016A8C0(void);
extern void sub_0016AB70(void);
extern void sub_0016AE50(void);
extern void sub_0016BEA0(void);
extern void sub_0016BE00(void);
extern void sub_0016BD50(void);
extern void sub_0016BC30(void);
extern void sub_001292C0(void);

#define REGISTERS recomp_runtime.registers

static uint32_t argument(uint32_t n) { return *recomp_memory_u32(REGISTERS.esp + 4u * n); }
static uint32_t word_at(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4u); return v; }
static void word_set(uint8_t *p, uint32_t v) { memcpy(p, &v, 4u); }
static int16_t short_at(const uint8_t *p) { int16_t v; memcpy(&v, p, 2u); return v; }

/* --- the blocks' codes (0x134930, 0x13BE20) ---

   The reader's record: +0 the bits at hand, +4 the next word, +8 how many bits of the first are used, +0xc where the
   word after is; +0x10 to +0x28 the game's tables of the codes, +0x2c the scan, +0x34 the DCT's scale for each place.
   The block's: +0 to +0xc the last code looked up (run, level, sign, length), +0x10 and +0x14 the first place filled
   and the last, +0x1c the coefficients (floats), +0x20 the quantizer's matrix, +0x24 its scale, +0x28 the DC before,
   +0x2c the DC's codes. */
typedef struct Bits {
    uint32_t now, next, used, from;
} Bits;

static Bits bits_load(const uint8_t *reader)
{
    const Bits b = {word_at(reader), word_at(reader + 4), word_at(reader + 8), word_at(reader + 12)};
    return b;
}

static void bits_store(uint8_t *reader, const Bits *b)
{
    word_set(reader, b->now);
    word_set(reader + 4, b->next);
    word_set(reader + 8, b->used);
    word_set(reader + 12, b->from);
}

static inline uint32_t bits_peek(const Bits *b)
{
    return b->used ? b->now | (b->next >> (32u - b->used)) : b->now;
}

static inline void bits_skip(Bits *b, uint32_t count)
{
    b->used += count;
    if (b->used < 32u) {
        b->now <<= count;
        return;
    }
    b->used -= 32u;
    b->now = b->next << b->used;
    const uint32_t w = *recomp_memory_u32(b->from);   /* (the stream is big-endian) */
    b->next = (w << 24) | ((w & 0xff00u) << 8) | ((w >> 8) & 0xff00u) | (w >> 24);
    b->from += 4u;
}

/* MPEG-1's run/level codes of up to eight bits (ISO 11172-2 table B.5c), by the next nine bits: the sign is the bit
   after the code. Longer ones are looked up in the game's own tables. */
enum { CODE_LONG, CODE_LEVEL, CODE_END, CODE_ESCAPE };
typedef struct Code {
    uint8_t kind, length, run, level, negative;
} Code;
static Code codes[512];

static void codes_make(void)
{
    static const struct { uint8_t bits, length, run, level; } table[] = {
        {0x03, 2, 0, 1},  {0x03, 3, 1, 1},  {0x04, 4, 0, 2},  {0x05, 4, 2, 1},  {0x05, 5, 0, 3},  {0x07, 5, 3, 1},
        {0x06, 5, 4, 1},  {0x06, 6, 1, 2},  {0x07, 6, 5, 1},  {0x05, 6, 6, 1},  {0x04, 6, 7, 1},  {0x06, 7, 0, 4},
        {0x04, 7, 2, 2},  {0x07, 7, 8, 1},  {0x05, 7, 9, 1},  {0x26, 8, 0, 5},  {0x21, 8, 0, 6},  {0x25, 8, 1, 3},
        {0x24, 8, 3, 2},  {0x27, 8, 10, 1}, {0x23, 8, 11, 1}, {0x22, 8, 12, 1}, {0x20, 8, 13, 1},
    };
    for (unsigned i = 0; i < 512u; ++i) {
        if (i >> 7 == 2u) codes[i] = (Code){CODE_END, 2, 0, 0, 0};
        else if (i >> 3 == 1u) codes[i] = (Code){CODE_ESCAPE, 0, 0, 0, 0};
        for (unsigned k = 0; k < sizeof table / sizeof table[0]; ++k)
            if (i >> (9u - table[k].length) == table[k].bits)
                codes[i] = (Code){CODE_LEVEL, (uint8_t)(table[k].length + 1u), table[k].run, table[k].level,
                                  (uint8_t)((i >> (8u - table[k].length)) & 1u)};
    }
}

typedef struct Block {
    uint8_t *reader, *record, *coefficients, *scales;
    const uint8_t *matrix;
    uint32_t quantizer, scan, last;
    uint32_t odd;   /* 1 in a predicted block: its levels are rebuilt half a step further out */
} Block;

/* A level at its place in the block: rebuilt (always odd), signed, and scaled for the DCT. */
static inline void coefficient(Block *k, uint32_t run, uint32_t level, uint32_t negative)
{
    k->scan += run;
    const int32_t place = *recomp_memory_i8(k->scan++);
    k->last = (uint32_t)place;
    int32_t value = (int32_t)((2u * level + k->odd) * k->matrix[place] * k->quantizer) >> 4;
    value = (int32_t)((uint32_t)value - 1u) | 1;
    if (negative) value = (int32_t)(0u - (uint32_t)value);
    float scale;
    memcpy(&scale, k->scales + place * 4, 4u);
    scale *= (float)value;
    memcpy(k->coefficients + place * 4, &scale, 4u);
}

/* The code at the front of `w`, one the short table hasn't: an escape, or one of the game's tables. */
static void code_long(Block *k, Bits *b, uint32_t w, bool escape)
{
    uint32_t run, level, negative, length;
    if (escape) {
        const uint32_t v = (w >> 12) & 0x3fffu;   /* six bits of run, eight of level, or of more to come */
        int32_t signed_level = (int8_t)v;
        run = v >> 8;
        length = 20u;
        if ((v & 0x7fu) == 0u) {
            signed_level = signed_level * 2 | (int32_t)((w >> 4) & 0xffu);
            length = 28u;
        }
        negative = signed_level < 0;
        level = (uint32_t)(negative ? -signed_level : signed_level);
    } else {
        const uint32_t front = w >> 23;
        uint32_t table, v;
        if (front >= 4u) table = 0x14u, length = 11u, v = (w >> 21) & 0x3ffu;
        else if (front >= 2u) table = 0x18u, length = 13u, v = (w >> 19) & 0xfffu;
        else if (front == 1u) table = 0x1cu, length = 14u, v = (w >> 18) & 0x1fffu;
        else if ((w >> 22) & 1u) table = 0x20u, length = 15u, v = (w >> 17) & 0x1fu;
        else if ((w >> 21) & 1u) table = 0x24u, length = 16u, v = (w >> 16) & 0x1fu;
        else table = 0x28u, length = 17u, v = (w >> 15) & 0x1fu;
        const uint32_t entry = *recomp_memory_u16(word_at(k->reader + table) + (v >> 1) * 2u);
        run = entry & 0xffu;
        level = (uint32_t)(int32_t)(int8_t)(entry >> 8);
        negative = v & 1u;
    }
    word_set(k->record, run);
    word_set(k->record + 4, level);
    word_set(k->record + 8, negative);
    word_set(k->record + 12, length);
    bits_skip(b, length);
    coefficient(k, run, level, negative);
}

static bool block_open(Block *k, bool predicted)
{
    if (codes[511].kind != CODE_LEVEL) codes_make();
    k->reader = recomp_memory_ram(argument(1), 0x38u);
    k->record = recomp_memory_ram(argument(2), 0x30u);
    if (k->reader == NULL || k->record == NULL) return false;
    k->coefficients = recomp_memory_ram(word_at(k->record + 0x1c), 0x100u);
    k->matrix = recomp_memory_ram(word_at(k->record + 0x20), 0x40u);
    k->scales = recomp_memory_ram(word_at(k->reader + 0x34), 0x100u);
    k->quantizer = word_at(k->record + 0x24);
    k->scan = word_at(k->reader + 0x2c);
    k->odd = predicted;
    return k->coefficients != NULL && k->matrix != NULL && k->scales != NULL;
}

/* The codes to the end of the block; then +0x14 and eax say what there is: the last place, negated, or the first
   place itself when nothing came after it (a flat block, for 0x134560). */
static void block_rest(Block *k, Bits *b, uint32_t first)
{
    for (;;) {
        const uint32_t w = bits_peek(b);
        const Code c = codes[w >> 23];
        if (c.kind == CODE_LEVEL) {
            bits_skip(b, c.length);
            coefficient(k, c.run, c.level, c.negative);
        } else if (c.kind == CODE_END) {
            bits_skip(b, 2u);
            break;
        } else {
            code_long(k, b, w, c.kind == CODE_ESCAPE);
        }
    }
    bits_store(k->reader, b);
    const uint32_t last = k->last == first ? k->last : 0u - k->last;
    word_set(k->record + 0x10, first);
    word_set(k->record + 0x14, last);
    REGISTERS.eax = last;
    REGISTERS.esp += 4u;
}

static bool block_intra(void)
{
    Block k;
    if (!block_open(&k, false)) return false;
    const uint8_t *const sizes = recomp_memory_ram(word_at(k.record + 0x2c), 0x400u);
    uint8_t *const before = recomp_memory_ram(word_at(k.record + 0x28), 4u);
    if (sizes == NULL || before == NULL) return false;
    Bits b = bits_load(k.reader);
    const uint32_t w = bits_peek(&b);
    const uint32_t size = sizes[w >> 22] >> 4, length = sizes[w >> 22] & 15u;
    int32_t change = 0;
    if (size) {
        const uint32_t v = (w << length) >> (32u - size);
        change = (int32_t)v - (v >> (size - 1u) ? 0 : (int32_t)(1u << size) - 1);
    }
    bits_skip(&b, length + size);
    const uint32_t dc = word_at(before) + (uint32_t)change;
    word_set(before, dc);
    const float value = (float)(int32_t)dc * 0.125f;
    memcpy(k.coefficients, &value, 4u);
    k.last = 0u;
    ++k.scan;   /* (past the DC's place) */
    block_rest(&k, &b, 0u);
    return true;
}

static bool block_predicted(void)
{
    Block k;
    if (!block_open(&k, true)) return false;
    memset(k.coefficients, 0, 0x100u);
    Bits b = bits_load(k.reader);
    const uint32_t w = bits_peek(&b);
    /* (no block is empty, so the code for the end is the shortest level's here: 1, then the sign) */
    const Code c = w >> 31 ? (Code){CODE_LEVEL, 2, 0, 1, (uint8_t)((w >> 30) & 1u)} : codes[w >> 23];
    if (c.kind == CODE_LEVEL) {
        word_set(k.record, c.run);
        word_set(k.record + 4, c.level);
        word_set(k.record + 8, c.negative);
        word_set(k.record + 12, c.length);
        bits_skip(&b, c.length);
        coefficient(&k, c.run, c.level, c.negative);
    } else {
        code_long(&k, &b, w, c.kind == CODE_ESCAPE);
    }
    block_rest(&k, &b, k.last);
    return true;
}

/* --- the inverse DCT (0x134560) --- */
#if defined(MOVIE_SSE2)
typedef __m128 Four;
static inline Four four_load(const void *p) { return _mm_loadu_ps((const float *)p); }
static inline Four add(Four a, Four b) { return _mm_add_ps(a, b); }
static inline Four sub(Four a, Four b) { return _mm_sub_ps(a, b); }
static inline Four mul(Four a, Four b) { return _mm_mul_ps(a, b); }
static inline void four_transpose(Four *a, Four *b, Four *c, Four *d) { _MM_TRANSPOSE4_PS(*a, *b, *c, *d); }
static inline void four_shorts(uint8_t *out, Four a, Four b)
{
    _mm_storeu_si128((__m128i *)(void *)out, _mm_packs_epi32(_mm_cvtps_epi32(a), _mm_cvtps_epi32(b)));
}
#elif defined(MOVIE_NEON)
typedef float32x4_t Four;
static inline Four four_load(const void *p) { return vreinterpretq_f32_u8(vld1q_u8((const uint8_t *)p)); }
static inline Four add(Four a, Four b) { return vaddq_f32(a, b); }
static inline Four sub(Four a, Four b) { return vsubq_f32(a, b); }
static inline Four mul(Four a, Four b) { return vmulq_f32(a, b); }
static inline void four_transpose(Four *a, Four *b, Four *c, Four *d)
{
    const float32x4x2_t x = vtrnq_f32(*a, *b), y = vtrnq_f32(*c, *d);
    *a = vcombine_f32(vget_low_f32(x.val[0]), vget_low_f32(y.val[0]));
    *b = vcombine_f32(vget_low_f32(x.val[1]), vget_low_f32(y.val[1]));
    *c = vcombine_f32(vget_high_f32(x.val[0]), vget_high_f32(y.val[0]));
    *d = vcombine_f32(vget_high_f32(x.val[1]), vget_high_f32(y.val[1]));
}
static inline void four_shorts(uint8_t *out, Four a, Four b)
{
    const int16x8_t v = vcombine_s16(vqmovn_s32(vcvtnq_s32_f32(a)), vqmovn_s32(vcvtnq_s32_f32(b)));
    vst1q_u8(out, vreinterpretq_u8_s16(v));
}
#else
typedef struct Four { float v[4]; } Four;
static inline Four four_load(const void *p) { Four r; memcpy(&r, p, sizeof r); return r; }
static inline Four add(Four a, Four b) { for (int i = 0; i < 4; ++i) a.v[i] += b.v[i]; return a; }
static inline Four sub(Four a, Four b) { for (int i = 0; i < 4; ++i) a.v[i] -= b.v[i]; return a; }
static inline Four mul(Four a, Four b) { for (int i = 0; i < 4; ++i) a.v[i] *= b.v[i]; return a; }
static inline void four_transpose(Four *a, Four *b, Four *c, Four *d)
{
    const Four in[4] = {*a, *b, *c, *d};
    for (int i = 0; i < 4; ++i) a->v[i] = in[i].v[0], b->v[i] = in[i].v[1], c->v[i] = in[i].v[2], d->v[i] = in[i].v[3];
}
static inline void four_shorts(uint8_t *out, Four a, Four b)
{
    for (int i = 0; i < 8; ++i) {
        const long v = lrintf(i < 4 ? a.v[i] : b.v[i - 4]);
        const int16_t s = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        memcpy(out + i * 2, &s, 2u);
    }
}
#endif

/* Eight-point transforms, four at once, in the game's order of sums (they are floats: the order is the result). */
static inline void dct_eight(Four x[8], const Four turn[5])
{
    Four x0 = x[0], x1 = x[1], x2 = x[2], x3 = x[3], x4 = x[4], x5 = x[5], x6 = x[6], x7 = x[7], t;
    t = x2; x2 = sub(x2, x6); x6 = add(x6, t);
    x2 = mul(x2, turn[0]);
    t = x0; x0 = sub(x0, x4); x4 = add(x4, t);
    x2 = sub(x2, x6);
    t = x4; x4 = sub(x4, x6); x6 = add(x6, t);
    t = x0; x0 = sub(x0, x2); x2 = add(x2, t);

    t = x5; x5 = sub(x5, x3); x3 = add(x3, t);
    t = x1; x1 = sub(x1, x7); x7 = add(x7, t);
    t = x7; x7 = sub(x7, x3); x3 = add(x3, t);
    t = mul(sub(x5, x1), turn[4]);
    x7 = mul(x7, turn[0]);
    x1 = sub(sub(mul(x1, turn[3]), t), x3);
    x7 = sub(x7, x1);
    x5 = sub(sub(mul(x5, turn[1]), t), x7);

    x[0] = add(x3, x6); x[7] = sub(x6, x3);
    x[1] = add(x1, x2); x[6] = sub(x2, x1);
    x[2] = add(x7, x0); x[5] = sub(x0, x7);
    x[3] = add(x5, x4); x[4] = sub(x4, x5);
}

static void dct_block(const uint8_t *in, uint8_t *out, const Four turn[5])
{
    Four half[2][8], x[8];
    for (int i = 0; i < 2; ++i) {
        for (int k = 0; k < 8; ++k) half[i][k] = four_load(in + i * 0x80 + k * 0x10);
        dct_eight(half[i], turn);
        four_transpose(&half[i][0], &half[i][1], &half[i][2], &half[i][3]);
        four_transpose(&half[i][4], &half[i][5], &half[i][6], &half[i][7]);
    }
    Four side[2][8];
    for (int i = 0; i < 2; ++i) {
        for (int k = 0; k < 4; ++k) x[k] = half[0][i * 4 + k], x[k + 4] = half[1][i * 4 + k];
        dct_eight(x, turn);
        memcpy(side[i], x, sizeof x);
    }
    for (int k = 0; k < 8; ++k) four_shorts(out + k * 0x10, side[0][k], side[1][k]);
}

/* 0x134560(coded; eax the record): the macroblock's six blocks, those whose bit is set (from the top). */
static bool macroblock_dct(void)
{
    const uint8_t *const record = recomp_memory_ram(REGISTERS.eax, 0x4cu);
    if (record == NULL) return false;
    const uint8_t *const in = recomp_memory_ram(word_at(record + 0x2c), 0x600u);
    const uint8_t *const outs = recomp_memory_ram(word_at(record + 0x30), 0x18u);
    const uint8_t *const turns = recomp_memory_ram(*recomp_memory_u32(0x00622608u), 0x50u);
    if (in == NULL || outs == NULL || turns == NULL) return false;
    uint8_t *out[6];
    for (int i = 0; i < 6; ++i)
        if ((out[i] = recomp_memory_ram(word_at(outs + i * 4), 0x80u)) == NULL) return false;
    Four turn[5];
    for (int i = 0; i < 5; ++i) turn[i] = four_load(turns + i * 0x10);
    const uint32_t coded = argument(1);
    for (int i = 0; i < 6; ++i) {
        if (!((coded << i) & 0x80000000u)) continue;
        if (record[i] != 0u) {
            dct_block(in + i * 0x100, out[i], turn);
            continue;
        }
        float dc;
        memcpy(&dc, in + i * 0x100, 4u);
        const int16_t flat = (int16_t)(int32_t)((double)dc + (dc < 0.0f ? -0.5 : 0.5));
        int16_t block[64];
        for (int k = 0; k < 64; ++k) block[k] = flat;
        memcpy(out[i], block, sizeof block);
    }
    REGISTERS.esp += 4u;
    return true;
}

/* 0x1346D0(record): the same for the blocks set in the record's +0x28, by a jump into 0x134560 that its hook doesn't
   see. */
static bool macroblock_dct_coded(void)
{
    const RecompRegisters start = REGISTERS;
    uint32_t *const given = recomp_memory_u32(start.esp + 4u);
    const uint32_t record = *given;
    REGISTERS.eax = record;
    *given = *recomp_memory_u32(record + 0x28u);   /* (as the game does: the argument's place is the next one's) */
    if (macroblock_dct()) return true;
    *given = record;
    REGISTERS = start;
    return false;
}

/* --- a block's prediction (0x16BEA0, 0x16BE00, 0x16BD50, 0x16BC30) ---

   The record: +0x18 where it goes (eight bytes a line), +0x20 the picture's bytes a line, +0x24 the block there, and
   +0x28 the same a line down. */
enum { PREDICT_COPY, PREDICT_ACROSS, PREDICT_DOWN, PREDICT_BOTH };
static bool block_predict(int how)
{
    const uint8_t *const record = recomp_memory_ram(argument(1), 0x2cu);
    if (record == NULL) return false;
    const size_t line = word_at(record + 0x20);
    const bool below = how == PREDICT_DOWN || how == PREDICT_BOTH;
    uint8_t *out = recomp_memory_ram(word_at(record + 0x18), 64u);
    const uint8_t *a = recomp_memory_ram(word_at(record + 0x24), line * 7u + 9u);
    const uint8_t *b = below ? recomp_memory_ram(word_at(record + 0x28), line * 7u + 9u) : a;
    if (out == NULL || a == NULL || b == NULL) return false;
    for (int y = 0; y < 8; ++y, a += line, b += line, out += 8) {
        uint8_t row[8];
        switch (how) {
        case PREDICT_COPY: memcpy(row, a, 8u); break;
        case PREDICT_ACROSS: for (int x = 0; x < 8; ++x) row[x] = (uint8_t)((a[x] + a[x + 1] + 1) >> 1); break;
        case PREDICT_DOWN: for (int x = 0; x < 8; ++x) row[x] = (uint8_t)((a[x] + b[x] + 1) >> 1); break;
        default: for (int x = 0; x < 8; ++x) row[x] = (uint8_t)((a[x] + a[x + 1] + b[x] + b[x + 1] + 2) >> 2); break;
        }
        memcpy(out, row, 8u);
    }
    REGISTERS.esp += 4u;
    return true;
}
static bool predict_copy(void) { return block_predict(PREDICT_COPY); }
static bool predict_across(void) { return block_predict(PREDICT_ACROSS); }
static bool predict_down(void) { return block_predict(PREDICT_DOWN); }
static bool predict_both(void) { return block_predict(PREDICT_BOTH); }

/* --- a macroblock's pixels (0x16A8C0, 0x16AB70, 0x16AE50) --- */

/* `limit` is the game's table from a sum to 0..255. The places of the six blocks are at `places` + 4: each an address
   and the bytes to the next line. */
static bool macroblock_pixels(const uint8_t *limit, const uint8_t *in, const uint8_t *one, const uint8_t *two,
                              uint32_t places, uint32_t coded)
{
    const uint8_t *const place = recomp_memory_ram(places + 4u, 0x30u);
    if (place == NULL || limit == NULL || in == NULL) return false;
    uint8_t *out[6];
    for (int i = 0; i < 6; ++i)
        if ((out[i] = recomp_memory_ram(word_at(place + i * 8), word_at(place + i * 8 + 4) * 7u + 8u)) == NULL)
            return false;
    for (int i = 0; i < 6; ++i) {
        const size_t line = word_at(place + i * 8 + 4);
        const bool sum = (coded << i) >> 31;
        for (int y = 0; y < 8; ++y) {
            uint8_t from[8] = {0};
            if (two != NULL) {
                const uint8_t *const a = one + i * 64 + y * 8, *const b = two + i * 64 + y * 8;
                for (int x = 0; x < 8; ++x) from[x] = (uint8_t)((a[x] + b[x] + 1) >> 1);
            } else if (one != NULL) {
                memcpy(from, one + i * 64 + y * 8, 8u);
            }
            if (sum)
                for (int x = 0; x < 8; ++x) from[x] = limit[from[x] + short_at(in + i * 128 + y * 16 + x * 2)];
            memcpy(out[i] + (size_t)y * line, from, 8u);
        }
    }
    REGISTERS.esp += 4u;
    return true;
}

/* 0x16A8C0(esi the table, ecx the DCT's blocks, edx the places) */
static bool pixels_intra(void)
{
    return macroblock_pixels(recomp_memory_ram(REGISTERS.esi, 0x100u), recomp_memory_ram(REGISTERS.ecx, 0x300u), NULL,
                             NULL, REGISTERS.edx, 0xffffffffu);
}

/* 0x16AB70 and 0x16AE50(coded; eax the table, the DCT's blocks and the predictions, edx the places) */
static bool pixels_predicted(bool two)
{
    const uint8_t *const record = recomp_memory_ram(REGISTERS.eax, 0x10u);
    if (record == NULL) return false;
    const uint8_t *const a = recomp_memory_ram(word_at(record + 8), 0x180u);
    const uint8_t *const b = two ? recomp_memory_ram(word_at(record + 12), 0x180u) : NULL;
    if (a == NULL || (two && b == NULL)) return false;
    return macroblock_pixels(recomp_memory_ram(word_at(record), 0x100u),
                             recomp_memory_ram(word_at(record + 4), 0x300u), a, b, REGISTERS.edx, argument(1));
}
static bool pixels_one(void) { return pixels_predicted(false); }
static bool pixels_two(void) { return pixels_predicted(true); }

/* --- the colours (0x1292C0) --- */

/* Two pixels of one line that share a Cb and a Cr: the three table rows added, over 64, kept to 0..255. */
static inline void two_pixels(uint8_t *out, const uint8_t *table, const uint8_t *y, const uint8_t *chroma)
{
#if defined(MOVIE_SSE2)
    const __m128i luma = _mm_unpacklo_epi64(_mm_loadl_epi64((const __m128i *)(const void *)(table + y[0] * 8)),
                                            _mm_loadl_epi64((const __m128i *)(const void *)(table + y[1] * 8)));
    const __m128i c = _mm_loadl_epi64((const __m128i *)(const void *)chroma);
    const __m128i v = _mm_srai_epi16(_mm_add_epi16(luma, _mm_unpacklo_epi64(c, c)), 6);
    _mm_storel_epi64((__m128i *)(void *)out, _mm_packus_epi16(v, v));
#elif defined(MOVIE_NEON)
    const int16x8_t luma = vreinterpretq_s16_u8(vcombine_u8(vld1_u8(table + y[0] * 8), vld1_u8(table + y[1] * 8)));
    const int16x4_t c = vreinterpret_s16_u8(vld1_u8(chroma));
    vst1_u8(out, vqmovun_s16(vshrq_n_s16(vaddq_s16(luma, vcombine_s16(c, c)), 6)));
#else
    for (int i = 0; i < 8; ++i) {
        const int v = (int16_t)(uint16_t)(short_at(table + y[i >> 2] * 8 + (i & 3) * 2) +
                                          short_at(chroma + (i & 3) * 2)) >> 6;
        out[i] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
    }
#endif
}

typedef struct Colours {
    uint32_t out, span, columns, rows;
} Colours;

static Colours colours_size(const uint8_t *to)
{
    Colours s;
    const int32_t columns = (int32_t)word_at(to + 4) / 2, rows = (int32_t)word_at(to + 8) / 2;
    s.out = word_at(to);
    s.columns = columns <= 8 ? 8u : ((uint32_t)columns + 7u) & ~7u;   /* (eight at a time, and at least once) */
    s.rows = rows < 1 ? 1u : (uint32_t)rows;
    s.span = word_at(to + 0x14) * (s.rows - 1u) + word_at(to + 0x10) + s.columns * 8u;
    return s;
}

/* 0x1292C0(from, to, table): from = the planes Y, Cb and Cr, then their bytes a line; to = the address, the width and
   the height, +0x10 the bytes a line and +0x14 two lines'. The table has 256 rows of four shorts for each plane. */
static bool picture_colours(void)
{
    const uint8_t *const from = recomp_memory_ram(argument(1), 0x18u), *const to = recomp_memory_ram(argument(2), 0x18u);
    const uint8_t *const table = recomp_memory_ram(argument(3), 0x1800u);
    if (from == NULL || to == NULL || table == NULL) return false;
    const Colours s = colours_size(to);
    const size_t y_line = word_at(from + 12), b_line = word_at(from + 16), r_line = word_at(from + 20);
    const uint8_t *y = recomp_memory_ram(word_at(from), y_line * (s.rows * 2u - 1u) + s.columns * 2u);
    const uint8_t *cb = recomp_memory_ram(word_at(from + 4), b_line * (s.rows - 1u) + s.columns);
    const uint8_t *cr = recomp_memory_ram(word_at(from + 8), r_line * (s.rows - 1u) + s.columns);
    uint8_t *out = recomp_memory_ram(s.out, s.span);
    if (y == NULL || cb == NULL || cr == NULL || out == NULL) return false;
    const size_t line = word_at(to + 0x10), lines = word_at(to + 0x14);
    for (uint32_t row = 0; row < s.rows; ++row) {
        for (uint32_t x = 0; x < s.columns; ++x) {
            uint8_t chroma[8];
            for (int i = 0; i < 4; ++i) {
                const uint16_t v = (uint16_t)(short_at(table + 0x800 + cb[x] * 8 + i * 2) +
                                              short_at(table + 0x1000 + cr[x] * 8 + i * 2));
                memcpy(chroma + i * 2, &v, 2u);
            }
            two_pixels(out + x * 8u, table, y + x * 2u, chroma);
            two_pixels(out + line + x * 8u, table, y + y_line + x * 2u, chroma);
        }
        y += y_line * 2u;
        cb += b_line;
        cr += r_line;
        out += lines;
    }
    REGISTERS.esp += 4u;
    return true;
}

/* --- the routines, and the check --- */

typedef struct Range { uint32_t address, size; } Range;

static uint32_t guest_word(uint32_t address) { return *recomp_memory_u32(address); }

static int ranges_block(Range *r)
{
    const uint32_t record = argument(2);
    r[0] = (Range){argument(1), 0x10u};
    r[1] = (Range){record, 0x18u};
    r[2] = (Range){guest_word(record + 0x1cu), 0x100u};
    r[3] = (Range){guest_word(record + 0x28u), 4u};
    return 4;
}
static int ranges_predicted(Range *r) { ranges_block(r); return 3; }   /* (its +0x28 is an intra block's) */

static int ranges_dct(Range *r)
{
    for (uint32_t i = 0; i < 6u; ++i) r[i] = (Range){guest_word(guest_word(REGISTERS.eax + 0x30u) + i * 4u), 0x80u};
    return 6;
}

static int ranges_dct_coded(Range *r)
{
    const uint32_t outs = guest_word(argument(1) + 0x30u);
    for (uint32_t i = 0; i < 6u; ++i) r[i] = (Range){guest_word(outs + i * 4u), 0x80u};
    return 6;
}

static int ranges_predict(Range *r)
{
    r[0] = (Range){guest_word(argument(1) + 0x18u), 64u};
    return 1;
}

static int ranges_pixels(Range *r)
{
    for (uint32_t i = 0; i < 6u; ++i) {
        const uint32_t place = REGISTERS.edx + 4u + i * 8u;
        r[i] = (Range){guest_word(place), guest_word(place + 4u) * 7u + 8u};
    }
    return 6;
}

static int ranges_colours(Range *r)
{
    const uint8_t *const to = recomp_memory_ram(argument(2), 0x18u);
    if (to == NULL) return 0;
    const Colours s = colours_size(to);
    r[0] = (Range){s.out, s.span};
    return 1;
}

typedef struct Routine {
    const char *name;
    bool (*native)(void);
    void (*game)(void);
    int (*ranges)(Range *);
    bool returns;   /* (eax) */
    unsigned long same, different, left;
} Routine;

static Routine intra = {"0x134930", block_intra, sub_00134930, ranges_block, true, 0, 0, 0};
static Routine predicted = {"0x13BE20", block_predicted, sub_0013BE20, ranges_predicted, true, 0, 0, 0};
static Routine dct = {"0x134560", macroblock_dct, sub_00134560, ranges_dct, false, 0, 0, 0};
static Routine dct_coded = {"0x1346D0", macroblock_dct_coded, sub_001346D0, ranges_dct_coded, false, 0, 0, 0};
static Routine copy = {"0x16BEA0", predict_copy, sub_0016BEA0, ranges_predict, false, 0, 0, 0};
static Routine across = {"0x16BE00", predict_across, sub_0016BE00, ranges_predict, false, 0, 0, 0};
static Routine down = {"0x16BD50", predict_down, sub_0016BD50, ranges_predict, false, 0, 0, 0};
static Routine both = {"0x16BC30", predict_both, sub_0016BC30, ranges_predict, false, 0, 0, 0};
static Routine pixels0 = {"0x16A8C0", pixels_intra, sub_0016A8C0, ranges_pixels, false, 0, 0, 0};
static Routine pixels1 = {"0x16AB70", pixels_one, sub_0016AB70, ranges_pixels, false, 0, 0, 0};
static Routine pixels2 = {"0x16AE50", pixels_two, sub_0016AE50, ranges_pixels, false, 0, 0, 0};
static Routine colours = {"0x1292C0", picture_colours, sub_001292C0, ranges_colours, false, 0, 0, 0};

static void copy_ranges(uint8_t *host, const Range *r, int count, bool back)
{
    for (int i = 0; i < count; ++i) {
        uint8_t *const guest = recomp_memory(r[i].address, r[i].size);
        if (back) memcpy(guest, host, r[i].size);
        else memcpy(host, guest, r[i].size);
        host += r[i].size;
    }
}

/* SC2_MOVIE_CHECK=1: the native routine, then the game's from the same start, whose results stay. Says the first
   differences, and the counts each time the picture is done another 300 times. */
static void checked(Routine *r)
{
    Range range[6];
    const int count = r->ranges(range);
    size_t size = 0;
    for (int i = 0; i < count; ++i) size += range[i].size;
    uint8_t *const before = malloc(size * 2u + 1u), *const after = before + size;
    if (before == NULL) { r->game(); return; }
    const RecompRegisters start = REGISTERS;
    const uint32_t given = argument(1);   /* (0x1346D0 writes over its own) */
    copy_ranges(before, range, count, false);
    const bool done = r->native();
    const RecompRegisters end = REGISTERS;
    copy_ranges(after, range, count, false);
    copy_ranges(before, range, count, true);
    REGISTERS = start;
    *recomp_memory_u32(start.esp + 4u) = given;
    r->game();
    copy_ranges(before, range, count, false);
    if (!done) ++r->left;
    else if (memcmp(before, after, size) == 0 && end.esp == REGISTERS.esp && end.ebx == REGISTERS.ebx &&
             end.esi == REGISTERS.esi && end.edi == REGISTERS.edi && (!r->returns || end.eax == REGISTERS.eax)) ++r->same;
    else if (++r->different <= 5u) {
        size_t at = 0;
        while (at < size && before[at] == after[at]) ++at;
        fprintf(stderr, "recomp sc2: movie: %s differs at byte %zu of %zu (eax %08x, the game's %08x)\n", r->name, at,
                size, (unsigned)end.eax, (unsigned)REGISTERS.eax);
    }
    free(before);
    if (r == &colours && (r->same + r->different + r->left) % 300u == 0u) {
        const Routine *const all[] = {&intra, &predicted, &dct, &dct_coded, &copy, &across, &down, &both,
                                      &pixels0, &pixels1, &pixels2, &colours};
        for (size_t i = 0; i < sizeof all / sizeof all[0]; ++i)
            fprintf(stderr, "recomp sc2: movie: %s %lu the same, %lu different, %lu left to the game\n", all[i]->name,
                    all[i]->same, all[i]->different, all[i]->left);
    }
}

static void run(Routine *r)
{
    static int check = -1;
    if (check < 0) {
        const char *const v = getenv("SC2_MOVIE_CHECK");
        check = v != NULL && v[0] == '1';
    }
    if (check) checked(r);
    else if (!r->native()) r->game();   /* (memory the runtime watches: the game's own) */
}

static void run_intra(void) { run(&intra); }
static void run_predicted(void) { run(&predicted); }
static void run_dct(void) { run(&dct); }
static void run_dct_coded(void) { run(&dct_coded); }
static void run_copy(void) { run(&copy); }
static void run_across(void) { run(&across); }
static void run_down(void) { run(&down); }
static void run_both(void) { run(&both); }
static void run_pixels0(void) { run(&pixels0); }
static void run_pixels1(void) { run(&pixels1); }
static void run_pixels2(void) { run(&pixels2); }
static void run_colours(void) { run(&colours); }

RecompFunction sc2_movie_lookup(uint32_t address)
{
    switch (address) {
    case 0x00134930u: return run_intra;
    case 0x0013be20u: return run_predicted;
    case 0x00134560u: return run_dct;
    case 0x001346d0u: return run_dct_coded;
    case 0x0016bea0u: return run_copy;
    case 0x0016be00u: return run_across;
    case 0x0016bd50u: return run_down;
    case 0x0016bc30u: return run_both;
    case 0x0016a8c0u: return run_pixels0;
    case 0x0016ab70u: return run_pixels1;
    case 0x0016ae50u: return run_pixels2;
    case 0x001292c0u: return run_colours;
    default: return NULL;
    }
}
