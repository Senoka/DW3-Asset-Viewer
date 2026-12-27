// How the game's files are put together: pictures (TIM2 and the people's own "tm3"), models ("PS2 " files and the stages' pieces). Read only, and
// reading beyond a file's end is a Fault, never a crash. No data of the game is in here.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using Bytes = std::vector<uint8_t>;
struct Fault : std::runtime_error { using std::runtime_error::runtime_error; };

// A piece of a file.
struct Data {
    const uint8_t* p = nullptr;
    size_t n = 0;
    Data() = default;
    Data(const uint8_t* from, size_t bytes) : p(from), n(bytes) {}
    Data(const Bytes& b) : p(b.data()), n(b.size()) {}
    const uint8_t* span(size_t o, size_t bytes) const { if (o > n || bytes > n - o) throw Fault("A file of the game is shorter than expected."); return p + o; }
    template <class T> T get(size_t o) const { T v; std::memcpy(&v, span(o, sizeof(T)), sizeof(T)); return v; }
    uint8_t u8(size_t o) const { return *span(o, 1); }
    uint16_t u16(size_t o) const { return get<uint16_t>(o); }
    uint32_t u32(size_t o) const { return get<uint32_t>(o); }
    int32_t i32(size_t o) const { return get<int32_t>(o); }
    float f32(size_t o) const { const float f = get<float>(o); return std::isfinite(f) ? f : 0.0f; }
    Data part(size_t o, size_t bytes) const { return {span(o, bytes), bytes}; }
    Data from(size_t o) const { return {span(o, 0), n - o}; }
};

// ---------------------------------------------------------------- pictures
// A picture in a file: dots of 4 or 8 bits with tables of colours after them, or plain colours.
struct Tim { uint32_t w = 0, h = 0, bits = 0, tables = 1, each = 0; size_t dots = 0, colours = 0, end = 0; bool swapped = false, people = false; };

inline size_t swapped(size_t i) { return (i & ~size_t(0x18)) | ((i & 8) << 1) | ((i & 16) >> 1); }
constexpr uint32_t kTim2 = 0x324D4954, kTm3 = 0x20336D74, kPs2 = 0x20325350;

