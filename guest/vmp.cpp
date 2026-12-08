/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The port of tools/guests/vmp.py (reading) and vmp2vmx.py (writing): the same
   bytes out. The arithmetic follows the Python's order step by step (doubles,
   no fused multiply-adds), so the floats written agree to the bit. */
#include "vmp.h"

#include "ps2tex.h"
#include "textures.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <functional>
#include <map>
#include <tuple>

namespace guest {

namespace {

using Vec3 = std::array<double, 3>;
using Mat3 = std::array<Vec3, 3>;

struct Influence {
    uint32_t bone;
    double weight;
    Vec3 position, normal;
    auto tie() const { return std::tie(bone, weight, position, normal); }
    bool operator<(const Influence &o) const { return tie() < o.tie(); }
};

struct Vertex {
    Vec3 position{}, normal{};
    uint32_t colour = 0;
    std::array<double, 2> uv{};
    std::vector<Influence> skin;
};

using Strip = std::vector<Vertex>;

double f32(const Bytes &b, size_t at) { return double(lef(b, at)); }

/* Python's sum() of three: from 0, so a -0.0 first term comes out +0.0 */
double sum3(double a, double b, double c) { return ((0.0 + a) + b) + c; }

constexpr double PI = 3.141592653589793;

/* ---- vmp.py ---- */

struct Unpack {
    uint32_t cmd, address;
    Bytes data;
};

std::vector<Unpack> unpacks(const Bytes &data, size_t at, uint32_t qwc)
{
    const size_t end = at + size_t(qwc) * 16;
    std::vector<Unpack> out;
    while (at < end) {
        const uint32_t code = le32(data, at), cmd = (code >> 24) & 0x7f;
        if ((cmd & 0x60) == 0x60) {
            const uint32_t num = (code >> 16) & 0xff;
            const size_t size = ((32u >> (cmd & 3)) * (((cmd >> 2) & 3) + 1) * num + 31) / 32 * 4;
            out.push_back({cmd, code & 0x3ff, slice(data, at + 4, size)});
            at += 4 + size;
        } else if (cmd == 0x50 || cmd == 0x51) {
            at = (at + 4 + size_t(code & 0xffff) * 16 + 15) & ~size_t(15);
        } else {
            at += 4;
        }
    }
    return out;
}

uint32_t colour_of(double r, double g, double b, double a)
{
    auto c = [](double f) { return uint32_t(std::max(0, std::min(255, int(std::nearbyint(f * 255 / 128))))); };
    return c(a) << 24 | c(r) << 16 | c(g) << 8 | c(b);
}

std::vector<std::pair<Vertex, uint32_t>> packet_vertices(const Bytes &data, size_t at, uint32_t qwc,
                                                         const std::vector<uint32_t> &palette)
{
    const auto u = unpacks(data, at, qwc);
    if (u.empty()) throw Error("a VIF packet with no data");
    const Bytes &first = u[0].data;
    const uint32_t count = le32(first, 0) & 0x7fff;
    std::vector<std::pair<Vertex, uint32_t>> out;
    if (u.size() == 1) {   /* skinned */
        size_t p = 16;
        for (uint32_t n = 0; n < count; ++n) {
            Vertex v;
            for (;;) {
                const uint32_t slot = le32(first, p + 28);
                const uint32_t index = (slot & 0x3ff) >> 2;
                if (index >= palette.size()) throw Error("a vertex names a bone its mesh has not");
                v.skin.push_back({palette[index], f32(first, p + 12), {f32(first, p), f32(first, p + 4), f32(first, p + 8)},
                                  {f32(first, p + 16), f32(first, p + 20), f32(first, p + 24)}});
                p += 32;
                if (slot & 0x8000) break;
            }
            v.uv = {f32(first, p), f32(first, p + 4)};
            const uint32_t restart = le32(first, p + 12) & 1;
            v.colour = colour_of(f32(first, p + 16), f32(first, p + 20), f32(first, p + 24), f32(first, p + 28));
            p += 32;
            out.emplace_back(std::move(v), restart);
        }
        return out;
    }
    std::map<uint32_t, const Unpack *> streams;
    for (size_t i = 1; i < u.size(); ++i) streams[u[i].address & 0xf] = &u[i];
    if (!streams.count(3) || !streams.count(2)) throw Error("a VIF packet without positions or colours");
    for (uint32_t k = 0; k < count; ++k) {
        Vertex v;
        const Bytes &pos = streams[3]->data;
        v.position = {f32(pos, 16 * k), f32(pos, 16 * k + 4), f32(pos, 16 * k + 8)};
        const uint32_t flags = le32(pos, 16 * k + 12);
        if (streams.count(4)) {
            const Bytes &nrm = streams[4]->data;
            v.normal = {f32(nrm, 12 * k), f32(nrm, 12 * k + 4), f32(nrm, 12 * k + 8)};
        }
        const Unpack &c = *streams[2];
        if (c.cmd == 0x6c)
            v.colour = colour_of(f32(c.data, 16 * k), f32(c.data, 16 * k + 4), f32(c.data, 16 * k + 8),
                                 f32(c.data, 16 * k + 12));
        else
            v.colour = colour_of(f32(c.data, 4 * k), f32(c.data, 4 * k), f32(c.data, 4 * k), f32(c.data, 4 * k));
        if (streams.count(1)) v.uv = {f32(streams[1]->data, 8 * k), f32(streams[1]->data, 8 * k + 4)};
        out.emplace_back(std::move(v), (flags >> 15) & 1);
    }
    return out;
}

std::vector<std::pair<uint32_t, uint32_t>> dma_refs(const Bytes &data, size_t at)
{
    std::vector<std::pair<uint32_t, uint32_t>> out;
    for (;;) {
        const uint32_t tag = le32(data, at), kind = (tag >> 28) & 7;
        if (kind == 3) out.emplace_back(le32(data, at + 4), tag & 0xffff);
        else if (kind == 6) return out;
        else if (kind != 1) throw Error("DMA tag " + std::to_string(kind) + " in a model");
        at += 16;
    }
}

struct Section {
    uint32_t kind = 0;
    std::vector<double> colours;
    bool has_texture = false;
    uint32_t texture = 0;
    uint32_t pass = 0;
    std::vector<std::pair<uint32_t, uint32_t>> packets;   /* (address, quadwords) */
};

std::vector<Section> block(const Bytes &data, size_t at)
{
    std::vector<Section> sections;
    Section *current = nullptr;
    auto need_current = [&]() {
        if (!current) throw Error("a model block command before its material");
    };
    for (;;) {
        const uint8_t tag = data.at(at), size = data.at(at + 1);
        const uint16_t argument = le16(data, at + 2);
        if (tag == 0) return sections;
        if (size == 0) throw Error("a model block command of no size");
        if (tag == 7) {
            Section s;
            s.kind = argument & 0xff;
            // The float payload is aligned in the model, not relative to this
            // command. Heihachi's translucent hair has a command at +8 mod 16.
            const size_t colours_at = (at + 4 + 15) & ~size_t(15);
            const size_t end = at + size;
            // Empty sections and trailing partial colours are valid: only read
            // complete RGBA quadwords, as the original parser did.
            const size_t colour_bytes = end > colours_at ? (end - colours_at) / 16 * 16 : 0;
            if (colour_bytes && (colours_at > data.size() || colour_bytes > data.size() - colours_at))
                throw Error("material colours past end of buffer");
            for (size_t p = 0; p < colour_bytes; p += 4) s.colours.push_back(f32(data, colours_at + p));
            sections.push_back(std::move(s));
            current = &sections.back();
        } else if (tag == 3) {
            need_current();
            current->has_texture = true;
            current->texture = le32(data, at + 4);
        } else if (tag == 1) {
            need_current();
        } else if (tag == 2) {
            need_current();
            current->packets.emplace_back(le32(data, at + 4), argument);
        } else if (tag == 5) {
            need_current();
            const auto refs = dma_refs(data, le32(data, at + 4));
            current->packets.insert(current->packets.end(), refs.begin(), refs.end());
        } else if (tag == 8) {
            need_current();
        } else {
            throw Error("model block command " + std::to_string(tag));
        }
        at += size;
    }
}

struct Record {
    bool skinned;
    std::vector<uint32_t> palette;
    std::vector<std::pair<uint32_t, uint32_t>> passes;   /* (pass, block) */
};

std::vector<Record> mesh_records(const Bytes &data)
{
    const uint32_t count = le16(data, 8);
    std::vector<Record> out;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t at = le32(data, 0x28 + 4 * size_t(i));
        Record r;
        r.skinned = data.at(at) != 0;
        const uint32_t entries = data.at(at + 1), n = data.at(at + 3);
        if (r.skinned)
            for (uint32_t k = 0; k < n; ++k) r.palette.push_back(data.at(at + 4 + k));
        else
            r.palette.push_back(n);
        const size_t pointers = at + (r.skinned ? 0x28 : 8);
        for (uint32_t k = 0; k < entries; ++k) {
            const uint32_t p = le32(data, pointers + 4 * size_t(k));
            r.passes.emplace_back(le32(data, p), le32(data, p + 4));
        }
        out.push_back(std::move(r));
    }
    return out;
}

std::vector<Strip> strips(const Bytes &data, const Record &record, const Section &section)
{
    std::vector<Strip> out;
    for (const auto &[address, qwc] : section.packets) {
        Strip current;
        bool previous = true;
        for (auto &[vertex, restart] : packet_vertices(data, address, qwc, record.palette)) {
            if (!vertex.skin.empty()) {
                double weight = 0;
                for (const Influence &i : vertex.skin) weight += i.weight;
                if (weight < 1e-6) {
                    out.push_back(std::move(current));
                    current.clear();
                    previous = true;
                    continue;
                }
            }
            if (restart && !previous) {
                out.push_back(std::move(current));
                current.clear();
            }
            current.push_back(vertex);
            previous = restart != 0;
        }
        out.push_back(std::move(current));
    }
    std::vector<Strip> kept;
    for (auto &s : out)
        if (s.size() >= 3) kept.push_back(std::move(s));
    return kept;
}

/* triangle i of a strip, as vmx.py reads it */
std::array<size_t, 3> triangle(size_t i) { return i % 2 == 0 ? std::array<size_t, 3>{i, i + 1, i + 2} : std::array<size_t, 3>{i + 1, i, i + 2}; }

/* ---- vmp2vmx.py ---- */

const double POWER[][2] = {{1.519, 2.0},  {1.755, 2.5},  {1.986, 3.0},  {2.884, 5.0},   {3.061, 5.4},
                           {3.092, 5.47}, {5.002, 9.806}, {5.087, 10.0}, {5.382, 10.672}, {5.526, 11.0},
                           {5.964, 12.0}, {6.403, 13.0}, {6.904, 14.144}, {7.279, 15.0}, {7.936, 16.5},
                           {9.469, 20.0}, {11.657, 25.0}, {13.845, 30.0}, {18.22, 40.0}};
constexpr size_t POWERS = sizeof POWER / sizeof POWER[0];

double specular_power(double value)
{
    if (value <= POWER[0][0]) return POWER[0][1];
    for (size_t k = 0; k + 1 < POWERS; ++k) {
        const double a = POWER[k][0], pa = POWER[k][1], b = POWER[k + 1][0], pb = POWER[k + 1][1];
        if (value <= b) return pa + (pb - pa) * (value - a) / (b - a);
    }
    const double a = POWER[POWERS - 2][0], pa = POWER[POWERS - 2][1], b = POWER[POWERS - 1][0], pb = POWER[POWERS - 1][1];
    return pa + (pb - pa) * (value - a) / (b - a);
}

Mat3 rotation(int axis, double turns)
{
    const double c = std::cos(turns * 2 * PI), s = std::sin(turns * 2 * PI);
    if (axis == 0) return {{{1, 0, 0}, {0, c, -s}, {0, s, c}}};
    if (axis == 1) return {{{c, 0, s}, {0, 1, 0}, {-s, 0, c}}};
    return {{{c, -s, 0}, {s, c, 0}, {0, 0, 1}}};
}

Mat3 mul3(const Mat3 &a, const Mat3 &b)
{
    Mat3 out;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) out[i][j] = sum3(a[i][0] * b[0][j], a[i][1] * b[1][j], a[i][2] * b[2][j]);
    return out;
}

