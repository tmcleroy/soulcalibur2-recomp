/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The port of tools/guests/sound.py: see that file for the formats. */
#include "sound.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

namespace guest {

namespace {

constexpr uint32_t XBOX_ADPCM = 0x69, BLOCK = 36, BLOCK_SAMPLES = 64;

const int STEPS[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
    73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598,
    658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,
    4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500,
    20350, 22385, 24623, 27086, 29794, 32767};
const int INDEX[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

long floor_div(long a, long b)
{
    long q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return q;
}

std::vector<int> dsp_decode(const Bytes &data, size_t at, const int16_t coefs[16], uint32_t samples)
{
    std::vector<int> out;
    long h1 = 0, h2 = 0;
    size_t frame = at;
    while (out.size() < samples) {
        const uint8_t header = data.at(frame);
        const long scale = 1L << (header & 15);
        const int index = header >> 4;
        const long c1 = coefs[2 * index], c2 = coefs[2 * index + 1];
        for (int i = 0; i < 14 && out.size() < samples; ++i) {
            const uint8_t byte = data.at(frame + 1 + i / 2);
            long nibble = i % 2 == 0 ? byte >> 4 : byte & 15;
            if (nibble >= 8) nibble -= 16;
            long value = nibble * scale * 2048 + 1024 + c1 * h1 + c2 * h2;
            value = floor_div(value, 2048);
            value = std::max(-32768L, std::min(32767L, value));
            out.push_back(int(value));
            h2 = h1;
            h1 = value;
        }
        frame += 8;
    }
    return out;
}

void ima_step(int nibble, int &predictor, int &index)
{
    const int step = STEPS[index];
    int diff = step >> 3;
    if (nibble & 4) diff += step;
    if (nibble & 2) diff += step >> 1;
    if (nibble & 1) diff += step >> 2;
    predictor = nibble & 8 ? predictor - diff : predictor + diff;
    predictor = std::max(-32768, std::min(32767, predictor));
    index = std::max(0, std::min(88, index + INDEX[nibble & 7]));
}

Bytes xbox_encode(const std::vector<int> &samples)
{
    Bytes out;
    int index = 0;
    for (size_t pos = 0; pos < samples.size(); pos += BLOCK_SAMPLES) {
        std::vector<int> block(samples.begin() + long(pos),
                               samples.begin() + long(std::min(samples.size(), pos + BLOCK_SAMPLES + 1)));
        const int fill = block.empty() ? 0 : block.back();
        block.resize(BLOCK_SAMPLES + 1, fill);
        int predictor = block[0];
        add16(out, uint16_t(int16_t(predictor)));
        out.push_back(uint8_t(index));
        out.push_back(0);
        std::vector<int> codes;
        for (size_t i = 1; i < block.size(); ++i) {
            const int step = STEPS[index];
            int diff = block[i] - predictor, nibble = 0;
            if (diff < 0) {
                nibble = 8;
                diff = -diff;
            }
            if (diff >= step) {
                nibble |= 4;
                diff -= step;
            }
            if (diff >= step >> 1) {
                nibble |= 2;
                diff -= step >> 1;
            }
            if (diff >= step >> 2) nibble |= 1;
            ima_step(nibble, predictor, index);
            codes.push_back(nibble);
        }
        for (uint32_t i = 0; i < BLOCK_SAMPLES; i += 2) out.push_back(uint8_t(codes[i] | codes[i + 1] << 4));
    }
    return out;
}

void convert_record(const Bytes &g, uint32_t data_offset, uint32_t data_size, uint32_t bank_id, Bytes &a, Bytes &b)
{
    const bool marked = bank_id >= 0x24 || (bank_id == 0 && g.at(0x3c));
    const uint32_t rate = be32(g, 0x58);
    const int16_t pitch = int16_t(be16(g, 4));
    a.assign(0x58, 0);
    a[0] = 0xff;
    std::copy(g.begin() + 6, g.begin() + 10, a.begin() + 2);
    a[6] = 0x7f;
    a[9] = 0x7f;
    a[0x0a] = marked ? 10 : 0;
    std::copy(g.begin() + 0x2a, g.begin() + 0x30, a.begin() + 0x0b);
    a[0x12] = 0x7f;
    put32(a, 0x1c, uint32_t(int32_t(pitch)));
    putf(a, 0x24, 1.0f);
    putf(a, 0x28, 0.0f);
    putf(a, 0x2c, 1.0f);
    putf(a, 0x30, 1.0f);
    putf(a, 0x34, 0.0f);
    a[0x34] = g.at(0x3f);
    putf(a, 0x38, 1.0f);
    putf(a, 0x3c, 500.0f);
    putf(a, 0x40, 5.0f);
    b.assign(0x114, 0);
    put16(b, 0, XBOX_ADPCM);
    put16(b, 2, 1);
    put32(b, 4, rate);
    put32(b, 8, rate * BLOCK / BLOCK_SAMPLES);
    put16(b, 0xc, BLOCK);
    put16(b, 0xe, 4);
    put16(b, 0x10, 2);
    put16(b, 0x12, BLOCK_SAMPLES);
    put32(b, 0x14, data_offset);
    put32(b, 0x18, data_size);
    put32(b, 0x28, rate);
    put32(b, 0x34, 4);
    put32(b, 0x38, 1);
    put32(b, 0x3c, 1);
    b[0x44] = g.at(0x0f);
    put32(b, 0x50, marked ? 60 : 0);
    put32(b, 0x54, 0xff);
    put32(b, 0x88, 1);
    put32(b, 0xd0, 2);
    put32(b, 0xdc, 1);
}

void convert_bank(const Bytes &gh, const Bytes &gdata, Bytes &header, Bytes &data)
{
    if (!starts(gh, "CHDp", 4)) throw Error("not a CHDp bank");
    const uint16_t flags = be16(gh, 6), count = be16(gh, 8);
    std::vector<Bytes> recs_a, recs_b;
    data.clear();
    std::map<std::pair<uint32_t, uint32_t>, std::pair<uint32_t, uint32_t>> placed;
    for (uint32_t i = 0; i < count; ++i) {
        const Bytes g = slice(gh, 0x10 + i * 0xb0, 0xb0);
        const uint32_t offset = be32(g, 0), samples = be32(g, 0x50);
        const auto key = std::make_pair(offset, samples);
        if (!placed.count(key)) {
            int16_t coefs[16];
            for (int k = 0; k < 16; ++k) coefs[k] = int16_t(be16(g, 0x6c + 2 * k));
            const Bytes encoded = xbox_encode(dsp_decode(gdata, offset, coefs, samples));
            placed[key] = {uint32_t(data.size()), uint32_t(encoded.size())};
            data.insert(data.end(), encoded.begin(), encoded.end());
        }
        Bytes a, b;
        convert_record(g, placed[key].first, placed[key].second, flags, a, b);
        recs_a.push_back(a);
        recs_b.push_back(b);
    }
    const uint32_t size_a = 0x58 * count, size_b = 0x114 * count;
    header = {'X', 'H', 'D', 'p', 1, 1};
    add16(header, flags);
    add16(header, count);
    add16(header, uint16_t(0x20 + size_a + size_b));
    add32(header, uint32_t(data.size()));
    add32(header, 0x20);
    add32(header, size_a);
    add32(header, 0x20 + size_a);
    add32(header, size_b);
    for (const Bytes &a : recs_a) header.insert(header.end(), a.begin(), a.end());
    for (const Bytes &b : recs_b) header.insert(header.end(), b.begin(), b.end());
}

/* ---- the PlayStation 2's banks (PHDp, PS-ADPCM) ---- */

std::vector<int> ps_adpcm_decode(const Bytes &data, size_t at, size_t size)
{
    static const int filters[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};
    std::vector<int> out;
    int s1 = 0, s2 = 0;
    for (size_t frame = 0; frame + 15 < size; frame += 16) {
        const uint8_t header = data.at(at + frame), flags = data.at(at + frame + 1);
        const int shift = header & 15, predictor = std::min(4, header >> 4);
        const int f0 = filters[predictor][0], f1 = filters[predictor][1];
        for (size_t i = 2; i < 16; ++i) {
            const uint8_t byte = data.at(at + frame + i);
            for (int nibble : {byte & 15, byte >> 4}) {
                int t = (nibble >= 8 ? nibble - 16 : nibble) * 4096;
                t >>= shift;
                int value = t + ((s1 * f0 + s2 * f1) >> 6);
                value = std::max(-32768, std::min(32767, value));
                out.push_back(value);
                s2 = s1;
                s1 = value;
            }
        }
        if (flags & 1) break;
    }
    return out;
}

uint32_t ps2_rate(uint32_t pitch)
{
    const double exact = pitch * 48000.0 / 4096.0;
    const long nominal = long(std::nearbyint(exact / 50.0)) * 50;
    if (long(double(nominal) * 4096.0 / 48000.0) == long(pitch)) return uint32_t(nominal);
    return uint32_t(std::nearbyint(exact));
}

constexpr uint32_t PLACEHOLDER = 18432;   /* the Xbox's silent stand-in for the PS2's 32-byte sounds */

void convert_ps2_record(const Bytes &r, uint32_t data_offset, uint32_t data_size, uint32_t rate, uint32_t bank_id,
                        Bytes &a, Bytes &b)
{
    const bool marked = bank_id >= 0x24 || (bank_id == 0 && r.at(3) != 5);
    a.assign(0x58, 0);
    a[0] = 0xff;
    a[2] = r.at(0x1e);
    a[3] = a[4] = 0x40;
    a[5] = r.at(0x11);
    a[6] = 0x7f;
    a[9] = 0x7f;
    a[0x0a] = marked ? 10 : 0;
    a[0x0b] = r.at(0x10);
    a[0x0c] = r.at(3);
    a[0x0d] = 1;
    a[0x0e] = r.at(0x12);
    a[0x0f] = a[0x10] = 100;
    a[0x12] = 0x7f;
    put32(a, 0x1c, uint32_t(int32_t(int16_t(le16(r, 0x1a)))));
    putf(a, 0x24, 1.0f);
    putf(a, 0x28, 0.0f);
    putf(a, 0x2c, 1.0f);
    putf(a, 0x30, 1.0f);
    putf(a, 0x34, 0.0f);
    a[0x34] = r.at(0x1c);
    putf(a, 0x38, 1.0f);
    putf(a, 0x3c, 500.0f);
    putf(a, 0x40, 5.0f);
    b.assign(0x114, 0);
    put16(b, 0, XBOX_ADPCM);
    put16(b, 2, 1);
    put32(b, 4, rate);
    put32(b, 8, rate * BLOCK / BLOCK_SAMPLES);
    put16(b, 0xc, BLOCK);
    put16(b, 0xe, 4);
    put16(b, 0x10, 2);
    put16(b, 0x12, BLOCK_SAMPLES);
    put32(b, 0x14, data_offset);
    put32(b, 0x18, data_size);
    put32(b, 0x28, rate);
    put32(b, 0x34, 4);
    put32(b, 0x38, 1);
    put32(b, 0x3c, 1);
    put32(b, 0x50, marked ? 60 : 0);
    put32(b, 0x54, 0xff);
    put32(b, 0x88, 1);
    put32(b, 0xd0, 2);
    put32(b, 0xdc, 1);
}

/* A looping sound's loop, in samples: from the frame flagged as its loop start (PS-ADPCM flags bit 2; SC2's) or its
   first, to the frame flagged as its end (SC3's loops are whole sounds, flagged in their record only). */
std::pair<uint32_t, uint32_t> ps2_loop(const Bytes &pdata, size_t at, size_t size)
{
    uint32_t start = 0, frames = 0;
    bool started = false;
    for (size_t frame = 0; frame + 15 < size; frame += 16) {
        const uint8_t flags = pdata.at(at + frame + 1);
        if ((flags & 4) && !started) {
            started = true;
            start = uint32_t(frame / 16) * 28;
        }
        ++frames;
        if (flags & 1) break;
    }
    const uint32_t end = frames * 28;
    return {start, end > start ? end - start : 0};
}

/* stage: the bank of a stage's own sounds (an SC2 stage's bank 0), whose records keep the PS2's link to a second
   record played with them (+8, the stereo pair's other half: the Xbox's +0), their pan (+0x20, +0x21: the Xbox's +3,
   +4) and their loop (+2 bit 0: the Xbox's +0x1c 1, then the loop's start and length in samples), as every SC2 stage
   bank has them on both discs. */
void convert_ps2_bank(const Bytes &ph, const Bytes &pdata, Bytes &header, Bytes &data, bool stage = false)
{
    if (!starts(ph, "PHDp", 4)) throw Error("not a PHDp bank");
    const uint16_t flags = le16(ph, 6), count = le16(ph, 8);
    std::vector<Bytes> recs_a, recs_b;
    data.clear();
    std::map<std::pair<uint32_t, uint32_t>, std::pair<uint32_t, uint32_t>> placed;
    bool placeholder = false;
    std::pair<uint32_t, uint32_t> placeholder_at;
    for (uint32_t i = 0; i < count; ++i) {
        const Bytes r = slice(ph, 0x10 + i * 0x50, 0x50);
        const uint32_t size = le32(r, 0x38), offset = le32(r, 0x3c);
        std::pair<uint32_t, uint32_t> where;
        uint32_t rate;
        if (size <= 32) {
            rate = 1000;
            if (!placeholder) {
                placeholder = true;
                placeholder_at = {uint32_t(data.size()), PLACEHOLDER};
                data.resize(data.size() + PLACEHOLDER, 0);
            }
            where = placeholder_at;
        } else {
            rate = ps2_rate(le16(r, 0x18));
            const auto key = std::make_pair(offset, size);
            if (!placed.count(key)) {
                need(pdata, offset, size);
                const Bytes encoded = xbox_encode(ps_adpcm_decode(pdata, offset, size));
                placed[key] = {uint32_t(data.size()), uint32_t(encoded.size())};
                data.insert(data.end(), encoded.begin(), encoded.end());
            }
            where = placed[key];
        }
        Bytes a, b;
        convert_ps2_record(r, where.first, where.second, rate, flags, a, b);
        if (stage) {
            const uint16_t link = le16(r, 8);
            a[0] = link < count ? uint8_t(link) : 0xff;
            a[3] = r.at(0x20);
            a[4] = r.at(0x21);
            if (size > 32 && (r.at(2) & 1)) {
                const auto [start, length] = ps2_loop(pdata, offset, size);
                put32(b, 0x1c, 1);
                put32(b, 0x20, start);
                put32(b, 0x24, length);
            }
        }
        recs_a.push_back(a);
        recs_b.push_back(b);
    }
    const uint32_t size_a = 0x58 * count, size_b = 0x114 * count;
    header = {'X', 'H', 'D', 'p', 1, 1};
    add16(header, flags);
    add16(header, count);
    add16(header, uint16_t(0x20 + size_a + size_b));
    add32(header, uint32_t(data.size()));
    add32(header, 0x20);
    add32(header, size_a);
    add32(header, 0x20 + size_a);
    add32(header, size_b);
    for (const Bytes &a : recs_a) header.insert(header.end(), a.begin(), a.end());
    for (const Bytes &b : recs_b) header.insert(header.end(), b.begin(), b.end());
}

Bytes convert_ps2_container(const Bytes &ps2)
{
    const uint32_t banks = le32(ps2, 0x14);
    size_t at = align(0x18 + 16 * size_t(banks), 0x20);
    struct Part {
        size_t h_at, d_at;
        Bytes header, data;
    };
    std::vector<Part> parts;
    for (uint32_t k = 0; k < banks; ++k) {
        const uint32_t ho = le32(ps2, 0x18 + 16 * k), hs = le32(ps2, 0x1c + 16 * k);
        const uint32_t d_off = le32(ps2, 0x20 + 16 * k), ds = le32(ps2, 0x24 + 16 * k);
        Part p;
        if (hs == 0) p.data = slice(ps2, d_off, ds);
        else convert_ps2_bank(slice(ps2, ho, hs), slice(ps2, d_off, ds), p.header, p.data);
        p.h_at = at;
        at = align(at + p.header.size(), 0x20);
        p.d_at = at;
        at = align(at + p.data.size(), 0x20);
        parts.push_back(std::move(p));
    }
    Bytes out(at);
    std::memcpy(out.data(), "mmx\0", 4);
    put32(out, 4, uint32_t(at));
    std::copy(ps2.begin() + 8, ps2.begin() + 16, out.begin() + 8);
    put32(out, 0x10, 0x100);
    put32(out, 0x14, banks);
    for (uint32_t k = 0; k < banks; ++k) {
        const Part &p = parts[k];
        put32(out, 0x18 + 16 * k, uint32_t(p.h_at));
        put32(out, 0x1c + 16 * k, uint32_t(p.header.size()));
        put32(out, 0x20 + 16 * k, uint32_t(p.d_at));
        put32(out, 0x24 + 16 * k, uint32_t(p.data.size()));
        std::copy(p.header.begin(), p.header.end(), out.begin() + long(p.h_at));
        std::copy(p.data.begin(), p.data.end(), out.begin() + long(p.d_at));
    }
    return out;
}

} // namespace

Bytes convert_sound_container(const Bytes &gc)
{
    if (starts(gc, "mmp\0", 4)) return convert_ps2_container(gc);
    if (!starts(gc, "mmg\0", 4)) throw Error("not an mmg container");
    const uint32_t banks = be32(gc, 0x14);
    size_t at = align(0x18 + 16 * size_t(banks), 0x20);
    struct Part {
        size_t h_at, d_at;
        Bytes header, data;
    };
    std::vector<Part> parts;
    for (uint32_t k = 0; k < banks; ++k) {
        const uint32_t ho = be32(gc, 0x18 + 16 * k), hs = be32(gc, 0x1c + 16 * k);
        const uint32_t d_off = be32(gc, 0x20 + 16 * k), ds = be32(gc, 0x24 + 16 * k);
        Part p;
        if (hs == 0) {
            p.data = slice(gc, d_off, ds);
        } else {
            convert_bank(slice(gc, ho, hs), slice(gc, d_off, ds), p.header, p.data);
        }
        p.h_at = at;
        at = align(at + p.header.size(), 0x20);
        p.d_at = at;
        at = align(at + p.data.size(), 0x20);
        parts.push_back(std::move(p));
    }
    Bytes out(at);
    std::memcpy(out.data(), "mmx\0", 4);
    put32(out, 4, uint32_t(at));
    out[8] = gc.at(8);
    out[9] = gc.at(9);
    out[10] = gc.at(11);
    out[11] = gc.at(10);
    std::copy(gc.begin() + 12, gc.begin() + 16, out.begin() + 12);
    put32(out, 0x10, 0x100);
    put32(out, 0x14, banks);
    for (uint32_t k = 0; k < banks; ++k) {
        const Part &p = parts[k];
        put32(out, 0x18 + 16 * k, uint32_t(p.h_at));
        put32(out, 0x1c + 16 * k, uint32_t(p.header.size()));
        put32(out, 0x20 + 16 * k, uint32_t(p.d_at));
        put32(out, 0x24 + 16 * k, uint32_t(p.data.size()));
        std::copy(p.header.begin(), p.header.end(), out.begin() + long(p.h_at));
        std::copy(p.data.begin(), p.data.end(), out.begin() + long(p.d_at));
    }
    return out;
}


/* SC2's stage bank: bank 0 (id 0) the stage's own sounds, banks 1 and 2 (id 1) the same 13 step and landing sounds.
   SC3's: one bank, 19 sounds a floor material from 0 (ten materials), then the stage's own (+3 = 31) from 190. Banks
   1 and 2 take SC3's first 13 of the material group with the most real sounds (its sounds 0-10 match SC2's bank-1
   sounds 0-10 in length and pitch). Bank 0 is laid out as every SC2 stage's: sound 0 the stage's ambience (a loop:
   wind, water), linked to sound 1 (its stereo pair's other half, or a silent stand-in); then the other loops, each
   before its pair's other half; then the rest of the stage's real sounds; at least 6, silent stand-ins after (SC2's
   stages have up to 6). The program starts sound 0 when the fight starts. */
Bytes convert_sc3_stage_sounds(const Bytes &mmp)
{
    const uint32_t ho = le32(mmp, 0x18), hs = le32(mmp, 0x1c), d_at = le32(mmp, 0x20), ds = le32(mmp, 0x24);
    const Bytes h = slice(mmp, ho, hs), data = slice(mmp, d_at, ds);
    const uint32_t n = le16(h, 8);
    std::vector<Bytes> recs;
    for (uint32_t i = 0; i < n; ++i) recs.push_back(slice(h, 0x10 + 0x50 * size_t(i), 0x50));
    auto real = [](const Bytes &r) { return le32(r, 0x38) > 32; };
    auto phdp = [](const std::vector<Bytes> &records, uint16_t bank_id) {
        Bytes body;
        for (const Bytes &r : records) body.insert(body.end(), r.begin(), r.end());
        Bytes out = {'P', 'H', 'D', 'p', 1, 0x0a};
        add16(out, bank_id);
        add16(out, uint16_t(records.size()));
        add16(out, uint16_t(0x10 + body.size()));
        add32(out, 0);
        out.insert(out.end(), body.begin(), body.end());
        return out;
    };
    auto group = [&](uint32_t g) {
        std::vector<Bytes> out;
        for (uint32_t i = 19 * g; i < std::min<uint32_t>(n, 19 * g + 19); ++i) out.push_back(recs[i]);
        return out;
    };
    uint32_t best = 0, best_count = 0;
    for (uint32_t g = 0; g < 10; ++g) {
        const auto records = group(g);
        uint32_t count = 0;
        for (size_t i = 0; i < std::min<size_t>(13, records.size()); ++i) count += real(records[i]) ? 1 : 0;
        if (g == 0 || count > best_count) {
            best = g;
            best_count = count;
        }
    }
    std::vector<Bytes> steps = group(best);
    if (steps.size() > 13) steps.resize(13);
    if (n < 12) throw Error("a Soulcalibur III stage sound bank with too few sounds");
    auto own = [&](uint32_t i) { return i >= 190 && i < n && real(recs[i]) && recs[i][3] == 31; };
    auto loops = [&](uint32_t i) { return (recs[i][2] & 1) != 0; };
    std::vector<int64_t> order;   /* SC3's sound, or -1 a silent stand-in; and each one's pair in the new order */
    std::vector<int64_t> pair_of;
    std::vector<bool> used(n, false);
    auto add = [&](uint32_t i, bool stand_in_pair) {
        used[i] = true;
        const uint32_t link = le16(recs[i], 8);
        const size_t at = order.size();
        order.push_back(i);
        pair_of.push_back(-1);
        if (link < n && !used[link] && own(link)) {
            used[link] = true;
            pair_of[at] = int64_t(order.size());
            order.push_back(link);
            pair_of.push_back(-1);
        } else if (stand_in_pair) {
            pair_of[at] = int64_t(order.size());
            order.push_back(-1);
            pair_of.push_back(-1);
        }
    };
    for (int pass = 0; pass < 2; ++pass)
        for (uint32_t i = 190; i < n; ++i)
            if (own(i) && !used[i] && loops(i) == (pass == 0)) add(i, order.empty());
    if (order.empty()) add(11, true);   /* (no sounds of its own: silence) */
    while (order.size() < 6) {
        order.push_back(-1);
        pair_of.push_back(-1);
    }
    std::vector<Bytes> stage;
    for (size_t k = 0; k < order.size(); ++k) {
        Bytes r = order[k] < 0 ? recs[11] : recs[size_t(order[k])];   /* (recs[11]: a 32-byte stand-in) */
        put16(r, 8, pair_of[k] < 0 ? 0xffff : uint16_t(pair_of[k]));
        if (order[k] < 0) r[2] &= uint8_t(~1u);
        stage.push_back(std::move(r));
    }
    struct Bank {
        Bytes header, body;
    };
    Bank banks[3];
    convert_ps2_bank(phdp(stage, 0), data, banks[0].header, banks[0].body, true);
    convert_ps2_bank(phdp(steps, 1), data, banks[1].header, banks[1].body);
    banks[2] = banks[1];
    size_t at = align(0x18 + 16 * 3, 0x20);
    size_t places[3][2];
    for (int k = 0; k < 3; ++k) {
        places[k][0] = at;
        at = align(at + banks[k].header.size(), 0x20);
        places[k][1] = at;
        at = align(at + banks[k].body.size(), 0x20);
    }
    Bytes out(at);
    std::memcpy(out.data(), "mmx", 4);
    put32(out, 4, uint32_t(at));
    std::copy(mmp.begin() + 8, mmp.begin() + 16, out.begin() + 8);
    put32(out, 0x10, 0x100);
    put32(out, 0x14, 3);
    for (int k = 0; k < 3; ++k) {
        put32(out, 0x18 + 16 * k, uint32_t(places[k][0]));
        put32(out, 0x1c + 16 * k, uint32_t(banks[k].header.size()));
        put32(out, 0x20 + 16 * k, uint32_t(places[k][1]));
        put32(out, 0x24 + 16 * k, uint32_t(banks[k].body.size()));
        std::copy(banks[k].header.begin(), banks[k].header.end(), out.begin() + long(places[k][0]));
        std::copy(banks[k].body.begin(), banks[k].body.end(), out.begin() + long(places[k][1]));
    }
    return out;
}

} // namespace guest