// One picture's head and what follows it, `head` bytes into the file.
inline Tim timPicture(const Data& d, size_t head)
{
    Tim t;
    const uint32_t all = d.u32(head), table = d.u32(head + 4), image = d.u32(head + 8), size = d.u16(head + 12), count = d.u16(head + 14);
    const uint8_t kind = d.u8(head + 19), of = d.u8(head + 18);
    t.w = d.u16(head + 20); t.h = d.u16(head + 22);
    if (!t.w || !t.h || t.w > 4096 || t.h > 4096) throw Fault("A picture of the game has no size.");
    t.bits = kind == 5 ? 8 : kind == 4 ? 4 : kind == 3 ? 32 : kind == 2 ? 24 : kind == 1 ? 16 : 0;
    if (!t.bits) throw Fault("A picture of the game is of an unknown kind.");
    t.dots = head + size; t.colours = t.dots + image; t.end = head + all;
    d.span(t.dots, size_t(t.w) * t.h * t.bits / 8);
    if (t.bits <= 8) {
        if ((of & 0x3F) != 3 && (of & 0x3F) != 1) throw Fault("A picture of the game has unknown colours.");
        const uint32_t deep = (of & 0x3F) == 3 ? 4 : 2, one = t.bits == 8 ? 256 : 16;
        t.each = one * deep;
        t.tables = std::max(1u, (table ? table : count * deep) / t.each);
        t.swapped = t.bits == 8 && !(of & 0x80);
        d.span(t.colours, size_t(t.each) * t.tables);
    }
    return t;
}
// The first picture of a TIM2 file that begins at `at`.
inline Tim tim2(const Data& d, size_t at)
{
    if (d.u32(at) != kTim2) throw Fault("A picture of the game is not where it should be.");
    return timPicture(d, at + (d.u8(at + 5) == 1 ? 128 : 16));
}
// The people's: 256 x 256 or 256 x 384 dots, then for each of their colours a block of tables as they lie in the graphics memory.
inline Tim tm3(const Data& d)
{
    if (d.u32(0) != kTm3) throw Fault("A person's picture is not where it should be.");
    Tim t;
    t.people = true; t.bits = 8; t.w = d.u32(4); t.h = d.u32(8);
    if (!t.w || !t.h || t.w > 1024 || t.h > 1024) throw Fault("A person's picture has no size.");
    const uint32_t sets = d.u32(0x10), wide = d.u32(0x14);
    t.dots = 0xA0; t.colours = t.dots + size_t(t.w) * t.h;
    t.each = wide == 16 ? 0x470 : 0x1070;
    t.tables = sets * (wide == 16 ? 1 : 4);
    if (!t.tables || t.tables > 1024) throw Fault("A person's picture has no colours.");
    t.end = t.colours + size_t(t.each) * sets;
    d.span(t.colours, size_t(t.each) * sets);
    return t;
}
// Its dots as red, green, blue, how solid (the game's 128 is all of it), with one of its tables of colours.
inline Bytes dotsOf(const Data& d, const Tim& t, uint32_t table)
{
    const size_t n = size_t(t.w) * t.h;
    Bytes out(n * 4);
    const auto solid = [](uint32_t a) { return uint8_t(std::min(a * 2, 255u)); };
    const auto five = [](uint32_t c, uint8_t* o) { for (int k = 0; k < 3; ++k) o[k] = uint8_t((c >> (5 * k) & 31) * 255 / 31); o[3] = 255; };
    if (t.bits > 8) {
        const uint8_t* q = d.span(t.dots, n * t.bits / 8);
        for (size_t i = 0; i < n; ++i) {
            uint8_t* o = &out[i * 4];
            if (t.bits == 16) { five(uint32_t(q[i * 2]) | uint32_t(q[i * 2 + 1]) << 8, o); continue; }
            const uint8_t* c = q + i * (t.bits / 8);
            o[0] = c[0]; o[1] = c[1]; o[2] = c[2]; o[3] = t.bits == 32 ? solid(c[3]) : 255;
        }
        return out;
    }
    std::array<std::array<uint8_t, 4>, 256> colour{};
    table = std::min(table, t.tables - 1);
    if (t.people) {
        const bool four = t.each == 0x1070;
        const Data c = d.part(t.colours + size_t(t.each) * (four ? table / 4 : table) + 0x70, t.each - 0x70);
        const size_t x0 = four ? (table & 1) * 16 : 0, y0 = four ? (table >> 1 & 1) * 16 : 0, line = four ? 32 : 16;
        for (size_t i = 0; i < 256; ++i) { const size_t j = swapped(i); std::memcpy(colour[i].data(), c.span(((y0 + j / 16) * line + x0 + j % 16) * 4, 4), 4); colour[i][3] = solid(colour[i][3]); }
    } else {
        const size_t count = t.bits == 8 ? 256 : 16;
        const Data c = d.part(t.colours + size_t(t.each) * table, t.each);
        for (size_t i = 0; i < count; ++i) {
            const size_t j = t.swapped ? swapped(i) : i;
            if (t.each == count * 4) { std::memcpy(colour[i].data(), c.span(j * 4, 4), 4); colour[i][3] = solid(colour[i][3]); } else five(c.u16(j * 2), colour[i].data());
        }
    }
    const uint8_t* q = d.span(t.dots, n * t.bits / 8);
    for (size_t i = 0; i < n; ++i) std::memcpy(&out[i * 4], colour[t.bits == 8 ? q[i] : (i & 1 ? q[i / 2] >> 4 : q[i / 2] & 15)].data(), 4);
    return out;
}

// ---------------------------------------------------------------- models
// A corner in the viewer's space: up is +y, 1 = one metre (the game: up is -y, 100 = one metre). Colours: 128 = as the picture is.
struct Corner { float at[3], uv[2], normal[3]; uint8_t colour[4]; };
struct BoneCorner { float uv[2]; uint16_t bone[3], none; float at[3][4], normal[3][3]; }; // places in the bones' own space, already times their weight
struct Bone { int32_t parent; float turn[3], move[3]; };
struct Part { int32_t picture, row, layer; uint32_t first, count; float scrollU, scrollV, alpha; uint64_t clamp; }; // layer: 0 solid, 1 with holes, 5 a picture; clamp: how its picture goes on at the edges
static_assert(sizeof(Corner) == 36);
struct Shape {
    std::vector<Bone> bones;
    std::vector<Part> parts;
    std::vector<BoneCorner> skin; // people and animals; all others: corners
    std::vector<Corner> corners;
    std::vector<uint32_t> indices;
    bool normals = true; // else the colours of its corners already hold the light
};
inline uint8_t shade(float f) { return uint8_t(std::clamp(f, 0.0f, 255.0f) + 0.5f); }