Mat3 quaternion(double x, double y, double z, double w)
{
    return {{{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
             {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
             {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}}};
}

struct Pose {
    std::vector<std::pair<Mat3, Vec3>> joints;
};

Pose bind_pose(const std::vector<Bytes> &joints)
{
    const size_t n = joints.size();
    std::vector<std::pair<Mat3, Vec3>> out(n);
    std::vector<int> state(n, 0);   /* 0 not yet, 1 in progress, 2 done */
    const Mat3 identity = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    std::function<const std::pair<Mat3, Vec3> &(size_t)> world = [&](size_t i) -> const std::pair<Mat3, Vec3> & {
        if (state[i]) return out[i];
        const Bytes &r = joints[i];
        Vec3 t = {f32(r, 0x10), f32(r, 0x14), f32(r, 0x18)};
        Mat3 rot = mul3(quaternion(f32(r, 0), f32(r, 4), f32(r, 8), f32(r, 12)),
                        mul3(mul3(rotation(2, f32(r, 0x28)), rotation(1, f32(r, 0x24))), rotation(0, f32(r, 0x20))));
        bool finite = true;
        for (const auto &row : rot)
            for (double v : row) finite = finite && std::isfinite(v) && std::fabs(v) < 1e3;
        for (double v : t) finite = finite && std::isfinite(v) && std::fabs(v) < 1e3;
        if (!finite) {
            rot = identity;
            t = {0.0, 0.0, 0.0};
        }
        const uint32_t parent = r.at(0x3d);
        out[i] = {rot, t};
        state[i] = 1;
        if (!(parent == 0xff || parent >= n || parent == i)) {
            const auto [prot, pt] = world(parent);
            Vec3 p;
            for (int k = 0; k < 3; ++k) p[k] = pt[k] + sum3(prot[k][0] * t[0], prot[k][1] * t[1], prot[k][2] * t[2]);
            out[i] = {mul3(prot, rot), p};
        }
        state[i] = 2;
        return out[i];
    };
    Pose pose;
    for (size_t i = 0; i < n; ++i) pose.joints.push_back(world(i));
    return pose;
}

std::pair<Vec3, Vec3> skinned_point(const std::vector<Influence> &skin, const Pose &pose)
{
    Vec3 p{0, 0, 0}, nn{0, 0, 0};
    static const std::pair<Mat3, Vec3> none = {{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}}, {0, 0, 0}};
    for (const Influence &inf : skin) {
        const auto &[rot, t] = inf.bone < pose.joints.size() ? pose.joints[inf.bone] : none;
        for (int k = 0; k < 3; ++k) {
            p[k] += sum3(rot[k][0] * inf.position[0], rot[k][1] * inf.position[1], rot[k][2] * inf.position[2]) +
                    t[k] * inf.weight;
            nn[k] += sum3(rot[k][0] * inf.normal[0], rot[k][1] * inf.normal[1], rot[k][2] * inf.normal[2]);
        }
    }
    return {p, nn};
}

int facing(const Strip &strip, const Pose &pose)
{
    std::vector<std::pair<Vec3, Vec3>> points;
    for (const Vertex &v : strip)
        points.push_back(v.skin.empty() ? std::make_pair(v.position, v.normal) : skinned_point(v.skin, pose));
    double score = 0.0;
    for (size_t i = 0; i + 2 < strip.size(); ++i) {
        const auto tri = triangle(i);
        const auto &[a, na] = points[tri[0]];
        const auto &[b, nb] = points[tri[1]];
        const auto &[c, nc] = points[tri[2]];
        Vec3 u, w, face, normal;
        for (int k = 0; k < 3; ++k) {
            u[k] = b[k] - a[k];
            w[k] = c[k] - a[k];
        }
        face = {u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]};
        for (int k = 0; k < 3; ++k) normal[k] = na[k] + nb[k] + nc[k];
        score += sum3(face[0] * normal[0], face[1] * normal[1], face[2] * normal[2]);
    }
    return score >= 0 ? 1 : -1;
}

std::vector<uint32_t> join(const std::vector<std::pair<int, std::vector<uint32_t>>> &strips)
{
    std::vector<uint32_t> out;
    for (const auto &[face, strip] : strips) {
        if (!out.empty()) {
            const uint32_t last = out.back();
            out.push_back(last);
            out.push_back(strip[0]);
        }
        if ((out.size() % 2 == 1) != (face < 0)) out.push_back(strip[0]);
        out.insert(out.end(), strip.begin(), strip.end());
    }
    return out;
}

struct Image {
    uint32_t width, height;
    std::vector<Texel> rows;
    bool tested;
};

Image image_at(const Bytes &data, size_t at, Ps2Bank &bank)
{
    const Ps2Texture texture = bank.texture_at(at);
    const auto rows = texture.rows();
    const uint32_t sw = texture.stored_width, sh = texture.stored_height, rw = texture.width, rh = texture.height;
    Image out{sw, sh, {}, texture.alpha_tested};
    out.rows.reserve(size_t(sw) * sh);
    for (uint32_t y = 0; y < sh; ++y)
        for (uint32_t x = 0; x < sw; ++x)
            out.rows.push_back(rows[size_t(std::min(rh - 1, y * rh / sh)) * rw + std::min(rw - 1, x * rw / sw)]);
    return out;
}

Bytes texture_bank(const std::vector<Image> &images)
{
    const uint32_t count = uint32_t(images.size());
    const size_t table = 0x14 + 0x24 * size_t(count);
    const size_t data_at = align(table, 0x80);
    Bytes out = {'V', 'X', 'T', '.', 2, 4, 2, 0};
    add32(out, count);
    add32(out, 0x14);
    add32(out, uint32_t(table));
    add32(out, 0);
    Bytes entries, data;
    for (const Image &image : images) {
        uint32_t format;
        const Bytes pixels = dxt_image(image.rows, image.width, image.height, format);
        const uint32_t size = image.height << 16 | image.width;
        for (uint32_t w : {0x241bu | (image.tested ? 0x100u : 0u), 0u, size, uint32_t(data_at + data.size()), format,
                           size, 1u, 0u, 0u})
            add32(entries, w);
        data.insert(data.end(), pixels.begin(), pixels.end());
        pad(data, 0x80);
    }
    out.insert(out.end(), entries.begin(), entries.end());
    out.resize(table);
    out.resize(data_at);
    out.insert(out.end(), data.begin(), data.end());
    return out;
}

struct Out {
    Bytes data;
    size_t align_to(size_t n)
    {
        while (data.size() % n) data.push_back(0);
        return data.size();
    }
    size_t put(const Bytes &raw, size_t alignment = 4)
    {
        const size_t at = align_to(alignment);
        data.insert(data.end(), raw.begin(), raw.end());
        return at;
    }
    void u32(size_t at, uint32_t value) { put32(data, at, value); }
};

bool textured(const Bytes &data, const Section *section)
{
    if (!section || !section->has_texture) return false;
    const auto regs = gs_registers(data, section->texture);
    return regs.count(6) || regs.count(7);
}

} // namespace

bool is_ps2_model(const Bytes &model) { return model.size() > 0x2c && model[0] == 8 && model[1] == 0x0c; }

