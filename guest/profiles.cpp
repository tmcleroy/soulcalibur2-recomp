/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The pack has 96 parts: 0, the profiles' and stages' text; 1-31, each character's three cameras in the viewer (its
   menu's, the profile's and the voices': six floats each); 32-63 and 64-95, each character's voices with the Japanese
   and with the English ones: a u32 count, that many pairs of u16 (kind of line, which of them), a u16 count and that
   many u16 (the order they are listed in). Every part is padded to 128 bytes.

   The game has a fixed 0x12000 bytes for it, the end of a region of its memory, which the European disc's largest copy
   all but fills, so the parts are written without that padding: the pack with both guests is smaller than the disc's. */
#include "profiles.h"

#include "olnk.h"

namespace guest {

namespace {

constexpr uint32_t PARTS = 96, VOICES = 32, VOICES_ENGLISH = 64;
constexpr size_t CAMERAS = 3 * 6 * 4;

std::vector<Bytes> parts(const Bytes &pack, bool big_endian)
{
    auto out = pack_parts(pack, big_endian);
    if (!out || out->size() != PARTS) throw Error("the profile viewer's file is not what was expected");
    return *out;
}

/* What a part holds, without its padding, in the Xbox's byte order */
Bytes trimmed(const Bytes &part, uint32_t index, bool big_endian)
{
    if (part.empty() || index == 0) return part;
    auto u32 = [&](size_t at) { return big_endian ? be32(part, at) : le32(part, at); };
    auto u16 = [&](size_t at) { return big_endian ? be16(part, at) : le16(part, at); };
    Bytes out;
    if (index < VOICES) {
        for (size_t at = 0; at < CAMERAS; at += 4) add32(out, u32(at));
        return out;
    }
    const uint32_t lines = u32(0);
    need(part, 4, size_t(lines) * 4);
    const size_t order = 4 + size_t(lines) * 4, end = order + 2 + size_t(u16(order)) * 2;
    need(part, 0, end);
    add32(out, lines);
    for (size_t at = 4; at < end; at += 2) add16(out, u16(at));
    return out;
}

} // namespace

Bytes profiles_with(const Bytes &xbox, const Bytes &own, bool big_endian, uint32_t character)
{
    std::vector<Bytes> out = parts(xbox, false);
    const std::vector<Bytes> from = parts(own, big_endian);
    for (uint32_t i = 0; i < PARTS; ++i) out[i] = trimmed(out[i], i, false);
    for (uint32_t i : {character, VOICES + character, VOICES_ENGLISH + character}) {
        if (from.at(i).empty())
            throw Error("the profile viewer's file has no part for character " + std::to_string(character));
        out.at(i) = trimmed(from.at(i), i, big_endian);
    }
    return build_pack(out, 0x10);
}

} // namespace guest