// A "PS2 " file: a skeleton and strips of triangles, each with one of its picture's tables of colours. `apart`: how far one table is from the next.
inline Shape model(const Data& d, int apart)
{
    if (d.u32(0) != kPs2) throw Fault("A model of the game is not where it should be.");
    Shape s;
    const size_t bones = d.u32(4), mesh = d.u32(8);
    const uint32_t n = d.u16(bones);
    s.bones.resize(n);
    for (uint32_t i = 0; i < n; ++i) {
        Bone& b = s.bones[i];
        b.parent = d.i32(bones + 4 + 4 * size_t(i));
        const size_t r = bones + 4 + 8 * size_t(n) + 36 * size_t(i);
        for (size_t k = 0; k < 3; ++k) { b.turn[k] = d.f32(r + 4 * k); b.move[k] = d.f32(r + 24 + 4 * k); }
    }
    std::map<int, std::vector<uint32_t>> of; // the triangles of each table
    const bool people = n > 1;
    size_t at = mesh + 16;
    for (uint32_t blocks = d.u32(mesh); blocks--;) {
        const size_t end = at + 16 + size_t(d.u32(at + 4)) * 16;
        for (size_t p = at + 16; p + 4 <= end;) {
            const uint32_t code = d.u32(p); p += 4;
            if ((code >> 24 & 0x7F) != 0x6C) continue;
            const Data q = d.part(p, size_t(code >> 16 & 255) * 16);
            p += q.n;
            const uint32_t count = q.u32(48) & 0x7FFF;
            const bool list = (q.u32(52) >> 15 & 7) == 3;
            const int row = int(q.u32(36) >> 5 & 0x3FFF) / std::max(apart, 1);
            const uint32_t base = uint32_t(people ? s.skin.size() : s.corners.size());
            std::vector<uint8_t> skip(count);
            size_t o = 64;
            for (uint32_t v = 0; v < count; ++v) {
                if (people) { // every point: place on the picture, then what each of its bones adds
                    BoneCorner c{};
                    c.uv[0] = q.f32(o); c.uv[1] = q.f32(o + 4); skip[v] = (q.u32(o + 8) & 0x8000) != 0;
                    const uint32_t on = q.u32(o + 12);
                    o += 16;
                    if (on > 3) throw Fault("A model of the game hangs on too many bones.");
                    for (uint32_t b = 0; b < on; ++b, o += 32) {
                        c.bone[b] = uint16_t(q.u32(o + 12) / 4);
                        if (c.bone[b] >= n) throw Fault("A model of the game hangs on a bone it does not have.");
                        for (size_t k = 0; k < 3; ++k) c.normal[b][k] = q.f32(o + 4 * k);
                        for (size_t k = 0; k < 4; ++k) c.at[b][k] = q.f32(o + 16 + 4 * k);
                    }
                    s.skin.push_back(c);
                } else { // all places on the picture first, then all points
                    Corner c{};
                    c.uv[0] = q.f32(64 + 16 * size_t(v)); c.uv[1] = q.f32(68 + 16 * size_t(v));
                    const size_t r = 64 + 16 * size_t(count) + 32 * size_t(v);
                    for (size_t k = 0; k < 3; ++k) { const float turn = k ? -1.0f : 1.0f; c.normal[k] = turn * q.f32(r + 4 * k); c.at[k] = turn * q.f32(r + 16 + 4 * k) / 100; }
                    skip[v] = q.u32(r + 12) != 0;
                    std::memset(c.colour, 128, 4);
                    s.corners.push_back(c);
                }
            }
            std::vector<uint32_t>& t = of[row];
            if (list) for (uint32_t v = 0; v + 2 < count; v += 3) t.insert(t.end(), {base + v, base + v + 1, base + v + 2});
            else for (uint32_t v = 2; v < count; ++v) if (!skip[v]) { if (v & 1) t.insert(t.end(), {base + v - 1, base + v - 2, base + v}); else t.insert(t.end(), {base + v - 2, base + v - 1, base + v}); }
        }
        at += size_t(d.u32(at + 8)) * 16;
    }
    for (const auto& [row, t] : of) {
        if (t.empty()) continue;
        s.parts.push_back({0, row, 0, uint32_t(s.indices.size()), uint32_t(t.size()), 0, 0, 1, 0});
        s.indices.insert(s.indices.end(), t.begin(), t.end());
    }
    return s;
}