Bytes convert_ps2_model(const Bytes &ps2)
{
    if (!is_ps2_model(ps2)) throw Error("not a PS2 model");
    std::vector<Bytes> joints;
    {
        const uint32_t count = le16(ps2, 0x0a), at = le32(ps2, 0x10);
        for (uint32_t i = 0; i < count; ++i) joints.push_back(slice(ps2, at + 0x40 * size_t(i), 0x40));
    }
    const Pose pose = bind_pose(joints);
    Ps2Bank bank(ps2, le32(ps2, 0x14));

    struct Mesh {
        uint32_t group, node, material;
        std::vector<Strip> strips;
        bool skinned;
    };
    struct Material {
        Section section;
        bool has_env;
        Section env;
        uint32_t group;
    };
    std::vector<Mesh> meshes;
    std::vector<Material> materials;
    using Key = std::tuple<uint32_t, std::vector<double>, int64_t, int64_t, uint32_t>;
    std::map<Key, uint32_t> material_of;
    std::map<uint32_t, uint32_t> textures_of;
    std::vector<Image> images;
    auto texture_index = [&](uint32_t at) {
        const auto found = textures_of.find(at);
        if (found != textures_of.end()) return found->second;
        textures_of[at] = uint32_t(images.size());
        images.push_back(image_at(ps2, at, bank));
        return uint32_t(images.size() - 1);
    };

    std::vector<int> nodes = {-1};
    for (const Record &record : mesh_records(ps2)) {
        uint32_t node = 0;
        if (!record.skinned) {
            node = uint32_t(nodes.size());
            nodes.push_back(int(record.palette[0]));
        }
        for (const auto &[group, block_at] : record.passes) {
            std::vector<Section> sections = block(ps2, block_at);
            for (size_t i = 0; i < sections.size(); ++i) {
                Section &section = sections[i];
                if (section.kind == 9) continue;
                const Section *env = i + 1 < sections.size() && sections[i + 1].kind == 9 ? &sections[i + 1] : nullptr;
                section.pass = group;
                const Key key{section.kind, section.colours, section.has_texture ? int64_t(section.texture) : -1,
                              env && env->has_texture ? int64_t(env->texture) : -1, section.pass};
                if (!material_of.count(key)) {
                    material_of[key] = uint32_t(materials.size());
                    materials.push_back({section, env != nullptr, env ? *env : Section(), group});
                }
                meshes.push_back({group, node, material_of[key], strips(ps2, record, section), record.skinned});
            }
        }
    }
    std::stable_sort(meshes.begin(), meshes.end(), [](const Mesh &a, const Mesh &b) { return a.group < b.group; });
    uint16_t groups[3] = {0, 0, 0};
    bool skinned_any = false;
    for (const Mesh &m : meshes) {
        if (m.group < 3) ++groups[m.group];
        skinned_any = skinned_any || m.skinned;
    }

    Out out;
    {
        Bytes header = {'V', 'M', 'X', '.', 4, 0x10, 13, 0, 0, 1};
        for (uint32_t v : {uint32_t(nodes.size()), uint32_t(groups[0]), uint32_t(groups[1]), uint32_t(groups[2]),
                           uint32_t(joints.size()), uint32_t(materials.size()), uint32_t(skinned_any ? 1 : 0)})
            add16(header, uint16_t(v));
        header.resize(0x4c);
        out.put(header);
    }
    std::vector<size_t> records;
    for (size_t k = 0; k < meshes.size(); ++k) records.push_back(out.put(Bytes(0x28)));
    const size_t fields[3] = {0x2c, 0x30, 0x34};
    for (uint32_t g = 0; g < 3; ++g) {
        size_t first = out.data.size();
        for (size_t k = 0; k < meshes.size(); ++k)
            if (meshes[k].group == g) {
                first = records[k];
                break;
            }
        out.u32(fields[g], uint32_t(first));
    }

    Bytes stages;
    std::vector<std::vector<size_t>> stage_at;
    auto stage_record = [&](uint16_t kind) {
        add16(stages, kind);
        add16(stages, 0x24);
        addf(stages, 1.0f);
        addf(stages, 1.0f);
        stages.resize(stages.size() + 0x18, 0);
    };
    for (const Material &m : materials) {
        std::vector<size_t> own;
        if (textured(ps2, &m.section)) {
            own.push_back(stages.size());
            stage_record(1);
        }
        if (m.has_env && textured(ps2, &m.env)) {
            own.push_back(stages.size());
            stage_record(5);
        }
        stage_at.push_back(own);
    }
    add32(stages, 0xffffffffu);
    const size_t stage_x = out.put(stages);
    out.u32(0x20, uint32_t(stage_x));

    const size_t skin_x = skinned_any ? out.put(Bytes(0x1c)) : 0;
    const size_t work_x = out.put(Bytes(8));
    out.u32(0x28, uint32_t(work_x));
    out.u32(0x38, uint32_t(skin_x ? skin_x : out.data.size()));

    out.align_to(0x10);
    const size_t node_x = out.data.size();
    for (int joint : nodes) {
        Bytes node(16, 0);
        if (joint >= 0) {
            node[0] = 2;
            node[1] = uint8_t(joint);
        }
        for (int i = 0; i < 16; ++i) addf(node, i % 5 == 0 ? 1.0f : 0.0f);
        node.resize(0x190, 0);
        out.data.insert(out.data.end(), node.begin(), node.end());
    }
    out.u32(0x24, uint32_t(node_x));

    const size_t material_x = out.data.size();
    std::vector<std::vector<uint32_t>> texture_slots;
    for (size_t m = 0; m < materials.size(); ++m) {
        const Material &mat = materials[m];
        std::vector<double> c = mat.section.colours;
        c.resize(c.size() + 16, 0.0);
        const bool lit = mat.section.kind == 7;
        const bool env = mat.has_env && textured(ps2, &mat.env);
        const uint32_t flags = (env ? 32u : 0u) | (mat.group ? 1u : 0u);
        std::vector<uint32_t> slots;
        if (textured(ps2, &mat.section)) slots.push_back(texture_index(mat.section.texture));
        if (env) slots.push_back(texture_index(mat.env.texture));
        texture_slots.push_back(slots);
        double ambient[4], diffuse[4], specular[4];
        if (mat.section.kind == 1) {
            for (int i = 0; i < 4; ++i) {
                ambient[i] = 0.0;
                diffuse[i] = c[i];
                specular[i] = 0.0;
            }
        } else {
            for (int i = 0; i < 3; ++i) ambient[i] = c[i];
            ambient[3] = 0.0;
            for (int i = 0; i < 4; ++i) diffuse[i] = c[4 + i];
            if (lit) {
                for (int i = 0; i < 3; ++i) specular[i] = c[8 + i];
                specular[3] = specular_power(c[14]);
            } else {
                for (int i = 0; i < 4; ++i) specular[i] = 0.0;
            }
        }
        Bytes record;
        add32(record, lit ? 2 : 1);
        add32(record, flags);
        for (int i = 0; i < 3; ++i) add32(record, 0);
        for (size_t i = 0; i < 3; ++i) add32(record, i < stage_at[m].size() ? uint32_t(stage_x + stage_at[m][i]) : 0);
        for (double v : ambient) addf(record, float(v));
        for (double v : diffuse) addf(record, float(v));
        for (double v : specular) addf(record, float(v));
        out.data.insert(out.data.end(), record.begin(), record.end());
    }
    out.u32(0x1c, uint32_t(material_x));

    /* the shared skinned stream */
    using SkinKey = std::tuple<std::vector<Influence>, uint32_t, std::array<double, 2>>;
    std::map<SkinKey, uint32_t> keyed;
    std::vector<SkinKey> order;
    for (const Mesh &m : meshes)
        if (m.skinned)
            for (const Strip &s : m.strips)
                for (const Vertex &v : s) {
                    SkinKey key{v.skin, v.colour, v.uv};
                    if (keyed.emplace(key, 0).second) order.push_back(std::move(key));
                }
    std::stable_sort(order.begin(), order.end(), [](const SkinKey &a, const SkinKey &b) {
        const size_t la = std::get<0>(a).size(), lb = std::get<0>(b).size();
        return std::make_pair(std::min<size_t>(la, 4), la) < std::make_pair(std::min<size_t>(lb, 4), lb);
    });
    for (size_t n = 0; n < order.size(); ++n) keyed[order[n]] = uint32_t(n);
    size_t colour_x = 0, stream_x = 0, stream2_x = 0;
    if (!order.empty()) {
        uint32_t counts[4] = {0, 0, 0, 0};
        for (const SkinKey &k : order) ++counts[std::min<size_t>(std::get<0>(k).size(), 4) - 1];
        Bytes colours;
        for (const SkinKey &k : order) {
            add32(colours, std::get<1>(k));
            addf(colours, float(std::get<2>(k)[0]));
            addf(colours, float(std::get<2>(k)[1]));
        }
        colour_x = out.put(colours, 0x10);
        Bytes stream;
        for (const SkinKey &k : order) {
            const auto [p, n] = skinned_point(std::get<0>(k), pose);
            double length = std::sqrt(sum3(n[0] * n[0], n[1] * n[1], n[2] * n[2]));
            if (length == 0.0) length = 1.0;
            for (double v : p) addf(stream, float(v));
            addf(stream, 1.0f);
            for (double v : n) addf(stream, float(v / length));
            addf(stream, 1.0f);
        }
        stream.resize(stream.size() + 4 * 32, 0);
        stream_x = out.put(stream, 0x10);
        stream2_x = out.put(stream, 0x10);
        Bytes influences;
        for (size_t v = 0; v < order.size(); ++v) {
            const auto &skin = std::get<0>(order[v]);
            for (size_t e = 0; e < skin.size(); ++e) {
                const Influence &inf = skin[e];
                uint32_t bone = inf.bone;
                if (e == skin.size() - 1 && skin.size() >= 4) {
                    const size_t following = v + 1 < order.size() ? std::get<0>(order[v + 1]).size() : skin.size();
                    bone |= uint32_t(following - skin.size()) << 8;
                }
                for (double x : inf.position) addf(influences, float(x));
                addf(influences, float(inf.weight));
                for (double x : inf.normal) addf(influences, float(x));
                add32(influences, bone);
            }
        }
        for (int i = 0; i < 16; ++i) influences.push_back(0xff);
        influences.resize(influences.size() + 16 + 3 * 4 * 32, 0);
        const size_t influences_x = out.put(influences, 0x10);
        for (int i = 0; i < 4; ++i) put32(out.data, skin_x + 4 * size_t(i), counts[i]);
        put32(out.data, skin_x + 16, uint32_t(influences_x));
        put32(out.data, skin_x + 20, uint32_t(stream_x));
        put32(out.data, skin_x + 24, uint32_t(stream2_x));
    }

    /* every mesh's vertices and indices */
    for (size_t k = 0; k < meshes.size(); ++k) {
        const Mesh &m = meshes[k];
        const uint32_t kind = (m.skinned ? 4u : 0u) | (m.group == 2 ? 0x10000u : 0u);
        std::vector<std::pair<int, std::vector<uint32_t>>> list;
        uint32_t tail[5] = {0, 0, 0, 0, 0};
        if (m.skinned) {
            for (const Strip &s : m.strips) {
                std::vector<uint32_t> ids;
                for (const Vertex &v : s) ids.push_back(keyed.at(SkinKey{v.skin, v.colour, v.uv}));
                list.emplace_back(facing(s, pose), ids);
            }
            tail[0] = uint32_t(colour_x);
            tail[1] = uint32_t(stream_x);
            tail[2] = uint32_t(stream2_x);
        } else {
            using RigidKey = std::tuple<Vec3, Vec3, uint32_t, std::array<double, 2>>;
            std::map<RigidKey, uint32_t> local;
            Bytes buffer;
            for (const Strip &s : m.strips) {
                std::vector<uint32_t> ids;
                for (const Vertex &v : s) {
                    const RigidKey key{v.position, v.normal, v.colour, v.uv};
                    auto found = local.find(key);
                    if (found == local.end()) {
                        found = local.emplace(key, uint32_t(local.size())).first;
                        for (double x : v.position) addf(buffer, float(x));
                        for (double x : v.normal) addf(buffer, float(x));
                        add32(buffer, v.colour);
                        addf(buffer, float(v.uv[0]));
                        addf(buffer, float(v.uv[1]));
                        add32(buffer, 0);
                    }
                    ids.push_back(found->second);
                }
                list.emplace_back(facing(s, pose), ids);
            }
            const size_t buffer_x = out.put(buffer, 0x10);
            std::vector<Vec3> points;
            for (size_t i = 0; i < local.size(); ++i)
                points.push_back({f32(buffer, 40 * i), f32(buffer, 40 * i + 4), f32(buffer, 40 * i + 8)});
            if (points.empty()) points.push_back({0.0, 0.0, 0.0});
            Vec3 centre;
            for (int c = 0; c < 3; ++c) {
                double sum = 0;
                for (const Vec3 &q : points) sum += q[c];
                centre[c] = sum / double(points.size());
            }
            double radius = 0;
            bool first = true;
            for (const Vec3 &q : points) {
                const double r = std::sqrt(sum3((q[0] - centre[0]) * (q[0] - centre[0]), (q[1] - centre[1]) * (q[1] - centre[1]),
                                                (q[2] - centre[2]) * (q[2] - centre[2])));
                if (first || r > radius) radius = r;
                first = false;
            }
            Bytes bounds;
            for (double v : centre) addf(bounds, float(v));
            addf(bounds, float(radius));
            const size_t bounds_x = out.put(bounds, 0x10);
            tail[0] = uint32_t(buffer_x);
            tail[4] = uint32_t(bounds_x);
        }
        std::vector<uint32_t> sequence;
        if (m.group == 2) {   /* a triangle list */
            for (const auto &[face, ids] : list)
                for (size_t i = 0; i + 2 < ids.size(); ++i) {
                    const auto t = triangle(i);
                    if (face > 0) sequence.insert(sequence.end(), {ids[t[0]], ids[t[1]], ids[t[2]]});
                    else sequence.insert(sequence.end(), {ids[t[1]], ids[t[0]], ids[t[2]]});
                }
        } else {
            sequence = join(list);
        }
        Bytes indices;
        for (uint32_t i : sequence) add16(indices, uint16_t(i));
        const size_t indices_x = out.put(indices, 0x10);
        const uint32_t words[10] = {kind, uint32_t(sequence.size()), uint32_t(node_x + 0x190 * size_t(m.node)),
                                    uint32_t(material_x + 0x50 * size_t(m.material)), uint32_t(indices_x),
                                    tail[0], tail[1], tail[2], tail[3], tail[4]};
        for (int i = 0; i < 10; ++i) out.u32(records[k] + 4 * size_t(i), words[i]);
    }

    /* joints, the textures, the stamp and the names */
    out.align_to(0x10);
    const size_t joint_x = out.data.size();
    const uint32_t stamp_at = le32(ps2, 0x24), names_at = stamp_at + 0x28;
    for (const Bytes &j : joints) out.data.insert(out.data.end(), j.begin(), j.end());
    out.u32(0x40, uint32_t(joint_x));
    const size_t bank_x = out.put(texture_bank(images), 0x400);
    out.u32(0x18, uint32_t(bank_x));
    for (size_t m = 0; m < texture_slots.size(); ++m)
        for (size_t s = 0; s < texture_slots[m].size(); ++s)
            out.u32(material_x + 0x50 * m + 8 + 4 * s, uint32_t(bank_x + 0x14 + 0x24 * size_t(texture_slots[m][s])));
    const size_t stamp_x = out.put(slice(ps2, stamp_at, 0x28), 0x10);
    out.u32(0x48, uint32_t(stamp_x));
    const size_t names_x = out.put(tail(ps2, names_at), 4);
    out.u32(0x44, uint32_t(names_x));
    for (size_t i = 0; i < joints.size(); ++i) {
        const uint32_t p = le32(joints[i], 0x2c);
        out.u32(joint_x + 0x40 * i + 0x2c, p ? uint32_t(names_x + (p - names_at)) : 0);
    }
    out.u32(work_x + 4, uint32_t(material_x));
    out.align_to(0x80);
    return out.data;
}


