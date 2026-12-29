/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sc2_cloth.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace sc2 {
namespace {

constexpr uint32_t kDraw = 0x28u, kTexture = 36u, kCloth = 0xfeu, kPlain = 0xfed8d8d8u;

struct Bytes {
    const uint8_t *at;
    size_t size;
    bool Has(uint64_t from, uint64_t count) const { return from <= size && count <= size - from; }
    uint32_t Word(uint64_t from) const
    {
        uint32_t v = 0u;
        if (Has(from, 4u)) std::memcpy(&v, at + from, 4u);
        return v;
    }
    uint32_t Half(uint64_t from) const { return Has(from, 2u) ? at[from] | uint32_t(at[from + 1]) << 8 : 0u; }
};

struct Draw {
    uint32_t flags, count, list, colours, points, texture;
};

/* How light a DXT texture is about a spot: the middle of its block's two colours. Below 0: another format */
float LightAt(const Bytes &m, uint32_t entry, uint32_t base, float u, float v)
{
    const uint32_t shape = m.Word(entry + 12u), format = m.Word(entry + 20u), width = shape & 0xffffu, height = shape >> 16;
    if ((format != 12u && format != 14u && format != 15u) || width < 4u || height < 4u || !std::isfinite(u) || !std::isfinite(v)) return -1.0f;
    const uint32_t x = std::min(width - 1u, uint32_t((u - std::floor(u)) * float(width))) / 4u;
    const uint32_t y = std::min(height - 1u, uint32_t((v - std::floor(v)) * float(height))) / 4u;
    const uint32_t block = format == 12u ? 8u : 16u;
    const uint64_t at = uint64_t(base) + m.Word(entry + 16u) + uint64_t(y * (width / 4u) + x) * block + block - 8u;
    if (!m.Has(at, 4u)) return -1.0f;
    float sum = 0.0f;
    for (uint32_t i = 0; i < 2u; ++i) {
        const uint32_t c = m.Half(at + 2u * i);
        sum += .299f * float(c >> 11) / 31.0f + .587f * float(c >> 5 & 63u) / 63.0f + .114f * float(c & 31u) / 31.0f;
    }
    return sum / 2.0f;
}

} // namespace

bool TagCloth(uint8_t *model, size_t size, int place, ClothFacts &facts)
{
    facts = ClothFacts{};
    const Bytes m{model, size};
    const uint32_t pieces = m.Half(0xcu) + m.Half(0xeu) + m.Half(0x10u), draws = m.Word(0x2cu), base = m.Word(0x18u);
    if (pieces == 0u || pieces > 256u || !m.Has(draws, uint64_t(kDraw) * pieces)) return false;
    std::vector<Draw> cloth;
    uint32_t count = 0u;
    for (uint32_t k = 0; k < pieces; ++k) {
        const uint32_t at = draws + kDraw * k;
        const Draw one{m.Word(at), m.Word(at + 4u), m.Word(at + 16u), m.Word(at + 20u), m.Word(at + 24u), m.Word(m.Word(at + 12u) + 8u)};
        if ((one.flags & 4u) == 0u || one.count < 4u || !m.Has(one.list, 2ull * one.count)) continue;
        if (!m.Has(one.colours + 12ull * m.Half(one.list), 12u) || model[one.colours + 12u * m.Half(one.list) + 3u] != kCloth) continue;
        if (!cloth.empty() && (one.colours != cloth[0].colours || one.points != cloth[0].points)) return false;
        uint32_t most = 0u;
        for (uint32_t i = 0; i < one.count; ++i) most = std::max(most, m.Half(one.list + 2ull * i));
        if (!m.Has(one.colours, 12ull * (most + 1u)) || !m.Has(one.points, 32ull * (most + 1u))) return false;
        count = std::max(count, most + 1u);
        cloth.push_back(one);
    }
    if (cloth.empty()) return false;

    /* Its pieces: points in one place are one point, and a triangle holds its three together */
    const auto coordinate = [&](uint32_t point, uint32_t axis) {
        float v;
        std::memcpy(&v, model + cloth[0].points + 32ull * point + 4u * axis, 4u);
        return v;
    };
    std::vector<int32_t> group(count, -1);
    const auto root = [&](int32_t i) {
        while (group[size_t(i)] != i) i = group[size_t(i)] = group[size_t(group[size_t(i)])];
        return i;
    };
    std::unordered_map<uint64_t, int32_t> spots;
    const auto enter = [&](uint32_t point) {
        if (group[point] >= 0) return;
        uint64_t key = 0u;
        for (uint32_t axis = 0; axis < 3u; ++axis)
            key = key << 21 | (uint64_t(int64_t(std::lround(coordinate(point, axis) / .0008f))) & 0x1fffffu);
        const auto at = spots.emplace(key, int32_t(point));
        group[point] = at.first->second;
    };
    const auto triangles = [&](const Draw &one, auto &&each) {
        const bool list = (one.flags & 0x10000u) != 0u;
        for (uint32_t i = 0; i + 2u < one.count; i += list ? 3u : 1u) {
            const uint32_t p[3] = {m.Half(one.list + 2ull * i), m.Half(one.list + 2ull * i + 2u), m.Half(one.list + 2ull * i + 4u)};
            if (p[0] != p[1] && p[1] != p[2] && p[0] != p[2]) each(p);
        }
    };
    for (const Draw &one : cloth)
        triangles(one, [&](const uint32_t *p) {
            for (int e = 0; e < 3; ++e) enter(p[e]);
            const int32_t a = root(int32_t(p[0]));
            for (int e = 1; e < 3; ++e) group[size_t(root(int32_t(p[e])))] = a;
        });

    /* A piece that starts at the hips and ends at the chest, and is no hanging string, is a one-piece; of the others
       those that reach the ribs are the top's (its bow's ends too; high-cut hips do not) */
    struct Extent { float low = 1e9f, high = -1e9f, left = 1e9f, right = -1e9f; };
    std::unordered_map<int32_t, Extent> extents;
    for (uint32_t i = 0; i < count; ++i) {
        if (group[i] < 0) continue;
        Extent &e = extents[root(int32_t(i))];
        const float x = coordinate(i, 0u), y = coordinate(i, 1u);
        e.low = std::min(e.low, y); e.high = std::max(e.high, y);
        e.left = std::min(e.left, x); e.right = std::max(e.right, x);
    }
    bool whole = false;
    for (const auto &one : extents)
        if (one.second.low < 1.0f && one.second.high > 1.24f && one.second.right - one.second.left > .15f) whole = true;
    float sum[kClothParts] = {}, seen[kClothParts] = {};
    std::vector<uint8_t> part(count, 0xffu);
    for (uint32_t i = 0; i < count; ++i) {
        if (group[i] < 0) continue;
        part[i] = whole || extents[root(int32_t(i))].high > 1.2f ? kTop : kBottom;
        facts.has[part[i]] = true;
        const uint32_t number = 2u * uint32_t(place) + part[i], c = kPlain | (number & 3u) << 16 | (number >> 2) << 8;
        std::memcpy(model + cloth[0].colours + 12ull * i, &c, 4u);
    }
    for (const Draw &one : cloth)
        triangles(one, [&](const uint32_t *p) {
            float uv[2];
            std::memcpy(uv, model + one.colours + 12ull * p[0] + 4u, 8u);
            const float light = one.texture != 0u ? LightAt(m, one.texture, base, uv[0], uv[1]) : -1.0f;
            if (light < 0.0f) return;
            sum[part[p[0]]] += light;
            seen[part[p[0]]] += 1.0f;
        });
    for (int i = 0; i < kClothParts; ++i) facts.light[i] = seen[i] > 0.0f ? sum[i] / seen[i] : .5f;
    return true;
}

void HueToRgb(float hue, float saturation, float value, float rgb[3])
{
    for (int i = 0; i < 3; ++i) {
        const float k = std::fmod(hue / 60.0f + (i == 0 ? 5.0f : i == 1 ? 3.0f : 1.0f), 6.0f);
        rgb[i] = value * (1.0f - saturation * std::max(0.0f, std::min(1.0f, std::min(k, 4.0f - k))));
    }
}

/* Solid: the colour, and how light the texture is (above 0). Shift: the turn's cosine and sine, the saturation, and the
   lightness below 0. All 0: as it is. */
void ClothConstants(const ClothColour &colour, float light, float out[4])
{
    out[0] = out[1] = out[2] = out[3] = 0.0f;
    if (colour.mode == kSolid) {
        HueToRgb(float(colour.hue), float(colour.saturation) / 100.0f, float(colour.value) / 100.0f, out);
        out[3] = std::max(light, .04f);
    } else if (colour.mode == kShift) {
        const float turn = float(colour.hue) * 3.14159265f / 180.0f;
        out[0] = std::cos(turn);
        out[1] = std::sin(turn);
        out[2] = float(colour.saturation) / 80.0f;
        out[3] = -std::max(float(colour.value) / 90.0f, .02f);
    }
}

} // namespace sc2