// ---------------------------------------------------------------- the stages' pieces
struct StagePoint { float at[3], colour[4], uv[2], over[2]; }; // over: where it is on the second picture, which covers the first as much as colour[3] says
struct StageStrip { int material, second; bool list; std::vector<StagePoint> points; };
// A chain of packets for the graphics unit from `at` on. Three forms: things and scenery; scenery with a second picture; water.
inline void pieces(const Data& d, size_t at, std::vector<StageStrip>& out, bool water = false)
{
    std::vector<std::array<uint32_t, 4>> mem(1024);
    const auto real = [&](uint32_t i, uint32_t k) { float f; std::memcpy(&f, &mem[i & 1023][k], 4); return std::isfinite(f) ? f : 0.0f; };
    for (int guard = 0; guard < 100000; ++guard) {
        const int32_t next = d.i32(at);
        const int material = d.i32(at + 4), second = d.i32(at + 12);
        size_t p = at + 16;
        for (uint32_t packets = d.u32(at + 8); packets--;) {
            const size_t size = size_t(d.u32(p + 16)) * 16;
            if (size < 32) throw Fault("A piece of a stage is empty.");
            const Data q = d.part(p, size);
            uint32_t first = 1024;
            for (size_t o = 0; o + 4 <= size;) { // what the vector unit gets
                const uint32_t code = q.u32(o); o += 4;
                const uint32_t what = code >> 24 & 0x7F, many = (code >> 16 & 255) ? code >> 16 & 255 : 256, to = code & 0x3FF;
                if (what == 0x14) break; // (start: the packet is complete)
                if (what < 0x60) continue;
                if (what & 3) throw Fault("A piece of a stage is packed in an unknown way.");
                const uint32_t wide = (what >> 2 & 3) + 1;
                if (first == 1024) first = to;
                for (uint32_t i = 0; i < many; ++i) for (uint32_t k = 0; k < wide; ++k, o += 4) mem[(to + i) & 1023][k] = q.u32(o);
            }
            if (first == 1024) throw Fault("A piece of a stage is empty.");
            const bool two = first == 10;
            uint32_t a = first + 1;
            for (uint32_t strips = std::min(mem[first][0], 256u); strips--;) {
                const uint32_t n = mem[a & 1023][0] & 0x7FFF, high = mem[a & 1023][1];
                ++a;
                if (a + n * (two ? 4 : 3) > 1024) throw Fault("A piece of a stage is too long.");
                StageStrip s{material, two ? second : -1, (high >> 15 & 7) == 3, {}};
                s.points.resize(n);
                for (uint32_t i = 0; i < n; ++i) {
                    StagePoint& v = s.points[i];
                    for (uint32_t k = 0; k < 3; ++k) { v.at[k] = real(a + i, k); v.colour[k] = real(a + n + i, k); }
                    v.colour[3] = two || water ? real(a + n + i, 3) : 128.0f;
                    v.uv[0] = real(a + 2 * n + i, 0); v.uv[1] = real(a + 2 * n + i, 1);
                    v.over[0] = two ? real(a + 3 * n + i, 0) : 0.0f; v.over[1] = two ? real(a + 3 * n + i, 1) : 0.0f;
                }
                a += n * (two ? 4 : 3);
                out.push_back(std::move(s));
            }
            p += size;
        }
        if (next == -1) return;
        if (next < 16) throw Fault("A piece of a stage leads nowhere.");
        at += size_t(next);
    }
}
// The corners of a strip's triangles, all facing the same way.
inline std::vector<uint32_t> trianglesOf(const StageStrip& s)
{
    std::vector<uint32_t> t;
    const uint32_t n = uint32_t(s.points.size());
    if (s.list) { for (uint32_t v = 0; v + 2 < n; v += 3) t.insert(t.end(), {v, v + 1, v + 2}); return t; }
    for (uint32_t v = 2; v < n; ++v) { if (v & 1) t.insert(t.end(), {v - 1, v - 2, v}); else t.insert(t.end(), {v - 2, v - 1, v}); }
    return t;
}