/* ---- Soulcalibur III's stage models (version 09.0e): the port of sc3stage.py, stage2vmx.py and raster.py ----
   Every draw item's geometry goes through its scene-graph matrix into world space and hangs on one root node, as
   SC2's Xbox stages hang their static pieces; one mesh a section. Material rule (from SC2's PS2 stage 20 against its
   Xbox stage 14): word 0 0x10000000, 0x08000000 when opaque (z write), 0x20000000 when unlit, low byte 1 when lit;
   word 1 1 blended, 2 additive; lit: ambient 0, diffuse 1; unlit: ambient 1, diffuse 0 (alpha 1); one stage record a
   texture. A section's flags (tag 1): low 3 bits 0 unlit, 1 lit, 3 an environment overlay, 5 additive. */

namespace {

using Mat4 = std::array<double, 16>;

/* Python's sum() of floats (3.12 on, as the converter scripts ran): from 0, with Neumaier's compensation added at
   the end */
struct PySum {
    double f = 0.0, c = 0.0;
    void add(double x)
    {
        const double t = f + x;
        c += std::fabs(f) >= std::fabs(x) ? (f - t) + x : (x - t) + f;
        f = t;
    }
    double result() const { return c != 0.0 && std::isfinite(c) ? f + c : f; }
};

/* Python's hash of a tuple of two small non-negative ints (its xxHash-based tuple hash, 64-bit) */
uint64_t py_hash_pair(uint64_t a, uint64_t b)
{
    const uint64_t p1 = 11400714785074694791ull, p2 = 14029467366897019727ull, p5 = 2870177450012600261ull;
    uint64_t acc = p5;
    for (uint64_t lane : {a, b}) {
        acc += lane * p2;
        acc = (acc << 31) | (acc >> 33);
        acc *= p1;
    }
    acc += 2 ^ (p5 ^ 3527539ull);
    return acc == ~0ull ? 1546275796ull : acc;
}

/* The order Python's set() of these pairs (given in first-seen order) iterates them: its table's slot order, the
   slots placed as CPython's set_add_entry and set_table_resize place them. Python's max(set(...), key=...) keeps the
   first of equal keys in that order. */
std::vector<std::pair<uint32_t, uint32_t>> py_set_order(const std::vector<std::pair<uint32_t, uint32_t>> &items)
{
    using Item = std::pair<uint32_t, uint32_t>;
    constexpr size_t LINEAR_PROBES = 9, PERTURB_SHIFT = 5;
    std::vector<int64_t> table(8, -1);   /* an item's index, or -1 */
    size_t fill = 0;
    auto place = [&](std::vector<int64_t> &t, size_t index) {
        const size_t mask = t.size() - 1;
        const uint64_t hash = py_hash_pair(items[index].first, items[index].second);
        size_t i = size_t(hash) & mask;
        uint64_t perturb = hash;
        for (;;) {
            const size_t probes = i + LINEAR_PROBES <= mask ? LINEAR_PROBES : 0;
            for (size_t j = 0; j <= probes; ++j)
                if (t[i + j] < 0) {
                    t[i + j] = int64_t(index);
                    return;
                }
            perturb >>= PERTURB_SHIFT;
            i = (i * 5 + 1 + size_t(perturb)) & mask;
        }
    };
    for (size_t k = 0; k < items.size(); ++k) {
        place(table, k);
        ++fill;
        const size_t mask = table.size() - 1;
        if (fill * 5 < mask * 3) continue;
        size_t size = 8;
        const size_t want = fill > 50000 ? fill * 2 : fill * 4;
        while (size <= want) size <<= 1;
        std::vector<int64_t> bigger(size, -1);
        for (int64_t at : table)
            if (at >= 0) place(bigger, size_t(at));
        table.swap(bigger);
    }
    std::vector<Item> out;
    for (int64_t at : table)
        if (at >= 0) out.push_back(items[size_t(at)]);
    return out;
}

double py_sum3(double a, double b, double c)
{
    PySum s;
    s.add(a);
    s.add(b);
    s.add(c);
    return s.result();
}

/* A section's texture animation (tag 8), as SC2's stage record of the same kind takes it: 2 a scroll (u, v a second),
   3 a flipbook (columns, rows, first frame, frames, frames a second; the arg's low byte 1, its high byte the columns,
   then the rows, then three floats), 4 a wave (three floats, SC2's +8, +0x18, +0x1c). SC3's scroll and wave have
   three zero words before their floats (arg 0: 2 floats, arg 2: 3). */
struct Sc3Anim {
    uint32_t kind = 0;   /* 0 none */
    uint32_t columns = 0, rows = 0;
    std::array<float, 3> f{};
    auto tie() const { return std::make_tuple(kind, columns, rows, f); }
};

struct Sc3Section {
    std::vector<std::pair<uint32_t, uint32_t>> packets;
    bool has_texture = false;
    uint32_t texture = 0;
    double fu = 0, fv = 0;
    bool has_flags = false;
    uint32_t flags = 0;
    Sc3Anim anim;
};

std::vector<Sc3Section> sc3_block(const Bytes &d, size_t at)
{
    std::vector<Sc3Section> out;
    for (;;) {
        need(d, at, 4);
        const uint8_t tag = d[at], size = d[at + 1];
        const uint32_t arg = le16(d, at + 2);
        if (tag == 0) return out;
        if (tag == 4 || out.empty()) out.emplace_back();
        Sc3Section &cur = out.back();
        switch (tag) {
        case 4: case 6: case 7: case 9: case 10: case 11: case 12: case 13: case 14: break;
        case 8:
            if ((arg & 0xff) == 1 && size >= 20) {
                cur.anim.kind = 3;
                cur.anim.columns = arg >> 8;
                cur.anim.rows = le32(d, at + 4);
                cur.anim.f = {float(f32(d, at + 8)), float(f32(d, at + 12)), float(f32(d, at + 16))};
            } else if (arg == 0 && size >= 24) {
                cur.anim.kind = 2;
                cur.anim.f = {float(f32(d, at + 16)), float(f32(d, at + 20)), 0.f};
            } else if (arg == 2 && size >= 28) {
                cur.anim.kind = 4;
                cur.anim.f = {float(f32(d, at + 16)), float(f32(d, at + 20)), float(f32(d, at + 24))};
            }
            break;
        case 3:
            cur.has_texture = true;
            cur.texture = le32(d, at + 4);
            cur.fu = f32(d, at + 12);
            cur.fv = f32(d, at + 16);
            break;
        case 1: cur.has_flags = true; cur.flags = arg; break;
        case 2: cur.packets.emplace_back(le32(d, at + size - 4), arg); break;
        case 5: {
            const auto refs = dma_refs(d, le32(d, at + 4));
            cur.packets.insert(cur.packets.end(), refs.begin(), refs.end());
            break;
        }
        default: throw Error("Soulcalibur III stage model: tag " + std::to_string(tag));
        }
        if (size == 0) throw Error("Soulcalibur III stage model: an empty command");
        at += size;
    }
}

std::vector<Strip> sc3_strips(const Bytes &d, const Sc3Section &section)
{
    static const std::vector<uint32_t> palette = [] {
        std::vector<uint32_t> p(256);
        for (uint32_t i = 0; i < 256; ++i) p[i] = i;
        return p;
    }();
    std::vector<Strip> out;
    for (const auto &[addr, qwc] : section.packets) {
        Strip cur;
        bool prev = true;
        for (auto &[v, restart] : packet_vertices(d, addr, qwc, palette)) {
            if (restart && !prev) {
                out.push_back(std::move(cur));
                cur.clear();
            }
            cur.push_back(std::move(v));
            prev = restart != 0;
        }
        out.push_back(std::move(cur));
    }
    std::vector<Strip> kept;
    for (Strip &s : out)
        if (s.size() >= 3) kept.push_back(std::move(s));
    return kept;
}

struct Sc3Item {
    uint32_t block;
    bool has_matrix;
    Mat4 matrix;
};

/* Draw items: (block, row-major matrix or none). The nodes are a chain of (1, next) records holding (3, local),
   (0xa, parent), (6, world) among others; the draw items (1, next), (4, node), (6, world slot) ... (0xb, block), found by
   scanning every word, as the lists hold other records between them. */
std::vector<Sc3Item> sc3_scene(const Bytes &d)
{
    const uint32_t nodes_at = le32(d, 0x2c), items_at = le32(d, 0x30);
    std::vector<std::pair<uint32_t, std::vector<std::pair<uint32_t, uint32_t>>>> nodes;   /* in chain order */
    std::map<uint32_t, size_t> node_index;
    auto first_of = [](const std::vector<std::pair<uint32_t, uint32_t>> &kv, uint32_t code, uint32_t &value) {
        for (const auto &[c, v] : kv)
            if (c == code) {
                value = v;
                return true;
            }
        return false;
    };
    {
        uint32_t b = nodes_at;
        while (b < nodes_at + 0x40 && le32(d, b) != 1) b += 4;
        uint32_t a = b;
        while (a && !node_index.count(a) && size_t(a) + 8 < d.size()) {
            std::vector<std::pair<uint32_t, uint32_t>> kv;
            size_t q = size_t(a) + 8;
            while (le32(d, q) != 1 && q + 8 < d.size() && le32(d, q) < 0x10000) {
                uint32_t unused;
                if (!first_of(kv, le32(d, q), unused)) kv.emplace_back(le32(d, q), le32(d, q + 4));
                q += 8;
            }
            node_index[a] = nodes.size();
            nodes.emplace_back(a, std::move(kv));
            a = le32(d, size_t(a) + 4);
        }
    }
    auto matrix_at = [&](uint32_t m) {
        Mat4 out{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        if (m)
            for (int i = 0; i < 16; ++i) out[i] = f32(d, size_t(m) + 4 * size_t(i));
        return out;
    };
    auto mul = [](const Mat4 &a, const Mat4 &b) {
        Mat4 out;
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c) {
                PySum s;
                for (int k = 0; k < 4; ++k) s.add(a[r * 4 + k] * b[k * 4 + c]);
                out[r * 4 + c] = s.result();
            }
        return out;
    };
    /* the last node starting at or before an address */
    auto node_before = [&](uint32_t at, uint32_t &start) {
        bool found = false;
        for (const auto &[s, kv] : nodes)
            if (s <= at && (!found || s > start)) {
                start = s;
                found = true;
            }
        return found;
    };
    std::function<Mat4(uint32_t, int)> world = [&](uint32_t start, int depth) {
        const auto &kv = nodes[node_index.at(start)].second;
        uint32_t local = 0, parent = 0;
        Mat4 m = matrix_at(first_of(kv, 3, local) ? local : 0);
        if (first_of(kv, 0xa, parent) && parent && depth < 32) {
            uint32_t pstart = parent;
            const bool found = node_index.count(parent) ? true : node_before(parent, pstart);
            if (found && pstart != start) m = mul(m, world(pstart, depth + 1));
        }
        return m;
    };
    std::map<uint32_t, uint32_t> self_of;   /* world slot -> node (the last naming it) */
    for (const auto &[start, kv] : nodes) {
        uint32_t w;
        if (first_of(kv, 6, w)) self_of[w] = start;
    }
    std::map<uint32_t, Mat4> world_of;
    for (const auto &[w, start] : self_of) world_of[w] = world(start, 0);

    std::vector<Sc3Item> items;
    for (uint32_t a = items_at; a < nodes_at; a += 4) {
        if (le32(d, a) != 1 || le32(d, size_t(a) + 8) != 4) continue;
        std::map<uint32_t, std::vector<uint32_t>> kv;
        for (size_t q = size_t(a) + 8; q < nodes_at && le32(d, q) != 1 && le32(d, q) < 0x40; q += 8)
            kv[le32(d, q)].push_back(le32(d, q + 4));
        const auto blocks = kv.find(0xb);
        if (blocks == kv.end()) continue;
        for (uint32_t block : blocks->second) {
            Sc3Item item{block, false, {}};
            const auto slot = kv.find(6);
            if (slot != kv.end()) {
                const auto found = world_of.find(slot->second[0]);
                if (found != world_of.end()) {
                    item.has_matrix = true;
                    item.matrix = found->second;
                }
            }
            const auto node = kv.find(4);
            if (!item.has_matrix && node != kv.end()) {
                uint32_t start = 0;
                if (node_before(node->second[0], start) && node->second[0] - start < 0x100) {
                    item.has_matrix = true;
                    item.matrix = world(start, 0);
                }
            }
            items.push_back(item);
        }
    }
    return items;
}

Vec3 mul_point(const Mat4 &m, const Vec3 &p)
{
    return {p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12], p[0] * m[1] + p[1] * m[5] + p[2] * m[9] + m[13],
            p[0] * m[2] + p[1] * m[6] + p[2] * m[10] + m[14]};
}

