/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Soulcalibur III's stages for SC2's stage select (sc3.h). */
#include "sc3.h"

#include "olnk.h"
#include "ps2tex.h"
#include "sound.h"
#include "vmp.h"
#include "text.h"   /* recomp-common's 5x7 font, for the pictures' names */

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

namespace guest {

namespace {

/* A stage: its SC3 /4 pack, its name (a string of /2/9's part 1), its picture (an SC3 /2 unlock picture, or the
   stage drawn from a view: views 0-3 from the fight's middle, 4-7 from high above), its music (SC3's BGM.AFS file
   3 x music). The names are not in SC3's stage order after its 14th stage; they and the unlock pictures were matched
   to the stages by eye. Lakeside Coliseum (No Cage) has no pack of its own. */
struct Stage {
    uint32_t pack, name;
    int32_t picture;   /* >= 0 an unlock picture; else -1 - view */
    uint32_t music;
};
constexpr int32_t view(int32_t k) { return -1 - k; }
constexpr int32_t high(int32_t k) { return -1 - (4 + k); }
constexpr Stage STAGES[] = {
    {14, 62, view(0), 1},   {21, 63, 383, 1},       {28, 64, 387, 1},       {40, 65, view(1), 2},   {54, 66, 376, 3},
    {74, 67, view(1), 4},   {88, 68, view(1), 5},   {102, 69, view(2), 6},  {116, 70, view(1), 7},  {130, 71, view(0), 8},
    {170, 73, 373, 10},     {190, 74, 374, 11},     {204, 75, view(1), 12}, {224, 76, 375, 13},     {238, 77, view(1), 14},
    {326, 78, 377, 19},     {670, 79, 372, 9},      {340, 81, view(0), 20}, {560, 82, high(1), 21}, {368, 83, view(1), 22},
    {382, 84, view(0), 23}, {312, 85, 381, 18},     {410, 86, 382, 25},     {608, 87, high(0), 24}, {258, 88, 380, 15},
    {298, 89, 379, 17},     {272, 90, 378, 16},     {279, 91, 386, 16},     {286, 92, 385, 16},
};
constexpr uint32_t STAGE_COUNT = sizeof STAGES / sizeof STAGES[0];
/* SC2's /3 entries by stage, and the stage of each of the select's ten one-version cells (cell 1 first): a stage's
   pack takes the cell's own stage's pack's other parts, and its six entries after */
constexpr uint32_t SC2_FIRST[] = {0, 14, 28, 42, 56, 70, 84, 98, 112, 126, 140, 154, 168, 188, 208, 240, 322};
constexpr uint32_t CELL_STAGES[] = {1, 5, 3, 8, 7, 9, 10, 6, 4, 2};
constexpr uint32_t TEMPLATE = 121;   /* an SC2 picture whose frame the pictures take */
constexpr uint32_t NAMES_ENTRY = 9;  /* /2/9 part 1: the stage names */
/* the views: (eye, target, degrees across) */
struct View {
    std::array<double, 3> eye, target;
    double hfov;
};
constexpr View VIEWS[] = {
    {{0, 2.5, -10}, {0, 1.5, 0}, 75}, {{0, 2.5, 10}, {0, 1.5, 0}, 75},
    {{-10, 2.5, 0}, {0, 1.5, 0}, 75}, {{10, 2.5, 0}, {0, 1.5, 0}, 75},
    {{0, 7, -18}, {0, 1, 0}, 80},     {{0, 7, 18}, {0, 1, 0}, 80},
    {{-18, 7, 0}, {0, 1, 0}, 80},     {{18, 7, 0}, {0, 1, 0}, 80},
};

using Rgb = std::array<uint8_t, 3>;
struct Picture {
    uint32_t width = 0, height = 0;
    std::vector<Rgb> pixels;
    Rgb &at(uint32_t x, uint32_t y) { return pixels[size_t(y) * width + x]; }
    const Rgb &at(uint32_t x, uint32_t y) const { return pixels[size_t(y) * width + x]; }
};

/* ---- the select's bank (/2/10 part 0): a VXT of P8 images ---- */

struct SelectImage {
    uint32_t flags, vw, vh, sw, sh;
    Bytes palette, pixels;
};

std::vector<SelectImage> read_select(const Bytes &v)
{
    const uint32_t n = le32(v, 8);
    std::vector<SelectImage> out;
    for (uint32_t k = 0; k < n; ++k) {
        const size_t e = 0x14 + 0x24 * size_t(k);
        const uint32_t word0 = le32(v, e), flags = le32(v, e + 4), dims = le32(v, e + 12), at = le32(v, e + 16),
                       format = le32(v, e + 20), sdims = le32(v, e + 24), levels = le32(v, e + 28);
        if (format != 0x0b || levels != 1) throw Error("the stage select's pictures are not all P8");
        const uint32_t sw = sdims & 0xffff, sh = sdims >> 16;
        out.push_back({flags, dims & 0xffff, dims >> 16, sw, sh, slice(v, le32(v, word0), 0x400), slice(v, at, size_t(sw) * sh)});
    }
    return out;
}

Bytes write_select(const std::vector<SelectImage> &images)
{
    const size_t count = images.size(), descriptors = 0x14 + 0x24 * count;
    const size_t palettes_at = align(descriptors + 12 * count, 0x80), data_at = align(palettes_at + 0x400 * count, 0x80);
    size_t total = data_at;
    for (const SelectImage &i : images) total += align(size_t(i.sw) * i.sh, 0x80);
    Bytes out(total);
    std::memcpy(out.data(), "VXT.\x02\x04\x02\x00", 8);
    put32(out, 8, uint32_t(count));
    put32(out, 12, 0x14);
    put32(out, 16, uint32_t(descriptors + 12 * count));
    size_t at = data_at;
    for (size_t k = 0; k < count; ++k) {
        const SelectImage &i = images[k];
        std::copy(i.palette.begin(), i.palette.end(), out.begin() + long(palettes_at + 0x400 * k));
        std::copy(i.pixels.begin(), i.pixels.end(), out.begin() + long(at));
        const size_t e = 0x14 + 0x24 * k;
        const uint32_t words[9] = {uint32_t(descriptors + 12 * k), i.flags, 0, i.vh << 16 | i.vw, uint32_t(at), 0x0b,
                                   i.sh << 16 | i.sw, 1, 0};
        for (int w = 0; w < 9; ++w) put32(out, e + 4 * size_t(w), words[w]);
        put32(out, descriptors + 12 * k, uint32_t(palettes_at + 0x400 * k));
        put32(out, descriptors + 12 * k + 4, 0x100);
        at += align(size_t(i.sw) * i.sh, 0x80);
    }
    return out;
}

/* The Xbox's swizzled place of (x, y) in a w x h power-of-two texture: x and y bits interleaved (x first) while both
   have bits, then the larger side's. */
uint32_t swizzle(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    uint32_t i = 0, shift = 0;
    for (uint32_t b = 0; (1u << b) < w || (1u << b) < h; ++b) {
        if ((1u << b) < w) i |= ((x >> b) & 1) << shift++;
        if ((1u << b) < h) i |= ((y >> b) & 1) << shift++;
    }
    return i;
}

/* ---- the pictures: SC2's frame, the stage's picture in its window, the name on a band at the bottom ---- */

constexpr uint32_t X0 = 8, Y0 = 11, W = 128, H = 90;   /* the window inside the frame */

int64_t floor_div(int64_t a, int64_t b) { return a / b - ((a % b != 0) && ((a < 0) != (b < 0))); }

/* box-filter resize: each pixel the mean of the source pixels it covers */
Picture resize(const Picture &p, uint32_t w, uint32_t h)
{
    Picture out{w, h, std::vector<Rgb>(size_t(w) * h)};
    for (uint32_t y = 0; y < h; ++y) {
        const uint32_t ya = y * p.height / h, yb = std::max(ya + 1, (y + 1) * p.height / h);
        for (uint32_t x = 0; x < w; ++x) {
            const uint32_t xa = x * p.width / w, xb = std::max(xa + 1, (x + 1) * p.width / w);
            const uint32_t n = (yb - ya) * (xb - xa);
            uint32_t acc[3] = {0, 0, 0};
            for (uint32_t yy = ya; yy < yb; ++yy)
                for (uint32_t xx = xa; xx < xb; ++xx)
                    for (int c = 0; c < 3; ++c) acc[c] += p.at(xx, yy)[c];
            out.at(x, y) = {uint8_t(acc[0] / n), uint8_t(acc[1] / n), uint8_t(acc[2] / n)};
        }
    }
    return out;
}

/* the largest centred crop of the aspect w:h, resized to w x h */
Picture cover(const Picture &p, uint32_t w, uint32_t h)
{
    Picture crop;
    if (uint64_t(p.width) * h > uint64_t(p.height) * w) {
        const uint32_t cw = p.height * w / h, x = (p.width - cw) / 2;
        crop = {cw, p.height, {}};
        for (uint32_t yy = 0; yy < p.height; ++yy)
            for (uint32_t xx = 0; xx < cw; ++xx) crop.pixels.push_back(p.at(x + xx, yy));
    } else {
        const uint32_t ch = p.width * h / w, y = (p.height - ch) / 2;
        crop = {p.width, ch, {}};
        for (uint32_t yy = 0; yy < ch; ++yy)
            for (uint32_t xx = 0; xx < p.width; ++xx) crop.pixels.push_back(p.at(xx, y + yy));
    }
    return resize(crop, w, h);
}

std::vector<std::string> wrap(const std::string &name, size_t width)
{
    std::vector<std::string> words, lines;
    size_t start = 0;
    for (;;) {
        const size_t space = name.find(' ', start);
        words.push_back(name.substr(start, space == std::string::npos ? std::string::npos : space - start));
        if (space == std::string::npos) break;
        start = space + 1;
    }
    std::string line;
    for (const std::string &word : words) {
        if (!line.empty() && line.size() + 1 + word.size() > width) {
            lines.push_back(line);
            line = word;
        } else {
            line = line.empty() ? word : line + " " + word;
        }
    }
    lines.push_back(line);
    return lines;
}

/* the name, centred, in one or two lines on a dark band at the window's bottom */
void caption(Picture &img, const std::string &name)
{
    const auto lines = wrap(name, W / 6);
    const uint32_t band = 3 + 10 * uint32_t(lines.size());
    for (uint32_t y = H - std::min(band, H); y < H; ++y)
        for (uint32_t x = 0; x < W; ++x)
            for (int c = 0; c < 3; ++c) img.at(x, y)[c] = uint8_t(img.at(x, y)[c] * 3 / 10);
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string &line = lines[i];
        const int64_t x0 = floor_div(int64_t(W) - (6 * int64_t(line.size()) - 1), 2);
        const int64_t y0 = int64_t(H) - band + 2 + 10 * int64_t(i);
        for (size_t c = 0; c < line.size(); ++c) {
            const uint8_t ch = uint8_t(line[c]);
            const uint32_t code = ch >= 32 && ch < 127 ? ch : '?';
            for (int col = 0; col < 5; ++col) {
                const uint8_t bits = recomp::text::kFont[code - 32][col];
                for (int row = 0; row < 8; ++row)
                    if (bits >> row & 1) {
                        const int64_t x = x0 + 6 * int64_t(c) + col, y = y0 + row;
                        if (x >= 0 && x < int64_t(W) && y >= 0 && y < int64_t(H)) img.at(uint32_t(x), uint32_t(y)) = {255, 255, 255};
                    }
            }
        }
    }
}

uint32_t pack_rgb(const Rgb &p) { return uint32_t(p[0]) << 16 | uint32_t(p[1]) << 8 | p[2]; }
uint8_t channel(uint32_t p, int c) { return uint8_t(p >> (16 - 8 * c)); }

/* a palette of up to n colours: boxes split at the median of their widest channel (ties: the earlier box) */
std::vector<Rgb> median_cut(const std::vector<Rgb> &pixels, size_t n)
{
    std::set<uint32_t> distinct;
    for (const Rgb &p : pixels) distinct.insert(pack_rgb(p));
    std::vector<std::vector<uint32_t>> boxes = {std::vector<uint32_t>(distinct.begin(), distinct.end())};
    while (boxes.size() < n) {
        int best = -1, bc = 0;
        int64_t bi = -1;
        for (size_t i = 0; i < boxes.size(); ++i) {
            if (boxes[i].size() < 2) continue;
            for (int c = 0; c < 3; ++c) {
                int lo = 255, hi = 0;
                for (uint32_t p : boxes[i]) {
                    lo = std::min<int>(lo, channel(p, c));
                    hi = std::max<int>(hi, channel(p, c));
                }
                if (hi - lo > best) {
                    best = hi - lo;
                    bi = int64_t(i);
                    bc = c;
                }
            }
        }
        if (bi < 0) break;
        std::vector<uint32_t> box = boxes[size_t(bi)];
        std::sort(box.begin(), box.end(), [bc](uint32_t a, uint32_t b) {
            return channel(a, bc) != channel(b, bc) ? channel(a, bc) < channel(b, bc) : a < b;
        });
        const size_t half = box.size() / 2;
        boxes[size_t(bi)] = std::vector<uint32_t>(box.begin(), box.begin() + long(half));
        boxes.insert(boxes.begin() + bi + 1, std::vector<uint32_t>(box.begin() + long(half), box.end()));
    }
    std::vector<Rgb> palette;
    for (const auto &box : boxes) {
        uint64_t sum[3] = {0, 0, 0};
        for (uint32_t p : box)
            for (int c = 0; c < 3; ++c) sum[c] += channel(p, c);
        palette.push_back({uint8_t(sum[0] / box.size()), uint8_t(sum[1] / box.size()), uint8_t(sum[2] / box.size())});
    }
    return palette;
}

/* A select picture like the template (one of SC2's), the picture in its window and the name on it; P8, a median-cut
   palette of 255 colours and the frame's clear pixels in colour 255 (clear). */
SelectImage card(const SelectImage &t, const Picture &picture, const std::string &name)
{
    Picture full{t.vw, t.vh, {}};
    std::vector<bool> clear(size_t(t.vw) * t.vh);
    for (uint32_t y = 0; y < t.vh; ++y)
        for (uint32_t x = 0; x < t.vw; ++x) {
            const uint8_t i = t.pixels.at(swizzle(x, y, t.sw, t.sh));
            full.pixels.push_back({t.palette[4 * i + 2], t.palette[4 * i + 1], t.palette[4 * i]});
            clear[size_t(y) * t.vw + x] = t.palette[4 * i + 3] == 0;
        }
    Picture img = cover(picture, W, H);
    caption(img, name);
    for (uint32_t y = 0; y < H; ++y)
        for (uint32_t x = 0; x < W; ++x) full.at(X0 + x, Y0 + y) = img.at(x, y);
    std::vector<Rgb> flat;
    for (size_t i = 0; i < full.pixels.size(); ++i)
        if (!clear[i]) flat.push_back(full.pixels[i]);
    std::vector<Rgb> palette = median_cut(flat, 255);
    palette.resize(255, Rgb{0, 0, 0});
    std::map<uint32_t, uint8_t> nearest;
    SelectImage out{t.flags, t.vw, t.vh, t.sw, t.sh, Bytes(0x400), Bytes(size_t(t.sw) * t.sh)};
    for (uint32_t y = 0; y < t.vh; ++y)
        for (uint32_t x = 0; x < t.vw; ++x) {
            uint8_t index = 255;
            if (!clear[size_t(y) * t.vw + x]) {
                const Rgb &p = full.at(x, y);
                const auto found = nearest.find(pack_rgb(p));
                if (found != nearest.end()) {
                    index = found->second;
                } else {
                    int best = -1;
                    for (size_t i = 0; i < palette.size(); ++i) {
                        int d = 0;
                        for (int c = 0; c < 3; ++c) d += (palette[i][c] - p[c]) * (palette[i][c] - p[c]);
                        if (best < 0 || d < best) {
                            best = d;
                            index = uint8_t(i);
                        }
                    }
                    nearest[pack_rgb(p)] = index;
                }
            }
            out.pixels[swizzle(x, y, t.sw, t.sh)] = index;
        }
    for (size_t i = 0; i < palette.size(); ++i) {
        out.palette[4 * i] = palette[i][2];
        out.palette[4 * i + 1] = palette[i][1];
        out.palette[4 * i + 2] = palette[i][0];
        out.palette[4 * i + 3] = 0xff;
    }
    return out;
}

/* ---- the rest of a stage's pack ---- */

/* Collision (pack part 1), SC3's version 3 as SC2's version 2: the same layout (7 floats, u16 rows, u16 triangles,
   u16 list entries, u8 1, u8 version, u32 end, date, time; the grid rows, the slab lists, the triangles of 64 bytes:
   +00 v0 xyz, w; +10 v1 xyz, index; +20 normal, d; +30 v2 xyz, flags). Version 2 keeps the triangle's highest y in
   v0.w (-10000 when it cannot be stood on) and 0 in the index's high half; version 3 a flag word there (bit 0: can
      stand on it) and 0xffff. The triangle's surface (its flags' low byte) is a number one bit lower in SC3: bits 3-7
   (floors 0-8, its ten step-sound groups; 12, 13, 14 the ring's edge, the drop below it, the ground beyond: 0x61,
   0x69, 0x71 as walls) where SC2 has bits 4-7 (0xc1, 0xd1, 0xe1, which every stage of both games has); bits 0-2 are
   the same (bit 0 a wall). Left as they were, SC2 takes the edge for walls and the ring has no way out. */
Bytes sc3_collision(Bytes d)
{
    need(d, 0, 0x28);
    if (d[0x23] == 2) return d;
    if (d[0x23] != 3) throw Error("Soulcalibur III stage collision of version " + std::to_string(d[0x23]));
    d[0x23] = 2;
    const uint32_t ntri = le16(d, 0x1e), end = le32(d, 0x24);
    if (uint64_t(end) + 0x10 < 64ull * ntri) throw Error("Soulcalibur III stage collision cut short");
    const size_t at = size_t(end) + 0x10 - 64 * size_t(ntri);
    if (d.size() < size_t(end) + 0x10) {
        /* (a few packs end the part before the last triangle's third corner: that corner made its first) */
        const size_t last = at + 64 * size_t(ntri - 1);
        d.resize(size_t(end) + 0x10);
        std::copy(d.begin() + long(last), d.begin() + long(last + 12), d.begin() + long(last + 0x30));
        std::fill(d.begin() + long(last + 0x3c), d.begin() + long(last + 0x40), 0);
    }
    for (uint32_t k = 0; k < ntri; ++k) {
        const size_t o = at + 64 * size_t(k);
        double f[16];
        for (int i = 0; i < 16; ++i) f[i] = double(lef(d, o + 4 * size_t(i)));
        if ((le32(d, o + 0x1c) & 0xffff) != k) throw Error("Soulcalibur III stage collision out of order");
        const uint32_t flags = le32(d, o + 0x0c);
        /* (the heights raised by nothing, as coll2.py's --lift 0 does: a -0.0 comes out 0.0) */
        for (int i : {1, 5, 13}) f[i] += 0.0;
        f[11] -= 0.0 * f[9];
        f[3] = (flags & 1) ? std::max({f[1], f[5], f[13]}) : -10000.0;
        const uint32_t type = le32(d, o + 0x3c), surface = (type >> 3) & 0x1f;
        if (surface < 16) put32(d, o + 0x3c, (type & ~0xffu) | surface << 4 | (type & 7));
        for (int i : {0, 1, 2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14}) putf(d, o + 4 * size_t(i), float(f[i]));
        put32(d, o + 0x1c, k);
    }
    return d;
}

Picture texture_picture(const Ps2Texture &t)
{
    Picture p{t.width, t.height, {}};
    for (const auto &px : t.rows()) p.pixels.push_back({px[0], px[1], px[2]});
    return p;
}

std::vector<std::string> stage_names(const Olnk &sc3)
{
    const auto parts = pack_parts(sc3.child(2).bytes(NAMES_ENTRY), false);
    if (!parts || parts->size() < 2) throw Error("the Soulcalibur III disc's stage names are missing");
    const Bytes &p = parts->at(1);
    const uint32_t n = le32(p, 4);
    const size_t base = 8 + 4 * size_t(n);
    std::vector<std::string> out;
    for (uint32_t i = 0; i < n; ++i) {
        size_t at = base + le32(p, 8 + 4 * size_t(i));
        std::string s;
        while (at < p.size() && p[at]) s.push_back(char(p[at++]));
        out.push_back(s);
    }
    return out;
}

} // namespace