Vec3 mul_normal(const Mat4 &m, const Vec3 &n)
{
    const Vec3 r = {n[0] * m[0] + n[1] * m[4] + n[2] * m[8], n[0] * m[1] + n[1] * m[5] + n[2] * m[9],
                    n[0] * m[2] + n[1] * m[6] + n[2] * m[10]};
    const double l = std::sqrt(py_sum3(r[0] * r[0], r[1] * r[1], r[2] * r[2]));
    return l != 0.0 ? Vec3{r[0] / l, r[1] / l, r[2] / l} : r;
}

double length3(const Vec3 &p) { return std::sqrt(py_sum3(p[0] * p[0], p[1] * p[1], p[2] * p[2])); }

/* A position rounded to hundredths, as Python's round(x, 2) (correctly rounded from the exact value): the key the
   environment overlays are matched to their base sections by. */
std::string point_key(const Vec3 &p)
{
    std::string out;
    for (double c : p) {
        char text[64];
        std::snprintf(text, sizeof text, "%.2f,", c);
        out += std::strcmp(text, "-0.00,") == 0 ? "0.00," : text;
    }
    return out;
}

struct Sc3Env {
    uint32_t texture, strength;
    auto tie() const { return std::tie(texture, strength); }
    bool operator<(const Sc3Env &o) const { return tie() < o.tie(); }
    bool operator==(const Sc3Env &o) const { return tie() == o.tie(); }
};

struct Sc3Key {
    bool has_texture;
    uint32_t texture;
    bool lit, blended, additive;
    uint32_t clamp;
    bool tested, has_env;
    Sc3Env env;
    Sc3Anim anim;
    std::array<float, 2> frame{1.f, 1.f};   /* a flipbook's frame of its sheet (its UVs are the whole sheet's) */
    auto tie() const
    {
        return std::make_tuple(has_texture, has_texture ? texture : 0u, lit, blended, additive, clamp, tested, has_env,
                               has_env ? env : Sc3Env{0, 0}, has_texture ? anim.tie() : Sc3Anim{}.tie(), frame);
    }
    bool operator<(const Sc3Key &o) const { return tie() < o.tie(); }
};

struct Sc3Mesh {
    uint32_t group;
    Sc3Key key;
    std::vector<Strip> strips;
};

uint64_t reg_or(const std::map<uint32_t, uint64_t> &regs, uint32_t reg, uint64_t otherwise)
{
    const auto found = regs.find(reg);
    return found == regs.end() ? otherwise : found->second;
}

bool sc3_textured(const Bytes &d, const Sc3Section &s)
{
    if (!s.has_texture || !s.texture) return false;
    const auto regs = gs_registers(d, s.texture);
    return regs.count(6) || regs.count(7);
}

/* A section's tiling: tag 3's two floats over (real size / TEX0 slot size); SC2's Xbox stages keep the same factors
   in their stage records. */
std::array<double, 2> sc3_uv_scale(const Bytes &d, const Sc3Section &s)
{
    if (!s.has_texture) return {1.0, 1.0};
    const auto regs = gs_registers(d, s.texture);
    uint64_t t0 = reg_or(regs, 6, 0);
    if (!t0) t0 = reg_or(regs, 7, 0);
    if (!t0 || s.fu == 0.0 || s.fv == 0.0) return {1.0, 1.0};
    const uint32_t real = le32(d, size_t(s.texture) + 12);
    const uint32_t tw = 1u << ((t0 >> 26) & 15), th = 1u << ((t0 >> 30) & 15);
    const uint32_t rw = (real & 0xffff) ? (real & 0xffff) : tw, rh = (real >> 16) ? (real >> 16) : th;
    return {s.fu * tw / rw, s.fv * th / rh};
}

/* How strongly an overlay adds its environment map, in 16ths: GS ALPHA_1 0x58 adds it times the destination's alpha,
   the base texture's (the PS2's reflection mask); SC2's environment stage adds it whole, so the map is dimmed by the
   base texture's mean alpha instead. 0x48 adds it times its own alpha (whole here). */
uint32_t sc3_env_strength(Ps2Bank3 &bank, uint32_t base, uint32_t blend)
{
    if (blend != 0x58) return 16;
    const auto rows = bank.texture_at(base).rows();
    uint64_t sum = 0;
    for (const auto &p : rows) sum += p[3];
    const uint64_t n = rows.size();
    const uint64_t s = (sum * 16 + 255 * n / 2) / (255 * n);
    return uint32_t(std::max<uint64_t>(1, std::min<uint64_t>(16, s)));
}

std::vector<Sc3Mesh> sc3_sections(const Bytes &d, Ps2Bank3 &bank)
{
    std::vector<Sc3Mesh> out;
    std::map<std::string, std::pair<uint32_t, uint32_t>> overlay;   /* position -> (texture, blend) */
    for (const Sc3Item &item : sc3_scene(d)) {
        for (const Sc3Section &sec : sc3_block(d, item.block)) {
            if (sec.packets.empty()) continue;
            const uint32_t mode = (sec.has_flags ? sec.flags : 0) & 7;
            if (mode == 3) {
                if (sc3_textured(d, sec)) {
                    const uint32_t blend = uint32_t(reg_or(gs_registers(d, sec.texture), 0x42, 0xa) & 0xff);
                    for (const Strip &st : sc3_strips(d, sec))
                        for (const Vertex &v : st)
                            overlay[point_key(item.has_matrix ? mul_point(item.matrix, v.position) : v.position)] = {sec.texture, blend};
                }
                continue;
            }
            Sc3Key key{};
            key.lit = mode == 1;
            key.has_texture = sc3_textured(d, sec);
            key.texture = key.has_texture ? sec.texture : 0;
            const auto regs = sec.has_texture ? gs_registers(d, sec.texture) : std::map<uint32_t, uint64_t>();
            const uint32_t blend = uint32_t(reg_or(regs, 0x42, 0xa) & 0xff);   /* ALPHA_1: 0xa none, 0x44 alpha, 0x48/0x58 additive */
            const uint64_t test = reg_or(regs, 0x47, 0x50000);                   /* TEST_1 */
            key.additive = mode == 5 || blend == 0x48 || blend == 0x58;
            key.blended = key.additive || blend == 0x44 || ((test & 1) && ((test >> 12) & 3) == 3);
            key.clamp = uint32_t(reg_or(regs, 8, 0xf) & 0xf);                    /* CLAMP_1: WMS, WMT (1 clamp) */
            key.tested = (test & 1) && !key.blended;
            auto scale = sc3_uv_scale(d, sec);
            if (key.has_texture && sec.anim.kind) {
                key.anim = sec.anim;
                /* a flipbook's UVs span its sheet, and the tiling is one frame's share: SC2's record takes it */
                if (sec.anim.kind == 3 && sec.anim.columns && sec.anim.rows) {
                    key.frame = {float(scale[0]), float(scale[1])};
                    scale = {1.0, 1.0};
                }
            }
            std::vector<Strip> strips = sc3_strips(d, sec);
            for (Strip &st : strips)
                for (Vertex &v : st) {
                    if (item.has_matrix) {
                        v.position = mul_point(item.matrix, v.position);
                        v.normal = mul_normal(item.matrix, v.normal);
                    }
                    v.uv = {v.uv[0] * scale[0], v.uv[1] * scale[1]};
                }
            out.push_back({key.blended ? 1u : 0u, key, std::move(strips)});
        }
    }
    if (overlay.empty()) return out;
    for (Sc3Mesh &m : out) {
        if (m.group != 0 || !m.key.has_texture) continue;
        size_t points = 0;
        std::vector<std::pair<uint32_t, uint32_t>> hits;
        for (const Strip &st : m.strips)
            for (const Vertex &v : st) {
                ++points;
                const auto found = overlay.find(point_key(v.position));
                if (found != overlay.end()) hits.push_back(found->second);
            }
        if (!points || hits.size() * 2 < points) continue;
        /* the overlay most of its corners share (ties: the first in Python's set order, as the script chose) */
        std::map<std::pair<uint32_t, uint32_t>, size_t> counts;
        std::vector<std::pair<uint32_t, uint32_t>> distinct;
        for (const auto &h : hits)
            if (counts[h]++ == 0) distinct.push_back(h);
        const auto order = py_set_order(distinct);
        std::pair<uint32_t, uint32_t> best = order[0];
        for (const auto &h : order)
            if (counts[h] > counts[best]) best = h;
        m.key.has_env = true;
        m.key.env = {best.first, sc3_env_strength(bank, m.key.texture, best.second)};
    }
    return out;
}

uint32_t pow2_at_least(uint32_t n)
{
    uint32_t p = 1;
    while (p < n) p <<= 1;
    return p;
}

struct Sc3Image {
    uint32_t width, height;
    std::vector<Texel> rows;
    bool tested;
    uint32_t flags;
};

/* a texture at its real size stretched to powers of two, wrapped or clamped as its CLAMP_1 says */
Sc3Image sc3_image(Ps2Bank3 &bank, uint32_t at, bool tested, uint32_t clamp)
{
    const Ps2Texture t = bank.texture_at(at);
    const auto rows = t.rows();
    const uint32_t rw = t.width, rh = t.height, sw = pow2_at_least(rw), sh = pow2_at_least(rh);
    Sc3Image out{sw, sh, {}, tested, 0x2409u | ((clamp & 3) == 1 ? 0x02u : 0u) | (((clamp >> 2) & 3) == 1 ? 0x10u : 0u)};
    out.rows.reserve(size_t(sw) * sh);
    for (uint32_t y = 0; y < sh; ++y)
        for (uint32_t x = 0; x < sw; ++x)
            out.rows.push_back(rows[size_t(std::min(rh - 1, y * rh / sh)) * rw + std::min(rw - 1, x * rw / sw)]);
    return out;
}

int sc3_facing(const Strip &strip)
{
    double score = 0.0;
    bool has = false;
    for (size_t i = 0; i + 2 < strip.size(); ++i) {
        const auto tri = triangle(i);
        const Vertex &a = strip[tri[0]], &b = strip[tri[1]], &c = strip[tri[2]];
        Vec3 u, w, f, n;
        for (int k = 0; k < 3; ++k) {
            u[k] = b.position[k] - a.position[k];
            w[k] = c.position[k] - a.position[k];
        }
        f = {u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]};
        for (int k = 0; k < 3; ++k) n[k] = a.normal[k] + b.normal[k] + c.normal[k];
        if (n[0] != 0.0 || n[1] != 0.0 || n[2] != 0.0) has = true;
        score += py_sum3(f[0] * n[0], f[1] * n[1], f[2] * n[2]);
    }
    if (!has) return 0;
    return score >= 0 ? 1 : -1;
}

Bytes sc3_texture_bank(const std::vector<Sc3Image> &images)
{
    const uint32_t count = uint32_t(images.size());
    const size_t table = 0x14 + 0x24 * size_t(count), data_at = align(table, 0x80);
    Bytes out = {'V', 'X', 'T', '.', 2, 4, 2, 0};
    for (uint32_t v : {count, 0x14u, uint32_t(table), 0u}) add32(out, v);
    Bytes entries, data;
    for (const Sc3Image &image : images) {
        uint32_t format;
        const Bytes pixels = dxt_image(image.rows, image.width, image.height, format);
        const uint32_t size = image.height << 16 | image.width;
        for (uint32_t w : {image.flags | (image.tested ? 0x100u : 0u), 0u, size, uint32_t(data_at + data.size()), format,
                           size, 1u, 0u, 0u})
            add32(entries, w);
        data.insert(data.end(), pixels.begin(), pixels.end());
        pad(data, 0x80);
    }
    out.insert(out.end(), entries.begin(), entries.end());
    out.resize(table);
    out.resize(data_at);
    out.insert(out.end(), data.begin(), data.end());
    return out;
}