uint32_t sc3_stage_count() { return STAGE_COUNT; }

DiscFile open_sc3_root(const std::string &path)
{
    DiscFile disc = open_ps2_root(path);
    if (disc.game_id.empty() && disc.size == SC3_ROOT_SIZE) disc.game_id = SC3_ID;
    if (disc.game_id != SC3_ID)
        throw Error("not the Soulcalibur III disc (USA, " + std::string(SC3_ID) + "): " + path);
    return disc;
}

bool is_sc3_disc(const std::string &path)
{
    try {
        return open_ps2_root(path).game_id == SC3_ID || open_ps2_root(path).size == SC3_ROOT_SIZE;
    } catch (const std::exception &) {
        return false;
    }
}

void add_sc3_stages(const DiscFile &sc3, Bytes &select_bank, std::vector<Bytes> &e3, std::vector<uint32_t> &t3,
                    std::vector<Bytes> &music, const std::function<void()> &step, bool european)
{
    if (sc3.game_id != SC3_ID)
        throw Error("the Soulcalibur III disc is " + (sc3.game_id.empty() ? std::string("another disc") : sc3.game_id) +
                    ", not Soulcalibur III (USA, " + SC3_ID + ")");
    if (!sc3.music) throw Error("the Soulcalibur III disc has no BGM.AFS");
    if (e3.size() != SC3_FIRST_ENTRY) throw Error("the Xbox disc's stages are not Soulcalibur II's");
    const Olnk root(sc3.read, 0), packs = root.child(4), ui = root.child(2);
    const auto names = stage_names(root);
    std::vector<SelectImage> images = read_select(select_bank);
    const uint32_t frame_at = TEMPLATE + (european ? 6u : 0u);   /* (the European disc's 6 more icons first) */
    if (images.size() < (european ? 154u : 148u)) throw Error("the stage select's pictures are not Soulcalibur II's");
    const SelectImage frame = images[frame_at];
    for (const Stage &s : STAGES) {
        const auto parts = pack_parts(packs.bytes(s.pack), false);
        if (!parts || parts->size() < 11) throw Error("the Soulcalibur III disc's stage " + std::to_string(s.pack) + " is not a stage");
        const Bytes &model = parts->at(0);
        Picture picture;
        if (s.picture >= 0) {
            const Bytes unlock = ui.bytes(uint32_t(s.picture));
            Ps2Bank3 bank(unlock, 0);
            picture = texture_picture(bank.texture(0));
        } else {
            const View &v = VIEWS[-1 - s.picture];
            picture = {256, 180, {}};
            for (const auto &px : render_sc3_stage(model, 256, 180, v.eye, v.target, v.hfov)) picture.pixels.push_back(px);
        }
        if (s.name >= names.size()) throw Error("the Soulcalibur III disc's stage names are fewer than its stages");
        images.push_back(card(frame, picture, names[s.name]));
        const uint32_t k = uint32_t(&s - STAGES);
        const uint32_t base = SC2_FIRST[CELL_STAGES[k % 10]];
        const Bytes own = e3.at(base);
        auto pack = pack_parts(own, false);
        if (!pack || pack->size() < 5) throw Error("the Xbox disc's stage " + std::to_string(base) + " is not a stage");
        pack->at(0) = convert_sc3_stage(model);
        pack->at(1) = sc3_collision(parts->at(1));
        pack->at(2) = parts->at(2);
        pack->at(4) = convert_sc3_stage_sounds(parts->at(10));
        e3.push_back(build_pack(*pack, pack_alignment(own)));
        for (uint32_t j = 1; j < 7; ++j) e3.push_back(e3.at(base + j));
        for (uint32_t j = 0; j < 7; ++j) t3.push_back(t3.at(base + j));
        Bytes track = sc3.music(3 * s.music);
        if (track.size() < 0x20 || track[0] != 0x80 || track[1] != 0x00)
            throw Error("the Soulcalibur III disc's BGM.AFS file " + std::to_string(3 * s.music) + " is not an ADX stream");
        music.push_back(std::move(track));
        if (step) step();
    }
    select_bank = write_select(images);
}