constexpr double SC3_NEAR = 500.0, SC3_FAR = 900.0;   /* SC2's stages end within ~900 (its far plane); SC3's sky reaches ~3900 */

} // namespace

Bytes convert_sc3_stage(const Bytes &d)
{
    Ps2Bank3 bank(d, le32(d, 0x24));
    std::vector<Sc3Mesh> secs = sc3_sections(d, bank);
    std::stable_sort(secs.begin(), secs.end(), [](const Sc3Mesh &a, const Sc3Mesh &b) { return a.group < b.group; });
    double top = 0.0;
    bool any = false;
    for (const Sc3Mesh &m : secs)
        for (const Strip &s : m.strips)
            for (const Vertex &v : s) {
                const double r = length3(v.position);
                if (!any || r > top) top = r;
                any = true;
            }
    if (!any) throw Error("a Soulcalibur III stage model with nothing drawn");
    if (top > SC3_FAR)   /* the far scenery pulled in */
        for (Sc3Mesh &m : secs)
            for (Strip &s : m.strips)
                for (Vertex &v : s) {
                    const double r = length3(v.position);
                    if (r <= SC3_NEAR || top <= SC3_NEAR) continue;
                    const double k = (SC3_NEAR + (r - SC3_NEAR) * (SC3_FAR - SC3_NEAR) / (top - SC3_NEAR)) / r;
                    v.position = {v.position[0] * k, v.position[1] * k, v.position[2] * k};
                }
    std::vector<Sc3Key> materials;
    std::map<Sc3Key, uint32_t> material_of;
    for (const Sc3Mesh &m : secs)
        if (!material_of.count(m.key)) {
            material_of[m.key] = uint32_t(materials.size());
            materials.push_back(m.key);
        }
    uint16_t groups[3] = {0, 0, 0};
    for (const Sc3Mesh &m : secs) ++groups[m.group];

    Out out;
    {
        Bytes header = {'V', 'M', 'X', '.', 4, 0x10, 13, 0, 0, 0};
        for (uint32_t v : {1u, uint32_t(groups[0]), uint32_t(groups[1]), uint32_t(groups[2]), 0u, uint32_t(materials.size()), 0u})
            add16(header, uint16_t(v));
        header.resize(0x4c);
        out.put(header);
    }
    std::vector<size_t> records;
    for (size_t k = 0; k < secs.size(); ++k) records.push_back(out.put(Bytes(0x28)));
    const size_t fields[3] = {0x2c, 0x30, 0x34};
    for (uint32_t g = 0; g < 3; ++g) {
        size_t first = out.data.size();
        for (size_t k = 0; k < secs.size(); ++k)
            if (secs[k].group == g) {
                first = records[k];
                break;
            }
        out.u32(fields[g], uint32_t(first));
    }
    /* SC2's environment stage record (its Xbox stage 14, material 1): kind 5, scale 1, 1, then its parameters */
    static const uint8_t env_stage[0x24] = {0x05, 0x00, 0x24, 0x00, 0x00, 0x00, 0x80, 0x3f, 0x00, 0x00, 0x80, 0x3f,
                                            0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                            0xcd, 0xcc, 0xcc, 0x3d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    Bytes stages;
    std::vector<int64_t> stage_at;
    for (const Sc3Key &m : materials) {
        if (m.has_texture) {
            /* kind 1 the texture as it is; 2, 3, 4 SC3's animation (Sc3Anim), in SC2's words */
            stage_at.push_back(int64_t(stages.size()));
            const Sc3Anim &a = m.anim;
            const uint32_t kind = a.kind == 3 && !(a.columns && a.rows) ? 1u : (a.kind ? a.kind : 1u);
            add16(stages, uint16_t(kind));
            add16(stages, 0x24);
            addf(stages, kind == 3 ? m.frame[0] : 1.0f);
            addf(stages, kind == 3 ? m.frame[1] : 1.0f);
            if (kind == 2) {
                stages.resize(stages.size() + 0x10);
                addf(stages, a.f[0]);
                addf(stages, a.f[1]);
            } else if (kind == 3) {
                add32(stages, a.columns);
                add32(stages, a.rows);
                for (float f : a.f) addf(stages, f);
                add32(stages, 0);
            } else if (kind == 4) {
                addf(stages, a.f[0]);
                stages.resize(stages.size() + 0xc);
                addf(stages, a.f[1]);
                addf(stages, a.f[2]);
            } else {
                stages.resize(stages.size() + 0x18);
            }
            if (m.has_env) stages.insert(stages.end(), env_stage, env_stage + sizeof env_stage);
        } else {
            stage_at.push_back(-1);
        }
    }
    for (int i = 0; i < 4; ++i) stages.push_back(0xff);
    const size_t stage_x = out.put(stages);
    out.u32(0x20, uint32_t(stage_x));
    const size_t work_x = out.put(Bytes(8));
    out.u32(0x28, uint32_t(work_x));
    out.u32(0x38, uint32_t(out.data.size()));
    out.align_to(0x10);
    const size_t node_x = out.data.size();
    {
        Bytes node(16);
        for (float f : {1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f}) addf(node, f);
        node.resize(0x190);
        out.data.insert(out.data.end(), node.begin(), node.end());
    }
    out.u32(0x24, uint32_t(node_x));
    const size_t material_x = out.data.size();
    std::vector<Sc3Image> images;
    std::map<std::tuple<int, uint32_t, uint32_t, uint32_t>, uint32_t> image_of;   /* (env?, texture, clamp or strength, tested) */
    std::vector<int64_t> slots, env_slots;
    for (size_t m = 0; m < materials.size(); ++m) {
        const Sc3Key &k = materials[m];
        const uint32_t w0 = 0x10000000u | (k.blended ? 0u : 0x08000000u) | (k.lit ? 0u : 0x20000000u) | (k.lit ? 1u : 0u);
        const uint32_t w1 = (k.additive ? 2u : (k.blended ? 1u : 0u)) | (k.has_env ? 0x20u : 0u);
        uint32_t sp[3] = {0, 0, 0};
        if (stage_at[m] >= 0) {
            sp[0] = uint32_t(stage_x + size_t(stage_at[m]));
            sp[1] = k.has_env ? uint32_t(stage_x + size_t(stage_at[m]) + 0x24) : 0u;
        }
        if (k.has_env) {
            const auto key = std::make_tuple(1, k.env.texture, k.env.strength, 0u);
            if (!image_of.count(key)) {
                image_of[key] = uint32_t(images.size());
                Sc3Image image = sc3_image(bank, k.env.texture, false, 0xf);
                if (k.env.strength < 16)
                    for (Texel &p : image.rows)
                        for (int c = 0; c < 3; ++c) p[c] = uint8_t(p[c] * k.env.strength / 16);
                images.push_back(std::move(image));
            }
            env_slots.push_back(image_of[key]);
        } else {
            env_slots.push_back(-1);
        }
        if (k.has_texture) {
            const auto key = std::make_tuple(0, k.texture, k.clamp, uint32_t(k.tested));
            if (!image_of.count(key)) {
                image_of[key] = uint32_t(images.size());
                images.push_back(sc3_image(bank, k.texture, k.tested, k.clamp));
            }
            slots.push_back(image_of[key]);
        } else {
            slots.push_back(-1);
        }
        Bytes record;
        for (uint32_t w : {w0, w1, 0u, 0u, 0u, sp[0], sp[1], sp[2]}) add32(record, w);
        const float amb[4] = {k.lit ? 0.f : 1.f, k.lit ? 0.f : 1.f, k.lit ? 0.f : 1.f, 0.f};
        const float dif[4] = {k.lit ? 1.f : 0.f, k.lit ? 1.f : 0.f, k.lit ? 1.f : 0.f, 1.f};
        for (float f : amb) addf(record, f);
        for (float f : dif) addf(record, f);
        for (int i = 0; i < 4; ++i) addf(record, 0.f);
        out.data.insert(out.data.end(), record.begin(), record.end());
    }
    out.u32(0x1c, uint32_t(material_x));
    out.u32(work_x + 4, uint32_t(material_x));
    for (size_t k = 0; k < secs.size(); ++k) {
        using VKey = std::tuple<Vec3, Vec3, uint32_t, std::array<double, 2>>;
        std::map<VKey, uint32_t> local;
        uint32_t vertices = 0;
        Bytes buf;
        std::vector<std::pair<int, std::vector<uint32_t>>> ids_of;
        for (const Strip &s : secs[k].strips) {
            std::vector<uint32_t> ids;
            for (const Vertex &v : s) {
                /* (a vertex with a NaN is its own, as in the Python, where no two NaNs are equal) */
                bool nan = std::isnan(v.uv[0]) || std::isnan(v.uv[1]);
                for (int c = 0; c < 3; ++c) nan = nan || std::isnan(v.position[c]) || std::isnan(v.normal[c]);
                const VKey key{v.position, v.normal, v.colour, v.uv};
                const auto found = nan ? local.end() : local.find(key);
                if (found != local.end()) {
                    ids.push_back(found->second);
                    continue;
                }
                if (!nan) local.emplace(key, vertices);
                ids.push_back(vertices++);
                for (double c : v.position) addf(buf, float(c));
                for (double c : v.normal) addf(buf, float(c));
                add32(buf, v.colour);
                for (double c : v.uv) addf(buf, float(c));
                add32(buf, 0);
            }
            const int f = sc3_facing(s);
            if (f == 0) {
                ids_of.emplace_back(1, ids);
                ids_of.emplace_back(-1, ids);
            } else {
                ids_of.emplace_back(f, std::move(ids));
            }
        }
        if (vertices > 0xffff) throw Error("a Soulcalibur III stage section over 65535 vertices");
        const size_t buffer_x = out.put(buf, 0x10);
        std::vector<Vec3> pts;
        for (size_t i = 0; i < vertices; ++i) pts.push_back({f32(buf, i * 40), f32(buf, i * 40 + 4), f32(buf, i * 40 + 8)});
        if (pts.empty()) pts.push_back({0.0, 0.0, 0.0});
        Vec3 centre;
        for (int c = 0; c < 3; ++c) {
            PySum s;
            for (const Vec3 &p : pts) s.add(p[c]);
            centre[c] = s.result() / double(pts.size());
        }
        double radius = 0.0;
        bool first = true;
        for (const Vec3 &p : pts) {
            const double dx = p[0] - centre[0], dy = p[1] - centre[1], dz = p[2] - centre[2];
            const double r = std::sqrt(py_sum3(dx * dx, dy * dy, dz * dz));
            if (first || r > radius) radius = r;
            first = false;
        }
        Bytes bounds;
        for (double c : centre) addf(bounds, float(c));
        addf(bounds, float(radius));
        const size_t bounds_x = out.put(bounds, 0x10);
        const auto seq = join(ids_of);
        Bytes indices;
        for (uint32_t i : seq) add16(indices, uint16_t(i));
        const size_t idx_x = out.put(indices, 0x10);
        Bytes record;
        for (uint32_t w : {0u, uint32_t(seq.size()), uint32_t(node_x), uint32_t(material_x + 0x50 * size_t(material_of[secs[k].key])),
                           uint32_t(idx_x), uint32_t(buffer_x), 0u, 0u, 0u, uint32_t(bounds_x)})
            add32(record, w);
        std::copy(record.begin(), record.end(), out.data.begin() + long(records[k]));
    }
    const size_t bank_x = out.put(sc3_texture_bank(images), 0x400);
    out.u32(0x18, uint32_t(bank_x));
    for (size_t m = 0; m < slots.size(); ++m) {
        if (slots[m] >= 0) out.u32(material_x + 0x50 * m + 8, uint32_t(bank_x + 0x14 + 0x24 * size_t(slots[m])));
        if (env_slots[m] >= 0) out.u32(material_x + 0x50 * m + 12, uint32_t(bank_x + 0x14 + 0x24 * size_t(env_slots[m])));
    }
    const uint32_t stamp = le32(d, 0x34);
    const size_t stamp_x = out.put(stamp ? slice(d, stamp, 0x28) : Bytes(0x28), 0x10);
    out.u32(0x48, uint32_t(stamp_x));
    out.align_to(0x80);
    return out.data;
}

std::vector<std::array<uint8_t, 3>> render_sc3_stage(const Bytes &d, uint32_t width, uint32_t height,
                                                     const std::array<double, 3> &eye, const std::array<double, 3> &target,
                                                     double hfov)
{
    Ps2Bank3 bank(d, le32(d, 0x24));
    std::vector<Sc3Mesh> secs = sc3_sections(d, bank);
    struct Tex {
        bool ok;
        uint32_t w, h;
        std::vector<Texel> rows;
    };
    std::map<uint32_t, Tex> textures;
    auto tex = [&](uint32_t at) -> const Tex & {
        auto found = textures.find(at);
        if (found == textures.end()) {
            Tex t{false, 0, 0, {}};
            try {
                const Ps2Texture p = bank.texture_at(at);
                t = {true, p.width, p.height, p.rows()};
            } catch (const std::exception &) {
            }
            found = textures.emplace(at, std::move(t)).first;
        }
        return found->second;
    };
    /* the camera: right, up, forward */
    Vec3 f = {target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]};
    double n = length3(f);
    f = {f[0] / n, f[1] / n, f[2] / n};
    const Vec3 up = {0.0, 1.0, 0.0};
    Vec3 r = {up[1] * f[2] - up[2] * f[1], up[2] * f[0] - up[0] * f[2], up[0] * f[1] - up[1] * f[0]};
    n = length3(r);
    r = {r[0] / n, r[1] / n, r[2] / n};
    const Vec3 u = {f[1] * r[2] - f[2] * r[1], f[2] * r[0] - f[0] * r[2], f[0] * r[1] - f[1] * r[0]};
    const double w = width, h = height;
    const double focal = (w / 2) / std::tan(hfov * (PI / 180.0) / 2);
    const double nearest = 0.1;
    std::vector<std::array<uint8_t, 3>> colour(size_t(width) * height, {0, 0, 0});
    std::vector<double> depth(size_t(width) * height, 1e30);
    auto project = [&](const Vec3 &p) {
        const Vec3 q = {p[0] - eye[0], p[1] - eye[1], p[2] - eye[2]};
        return Vec3{py_sum3(q[0] * r[0], q[1] * r[1], q[2] * r[2]), py_sum3(q[0] * u[0], q[1] * u[1], q[2] * u[2]),
                    py_sum3(q[0] * f[0], q[1] * f[1], q[2] * f[2])};
    };
    auto trunc = [](double x) { return int64_t(x); };   /* Python's int() */
    auto floor_mod = [](int64_t a, int64_t m) { return ((a % m) + m) % m; };
    std::vector<size_t> order(secs.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return secs[a].group < secs[b].group; });
    for (size_t k : order) {
        const Sc3Mesh &m = secs[k];
        const Tex *t = nullptr;
        if (m.key.has_texture) {
            const Tex &found = tex(m.key.texture);
            if (found.ok) t = &found;
        }
        for (const Strip &st : m.strips)
            for (size_t i = 0; i + 2 < st.size(); ++i) {
                const auto tri = triangle(i);
                const Vertex *vs[3] = {&st[tri[0]], &st[tri[1]], &st[tri[2]]};
                Vec3 cam[3];
                for (int j = 0; j < 3; ++j) cam[j] = project(vs[j]->position);
                if (std::min({cam[0][2], cam[1][2], cam[2][2]}) < nearest) continue;   /* (no clipping: a picture, not a frame) */
                double sx[3], sy[3];
                for (int j = 0; j < 3; ++j) {
                    sx[j] = w / 2 + cam[j][0] * focal / cam[j][2];
                    sy[j] = h / 2 - cam[j][1] * focal / cam[j][2];
                }
                const int64_t x0 = std::max<int64_t>(0, trunc(std::min({sx[0], sx[1], sx[2]})));
                const int64_t x1 = std::min<int64_t>(int64_t(width) - 1, trunc(std::max({sx[0], sx[1], sx[2]})) + 1);
                const int64_t y0 = std::max<int64_t>(0, trunc(std::min({sy[0], sy[1], sy[2]})));
                const int64_t y1 = std::min<int64_t>(int64_t(height) - 1, trunc(std::max({sy[0], sy[1], sy[2]})) + 1);
                if (x0 > x1 || y0 > y1) continue;
                const double area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
                if (std::fabs(area) < 1e-9 || (x1 - x0) * (y1 - y0) > int64_t(width) * height * 4) continue;
                double iz[3], uvz[3][2], cols[3][4];
                for (int j = 0; j < 3; ++j) {
                    iz[j] = 1.0 / cam[j][2];
                    uvz[j][0] = vs[j]->uv[0] * iz[j];
                    uvz[j][1] = vs[j]->uv[1] * iz[j];
                    const uint32_t c = vs[j]->colour;   /* (B, G, R, A, as the Python takes them) */
                    cols[j][0] = c & 0xff;
                    cols[j][1] = (c >> 8) & 0xff;
                    cols[j][2] = (c >> 16) & 0xff;
                    cols[j][3] = (c >> 24) & 0xff;
                }
                for (int64_t py = y0; py <= y1; ++py) {
                    const double cy = double(py) + 0.5;
                    for (int64_t px = x0; px <= x1; ++px) {
                        const double cx = double(px) + 0.5;
                        const double w0 = ((sx[1] - cx) * (sy[2] - cy) - (sx[2] - cx) * (sy[1] - cy)) / area;
                        const double w1 = ((sx[2] - cx) * (sy[0] - cy) - (sx[0] - cx) * (sy[2] - cy)) / area;
                        const double w2 = 1.0 - w0 - w1;
                        if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                        const double zi = w0 * iz[0] + w1 * iz[1] + w2 * iz[2];
                        const double z = 1.0 / zi;
                        const size_t at = size_t(py) * width + size_t(px);
                        if (z >= depth[at]) continue;
                        Texel tc = {255, 255, 255, 255};
                        if (t) {
                            const double tu = (w0 * uvz[0][0] + w1 * uvz[1][0] + w2 * uvz[2][0]) * z;
                            const double tv = (w0 * uvz[0][1] + w1 * uvz[1][1] + w2 * uvz[2][1]) * z;
                            const int64_t ty = floor_mod(trunc(tv * t->h), t->h), tx = floor_mod(trunc(tu * t->w), t->w);
                            tc = t->rows[size_t(ty) * t->w + size_t(tx)];
                        }
                        double vc[4];
                        for (int c = 0; c < 4; ++c) vc[c] = w0 * cols[0][c] + w1 * cols[1][c] + w2 * cols[2][c];
                        int rgb[3];
                        for (int c = 0; c < 3; ++c) rgb[c] = int(std::min<int64_t>(255, trunc(tc[c] * vc[c] / 255)));
                        double a = (tc[3] / 255.0) * vc[3] / 255;
                        auto &old = colour[at];
                        if (m.key.additive) {
                            const double s = std::min(a, 1.0);
                            for (int c = 0; c < 3; ++c) old[c] = uint8_t(std::min<int64_t>(255, old[c] + trunc(rgb[c] * s)));
                        } else if (m.key.blended) {
                            if (a < 0.02) continue;
                            a = std::min(a, 1.0);
                            for (int c = 0; c < 3; ++c) old[c] = uint8_t(trunc(old[c] * (1 - a) + rgb[c] * a));
                            if (a > 0.5) depth[at] = z;
                        } else {
                            if (m.key.tested && tc[3] < 64) continue;
                            for (int c = 0; c < 3; ++c) old[c] = uint8_t(rgb[c]);
                            depth[at] = z;
                        }
                    }
                }
            }
    }
    return colour;
}

} // namespace guest