void write_afs(const std::string &path, const std::vector<Bytes> &files)
{
    size_t at = align(8 + 8 * files.size() + 8, 0x800);
    Bytes head = {'A', 'F', 'S', 0};
    add32(head, uint32_t(files.size()));
    std::vector<size_t> offsets;
    for (const Bytes &f : files) {
        offsets.push_back(at);
        add32(head, uint32_t(at));
        add32(head, uint32_t(f.size()));
        at = align(at + f.size(), 0x800);
    }
    head.resize(head.size() + 8);
    std::FILE *out = std::fopen(path.c_str(), "wb");
    if (!out) throw Error("couldn't write " + path);
    bool ok = std::fwrite(head.data(), 1, head.size(), out) == head.size();
    size_t written = head.size();
    const Bytes zeros(0x800);
    for (size_t i = 0; i < files.size() && ok; ++i) {
        while (ok && written < offsets[i]) {
            const size_t n = std::min(zeros.size(), offsets[i] - written);
            ok = std::fwrite(zeros.data(), 1, n, out) == n;
            written += n;
        }
        ok = ok && std::fwrite(files[i].data(), 1, files[i].size(), out) == files[i].size();
        written += files[i].size();
    }
    while (ok && written < at) {
        const size_t n = std::min(zeros.size(), at - written);
        ok = std::fwrite(zeros.data(), 1, n, out) == n;
        written += n;
    }
    ok = std::fclose(out) == 0 && ok;
    if (!ok) throw Error("couldn't write " + path);
}

} // namespace guest
