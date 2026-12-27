// The battlefields: put together from the game's own files as the game does it (ground, scenery, placed things, waving cloths, water, light, fog, sky),
// and drawn. Part of viewer.cpp.
#pragma once
#include "game.h"

#include <raylib.h>
#include <raymath.h>
#include <rlgl.h>

#include <functional>
#include <set>
#include <tuple>
#include <utility>

constexpr int kStages = 23;
constexpr const char* kLayouts[] = {"Dynasty Warriors 3", "Dynasty Warriors 3, other modes", "Xtreme Legends", "Xtreme Legends, other modes"};

// ---------------------------------------------------------------- pictures for the card
// How a picture goes on at its edges (the graphics chip's CLAMP): 0 again and again, 1 its last dot; 2 and 3 use only a part of it, which is cut out here.
// `times` and `plus` bring a place on the whole picture to one on the part. Pictures whose size is no power of two lie in one that is.
inline void cutOut(int w, int h, uint64_t clamp, int (&cut)[2], int (&size)[2], float (&times)[2], float (&plus)[2], uint8_t& wrapU, uint8_t& wrapV)
{
    const int all[2] = {w, h};
    uint8_t wrap[2]{};
    for (int k = 0; k < 2; ++k) {
        const int mode = int(clamp >> (2 * k) & 3), low = int(clamp >> (k ? 24 : 4) & 1023), high = int(clamp >> (k ? 34 : 14) & 1023);
        cut[k] = 0; size[k] = all[k]; times[k] = 1; plus[k] = 0; wrap[k] = mode == 1 ? 1 : 0;
        if (mode < 2) { int two = 1; while (two < all[k]) two *= 2; times[k] = float(two) / float(all[k]); if (two != all[k]) wrap[k] = 1; continue; }
        if (mode == 2) { cut[k] = low % all[k]; size[k] = high - low + 1; wrap[k] = 1; plus[k] = float(-low) / float(size[k]); if (!low) plus[k] = 0; }
        else { cut[k] = high % all[k]; size[k] = low + 1; }
        if (size[k] < 1 || size[k] > 4096) { cut[k] = 0; size[k] = all[k]; plus[k] = 0; wrap[k] = 0; }
        times[k] = float(all[k]) / float(size[k]);
    }
    wrapU = wrap[0]; wrapV = wrap[1];
}
inline Bytes cut(Bytes a, int w, int h, const int (&first)[2], const int (&size)[2])
{
    if (!first[0] && !first[1] && size[0] == w && size[1] == h) return a;
    Bytes out(size_t(size[0]) * size_t(size[1]) * 4);
    for (int y = 0; y < size[1]; ++y) for (int x = 0; x < size[0]; ++x)
        std::memcpy(&out[(size_t(y) * size_t(size[0]) + size_t(x)) * 4], &a[(size_t((first[1] + y) % h) * size_t(w) + size_t((first[0] + x) % w)) * 4], 4);
    return out;
}
// Dots that are not seen get the colour of their neighbours, so that smoothing draws no dark edge around leaves.
inline void spread(Bytes& a, int w, int h)
{
    const size_t dots = size_t(w) * size_t(h);
    std::vector<uint8_t> solid(dots);
    std::vector<uint32_t> open;
    for (size_t i = 0; i < dots; ++i) { solid[i] = a[i * 4 + 3] > 0; if (!solid[i]) open.push_back(uint32_t(i)); }
    if (open.empty() || open.size() == dots) return;
    std::vector<std::pair<uint32_t, std::array<uint8_t, 3>>> next;
    for (int round = 0; round < 12 && !open.empty(); ++round) {
        next.clear();
        size_t left = 0;
        for (const uint32_t i : open) {
            const int x = int(i) % w, y = int(i) / w;
            int sum[3]{}, n = 0;
            for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
                const size_t k = size_t((y + dy + h) % h) * size_t(w) + size_t((x + dx + w) % w);
                if (solid[k]) { for (size_t e = 0; e < 3; ++e) sum[e] += a[k * 4 + e]; ++n; }
            }
            if (n) next.push_back({i, {uint8_t(sum[0] / n), uint8_t(sum[1] / n), uint8_t(sum[2] / n)}}); else open[left++] = i;
        }
        open.resize(left);
        for (const auto& [i, c] : next) { std::memcpy(&a[size_t(i) * 4], c.data(), 3); solid[i] = 1; }
    }
}
inline Texture2D makeTexture(Bytes& dots, int w, int h, bool clampU, bool clampV, bool smooth, bool clear)
{
    if (dots.empty()) return {};
    if (clear && smooth) spread(dots, w, h);
    Texture2D t = LoadTextureFromImage(Image{dots.data(), w, h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8});
    if (smooth) {
        GenTextureMipmaps(&t);
        SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
        rlTextureParameters(t.id, RL_TEXTURE_FILTER_ANISOTROPIC, 8);
    } else SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    rlTextureParameters(t.id, RL_TEXTURE_WRAP_S, clampU ? RL_TEXTURE_WRAP_CLAMP : RL_TEXTURE_WRAP_REPEAT);
    rlTextureParameters(t.id, RL_TEXTURE_WRAP_T, clampV ? RL_TEXTURE_WRAP_CLAMP : RL_TEXTURE_WRAP_REPEAT);
    return t;
}

// ---------------------------------------------------------------- which files make a stage: the game's own tables, one number for each of the 23 maps
struct StageFiles {
    int materials, textures, objects, terrain, cells, places, light, water, cloths, sky;
    uint32_t fog; // red, green, blue
    // `layout`: the things as they stand in one of the two games' battles, or in its other modes (Challenge and so on)
    StageFiles(const Game& g, int stage, int layout)
    {
        const bool more = layout >= 2, other = (layout & 1) != 0;
        const auto at = [&](uint32_t table) { return int(g.xtreme.word(table + 4 * uint32_t(stage))); };
        materials = at(0x24AE60); textures = at(0x24AC80); water = at(0x24AFE0);
        cloths = more && !stage ? 0 : at(0x24AF80);
        objects = at(more ? 0x24AF20 : 0x24AEC0); terrain = at(more ? 0x24AD40 : 0x24ACE0); light = at(more ? 0x252660 : 0x252600);
        cells = at(more ? (other ? 0x24B0A0 : 0x24AE00) : (other ? 0x24B040 : 0x24ADA0));
        places = at(more ? (other ? 0x250D00 : 0x250C40) : (other ? 0x250CA0 : 0x250BE0));
        if (!cells) cells = at(more ? 0x24AE00 : 0x24ADA0);
        sky = at(more ? 0x288E50 : 0x288DF0);
        fog = g.xtreme.word((more ? 0x28C4E0 : 0x28C480) + 4 * uint32_t(stage));
    }
    // The files in which one version differs from another.
    std::vector<File> own(const Game& g) const { std::vector<File> f; for (const int i : {terrain, cells, places, light, sky}) f.push_back(g.file(i)); return f; }
};
// The pictures of a stage, by the number of a material.
class StagePictures {
public:
    struct Look { uint32_t at; uint64_t clamp; };
    StagePictures(const Data& textures, const Data& materials) : m(materials)
    {
        const uint32_t n = std::min(textures.u32(0), 4096u);
        for (uint32_t i = 0; i < n; ++i) { // of each number the picture itself, not its smaller copies
            const size_t r = 4 + 16 * size_t(i);
            const uint16_t flags = textures.u16(r + 12), number = textures.u16(r + 8);
            if (flags & 0x8000 && ((flags & 255) == 1 || (flags & 255) == 2 || (flags & 255) == 4)) at.emplace(number, textures.u32(r + 4));
        }
    }
    Look material(int number) const
    {
        const size_t r = size_t(number) * 80;
        const auto i = at.find(m.u32(r + 64));
        if (number < 0 || i == at.end()) throw Fault("A picture of a stage is missing.");
        return {i->second, m.get<uint64_t>(r + 48)};
    }

private:
    Data m;
    std::map<uint32_t, uint32_t> at;
};

// ---------------------------------------------------------------- a stage, put together
struct Batch { int32_t texture, layer; uint32_t first, count; float min[3], max[3], scrollU, scrollV, alpha; }; // layer: 0 solid, 1 with holes, 2 blended over what is there, 3 and 4 water
struct StageCorner { float at[3], uv[2]; uint8_t colour[4]; }; // the last colour: how much of a blended picture shows, 128 = all
static_assert(sizeof(StageCorner) == 24);
struct StageDots { std::string name; int width = 0, height = 0; bool clampU = false, clampV = false, clear = false; Bytes dots; };
struct StageData {
    std::vector<StageDots> pictures, sky;
    std::vector<Batch> batches;
    std::vector<StageCorner> corners;
    Vector3 fog{}, top{};
    float low[3]{1e9f, 1e9f, 1e9f}, high[3]{-1e9f, -1e9f, -1e9f}; // of the ground
    int things = 0, left = 0;                                     // left: pieces that could not be read
};

class StageMaker {
public:
    StageMaker(const Game& game, int stage, int layout) : g(game), f(game, stage, layout), textures(g.file(f.textures)), materials(g.file(f.materials)), looks(*textures, *materials)
    {
        const File light = g.file(f.light);
        for (size_t i = 0; i < 3; ++i) lit[i] = Data(*light).f32(48 + 4 * i); // what the light does to ground and things; their shading is in their colours
    }
    StageData build()
    {
        ground();
        const File meshes = g.file(f.objects), cells = g.file(f.cells);
        scenery(*cells);
        placed(*meshes);
        water(*cells);
        squares();
        sky();
        out.fog = {float(f.fog & 255) / 255, float(f.fog >> 8 & 255) / 255, float(f.fog >> 16 & 255) / 255};
        return std::move(out);
    }

private:
    struct Cut { int number = -1; float times[2]{1, 1}, plus[2]{0, 0}; };
    const Game& g;
    StageFiles f;
    File textures, materials;
    StagePictures looks;
    float lit[3]{1, 1, 1};
    StageData out;
    std::map<int, Cut> cuts;                          // by material
    std::map<std::pair<uint32_t, uint64_t>, Cut> had; // by picture and edges
    std::map<std::tuple<int, int, float, float, float>, std::vector<StageCorner>> soup; // layer, picture, movement, strength

    const Cut& cutFor(int material)
    {
        if (const auto i = cuts.find(material); i != cuts.end()) return i->second;
        const StagePictures::Look l = looks.material(material);
        const std::pair key{l.at, l.clamp};
        if (const auto i = had.find(key); i != had.end()) return cuts[material] = i->second;
        const Data d(*textures);
        const Tim t = tim2(d, l.at);
        Cut c;
        StageDots p;
        int first[2], size[2];
        uint8_t u = 0, v = 0;
        cutOut(int(t.w), int(t.h), l.clamp, first, size, c.times, c.plus, u, v);
        p.dots = cut(dotsOf(d, t, 0), int(t.w), int(t.h), first, size);
        p.width = size[0]; p.height = size[1]; p.clampU = u != 0; p.clampV = v != 0;
        for (size_t k = 3; k < p.dots.size() && !p.clear; k += 4) p.clear = p.dots[k] < 250;
        c.number = int(out.pictures.size());
        p.name = std::to_string(c.number + 1);
        out.pictures.push_back(std::move(p));
        had[key] = c;
        return cuts[material] = c;
    }
    StageCorner corner(const float* at, const float* colour, float strength, const float* uv, const Cut& c) const // `at` in the game's space
    {
        StageCorner r;
        r.at[0] = at[0] / 100; r.at[1] = -at[1] / 100; r.at[2] = -at[2] / 100;
        for (int e = 0; e < 2; ++e) r.uv[e] = uv[e] * c.times[e] + c.plus[e];
        for (int e = 0; e < 3; ++e) r.colour[e] = shade(colour[e] * lit[e]);
        r.colour[3] = shade(strength);
        return r;
    }
    void strips(const std::vector<StageStrip>& all, const float* matrix)
    {
        std::vector<StageCorner> p, q;
        for (const StageStrip& s : all) {
            const Cut one = cutFor(s.material), two = s.second >= 0 ? cutFor(s.second) : Cut{};
            p.clear(); q.clear();
            float most = 0;
            for (const StagePoint& v : s.points) {
                float at[3] = {v.at[0], v.at[1], v.at[2]};
                if (matrix) for (int k = 0; k < 3; ++k) at[k] = v.at[0] * matrix[k] + v.at[1] * matrix[4 + k] + v.at[2] * matrix[8 + k] + matrix[12 + k];
                p.push_back(corner(at, v.colour, 128, v.uv, one));
                if (two.number >= 0) { q.push_back(corner(at, v.colour, v.colour[3], v.over, two)); most = std::max(most, v.colour[3]); }
            }
            const std::vector<uint32_t> t = trianglesOf(s);
            std::vector<StageCorner>& to = soup[{out.pictures[size_t(one.number)].clear ? 1 : 0, one.number, 0.0f, 0.0f, 1.0f}];
            for (const uint32_t k : t) to.push_back(p[k]);
            if (two.number < 0 || most <= 0) continue;
            std::vector<StageCorner>& over = soup[{2, two.number, 0.0f, 0.0f, 1.0f}];
            for (const uint32_t k : t) over.push_back(q[k]);
        }
    }

    // The floor: squares of 5 m, their heights, up to two pictures each (0x17A3F0: where on its picture a square lies).
    void ground()
    {
        const File file = g.file(f.terrain);
        const Data d(*file);
        const uint32_t w = d.u32(0), h = d.u32(4), rows = d.u16(8), pieces2 = d.u16(10);
        if (!w || !h || w > 1024 || h > 1024) throw Fault("The ground of a stage could not be read.");
        const size_t points = 12, table = points + 24 * size_t(w + 1) * (h + 1), places = table + 40 * size_t(rows), colours = places + 32 * size_t(pieces2);
        const auto point = [&](uint32_t x, uint32_t z) { return points + 24 * (size_t(z) * (w + 1) + x); };
        const auto rest = [](int a, int n) { return n > 0 ? ((a % n) + n) % n : 0; };
        for (uint32_t z = 0; z < h; ++z) for (uint32_t x = 0; x < w; ++x) {
            const size_t p = point(x, z);
            const uint32_t tex = d.u32(p + 4), where = d.u32(p + 8);
            if (!(d.u32(p + 12) & 1)) continue; // (nothing is drawn there)
            float at[4][3], colour[4][4];
            for (uint32_t k = 0; k < 4; ++k) {
                const uint32_t cx = x + (k >> 1), cz = z + (k & 1);
                at[k][0] = float(cx) * 500; at[k][1] = d.f32(point(cx, cz)); at[k][2] = float(cz) * 500;
                const size_t c = colours + 16 * size_t(d.u16(p + 16 + 2 * size_t(k)));
                for (size_t e = 0; e < 4; ++e) colour[k][e] = d.f32(c + 4 * e);
                const float seen[3] = {at[k][0] / 100, -at[k][1] / 100, -at[k][2] / 100};
                for (int e = 0; e < 3; ++e) { out.low[e] = std::min(out.low[e], seen[e]); out.high[e] = std::max(out.high[e], seen[e]); }
            }
            for (int layer = 0; layer < 2; ++layer) {
                const uint32_t t = layer ? tex >> 16 : tex & 0xFFFF, u = layer ? where >> 16 : where & 0xFFFF;
                if (layer && !(t & 0xFFF) && !u) continue;
                const uint32_t row = t & 0x7F, piece = u & 0x3FFF;
                if (row >= rows || piece >= pieces2) { ++out.left; continue; }
                const size_t r = table + 40 * size_t(row), q = places + 32 * size_t(piece);
                const Cut c = cutFor(d.i32(r));
                float move[2]{};
                if (!(t & 0x800)) {
                    const int nx = d.i32(r + 16), nz = d.i32(r + 20), sx = d.i32(r + 24), sz = d.i32(r + 28), px = int(x) - d.i32(r + 8), pz = int(z) - d.i32(r + 12);
                    const float du = d.f32(r + 32), dv = d.f32(r + 36);
                    const auto whole = [](int n, int s) { return n > 0 && n <= s / 2 ? n * (s / 2 / n) : n; };
                    if (d.u32(r + 4) & 2) { move[0] = float(rest(pz, nx) - whole(nx, sz)) * du; move[1] = float(rest(px, nz) - whole(nz, sx)) * dv; }
                    else { move[0] = float(rest(px, nx) - whole(nx, sx)) * du; move[1] = float(rest(pz, nz) - whole(nz, sz)) * dv; }
                }
                StageCorner v[4];
                for (size_t k = 0; k < 4; ++k) { const float uv[2] = {d.f32(q + 8 * k) + move[0], d.f32(q + 8 * k + 4) + move[1]}; v[k] = corner(at[k], colour[k], layer ? colour[k][3] : 128, uv, c); }
                std::vector<StageCorner>& to = soup[{layer ? 2 : out.pictures[size_t(c.number)].clear ? 1 : 0, c.number, 0.0f, 0.0f, 1.0f}];
                for (const size_t k : {0, 1, 2, 2, 1, 3}) to.push_back(v[k]);
            }
        }
    }
    // What belongs to the land (hills, cliffs, walls) is listed for squares of 25 m, often in several.
    std::set<uint32_t> listed(const Data& d, size_t which, bool deep) const
    {
        const File ground = g.file(f.terrain);
        const uint32_t w = (Data(*ground).u32(0) + 4) / 5, h = (Data(*ground).u32(4) + 4) / 5;
        std::set<uint32_t> all;
        for (size_t i = 0; i < size_t(w) * h; ++i) {
            const uint32_t cell = d.u32(4 * i);
            if (!cell) continue;
            const uint32_t list = d.u32(cell + 4 * which);
            if (!list) continue;
            const auto take = [&](uint32_t at) { for (uint32_t k = 0, n = std::min(d.u32(at), 20000u); k < n; ++k) all.insert(d.u32(at + 4 + 4 * size_t(k))); };
            if (!deep) { take(list); continue; }
            for (uint32_t k = 0; k < 64; ++k) { const uint32_t at = d.u32(list + 4 * size_t(k)); if (!at) break; take(at); }
        }
        return all;
    }
    void scenery(const Data& d)
    {
        std::vector<StageStrip> s;
        for (const uint32_t at : listed(d, 0, false)) { s.clear(); try { pieces(d, at + 48, s); strips(s, nullptr); } catch (const Fault&) { ++out.left; } }
    }
    void placed(const Data& d)
    {
        const File file = g.file(f.places);
        const Data p(*file);
        const uint32_t n = std::min(p.u32(12), 20000u);
        File waving;
        if (f.cloths > 0 && f.cloths != kNoFile) waving = g.file(f.cloths);
        size_t cloth = 0;
        std::map<int, std::vector<StageStrip>> shapes;
        const auto shapeOf = [&](int key, const Data& from, size_t at) -> const std::vector<StageStrip>& {
            const auto i = shapes.find(key);
            if (i != shapes.end()) return i->second;
            std::vector<StageStrip>& s = shapes[key];
            try { pieces(from, at, s); } catch (const Fault&) { s.clear(); ++out.left; }
            return s;
        };
        for (uint32_t i = 0; i < n; ++i) {
            const size_t r = 16 + 0xA0 * size_t(i);
            float m[16];
            for (size_t k = 0; k < 16; ++k) m[k] = p.f32(r + 4 * k);
            const int model = p.u16(r + 0x8C), kind = p.u8(r + 0x94);
            const bool waves = (p.u32(r + 0x90) & 8) != 0;
            const size_t mine = cloth;
            cloth += waves;
            if ((kind >= 3 && kind <= 6) || p.u8(r + 0x97) == 3 || (kind == 1 && p.u8(r + 0x95) == 5)) continue; // not there until something happens (0x148100)
            const uint32_t at = size_t(model) * 16 < d.u32(0) ? d.u32(16 * size_t(model)) : 0;
            if (at && at < d.n) { strips(shapeOf(model, d, at), m); ++out.things; }
            if (waves && waving && mine < 400) strips(shapeOf(100000 + int(mine), *waving, Data(*waving).u32(0x54 * mine + 8)), m);
        }
    }
    // Water: the same surface twice, each time running its own way, half to be seen through (0x179E30).
    void water(const Data& d)
    {
        if (f.water <= 0 || f.water == kNoFile) return;
        const File file = g.file(f.water);
        const Data w(*file);
        std::vector<StageStrip> s;
        for (const uint32_t at : listed(d, 2, true)) {
            s.clear();
            try {
                pieces(d, at + 48, s, true);
                const size_t set = 8 + 0x44 * size_t(std::min(d.u32(at + 4), 64u));
                for (size_t pass = 0; pass < 2; ++pass) {
                    const size_t r = set + 4 + 32 * pass;
                    if (r + 32 > w.n) continue;
                    const float du = w.f32(r + 12), dv = w.f32(r + 16), strength = std::clamp(w.f32(r + 28), 0.0f, 1.0f);
                    for (const StageStrip& strip : s) {
                        const Cut c = cutFor(strip.material);
                        std::vector<StageCorner>& to = soup[{3 + int(pass), c.number, du * c.times[0], dv * c.times[1], strength}];
                        for (const uint32_t k : trianglesOf(strip)) { const StagePoint& v = strip.points[k]; to.push_back(corner(v.at, v.colour, v.colour[3], v.uv, c)); }
                    }
                }
            } catch (const Fault&) { ++out.left; }
        }
    }
    // Everything in squares of 100 m, so that what is not in sight need not be drawn.
    void squares()
    {
        for (const auto& [key, s] : soup) {
            const auto& [layer, picture, du, dv, alpha] = key;
            std::vector<std::pair<int, uint32_t>> order(s.size() / 3);
            for (size_t t = 0; t < order.size(); ++t) order[t] = {int(std::floor((s[t * 3].at[0] + s[t * 3 + 1].at[0] + s[t * 3 + 2].at[0]) / 300)) * 1000 + int(std::floor((s[t * 3].at[2] + s[t * 3 + 1].at[2] + s[t * 3 + 2].at[2]) / 300)), uint32_t(t)};
            std::sort(order.begin(), order.end());
            for (size_t a = 0; a < order.size();) {
                Batch b{picture, layer, uint32_t(out.corners.size()), 0, {1e30f, 1e30f, 1e30f}, {-1e30f, -1e30f, -1e30f}, du, dv, alpha};
                size_t e = a;
                for (; e < order.size() && order[e].first == order[a].first; ++e) for (size_t k = size_t(order[e].second) * 3; k < size_t(order[e].second) * 3 + 3; ++k) {
                    for (int x = 0; x < 3; ++x) { b.min[x] = std::min(b.min[x], s[k].at[x]); b.max[x] = std::max(b.max[x], s[k].at[x]); }
                    out.corners.push_back(s[k]);
                }
                b.count = uint32_t(e - a) * 3; a = e;
                out.batches.push_back(b);
            }
        }
        soup.clear();
    }
    // A band of clouds; above it the plain colour of its upper edge.
    void sky()
    {
        out.top = {0.3f, 0.4f, 0.5f};
        if (f.sky <= 0 || f.sky == kNoFile) return;
        const File file = g.file(f.sky);
        const Data d(*file);
        const Tim t = tim2(d, 0);
        const Bytes all = dotsOf(d, t, 0);
        if (t.w < 512 || t.h < 128) return;
        // The upper left of the sheet goes round once, 256 dots; the lines the game shows of it are 5 to 127.
        double sum[3]{};
        for (size_t x = 0; x < 256; ++x) for (size_t e = 0; e < 3; ++e) sum[e] += all[(5 * size_t(t.w) + x) * 4 + e];
        out.top = {float(sum[0] / 256 / 255), float(sum[1] / 256 / 255), float(sum[2] / 256 / 255)};
        const int first[2] = {0, 0}, size[2] = {256, 128};
        out.sky.push_back({"sky", 256, 128, false, true, false, cut(all, int(t.w), int(t.h), first, size)});
    }
};

// ---------------------------------------------------------------- on the graphics card
struct Stage {
    unsigned int vao = 0, vbo = 0;
    std::vector<Texture2D> textures, sky;
    std::shared_ptr<StageData> data; // (kept: it is what gets extracted)
    bool loaded = false;
};
inline void unload(Stage& s)
{
    for (const auto& t : s.textures) UnloadTexture(t);
    for (const auto& t : s.sky) UnloadTexture(t);
    if (s.vbo) rlUnloadVertexBuffer(s.vbo);
    if (s.vao) rlUnloadVertexArray(s.vao);
    s = {};
}
inline bool load(Stage& s, std::shared_ptr<StageData> d)
{
    unload(s);
    s.data = std::move(d);
    if (!s.data || s.data->corners.empty()) return false;
    for (const StageDots& p : s.data->pictures) { Bytes dots = p.dots; s.textures.push_back(makeTexture(dots, p.width, p.height, p.clampU, p.clampV, true, p.clear)); }
    for (const StageDots& p : s.data->sky) { Bytes dots = p.dots; s.sky.push_back(makeTexture(dots, p.width, p.height, p.clampU, p.clampV, false, false)); }
    s.vao = rlLoadVertexArray();
    rlEnableVertexArray(s.vao);
    s.vbo = rlLoadVertexBuffer(s.data->corners.data(), int(s.data->corners.size() * sizeof(StageCorner)), false);
    rlSetVertexAttribute(0, 3, RL_FLOAT, false, 24, 0); rlEnableVertexAttribute(0);
    rlSetVertexAttribute(1, 2, RL_FLOAT, false, 24, 12); rlEnableVertexAttribute(1);
    rlSetVertexAttribute(2, 4, RL_UNSIGNED_BYTE, true, 24, 20); rlEnableVertexAttribute(2);
    rlDisableVertexArray();
    return s.loaded = true;
}

constexpr const char* kWorldVs = R"(#version 330
layout(location = 0) in vec3 position; layout(location = 1) in vec2 uv; layout(location = 2) in vec4 color;
uniform mat4 viewProjection; uniform vec2 scroll; uniform vec3 eye;
out vec2 at; out vec4 tint; out float away; invariant gl_Position;
void main() { gl_Position = viewProjection * vec4(position, 1.0); at = uv + scroll; tint = color * (255.0 / 128.0); away = distance(position, eye); })";
// The game's graphics chip: picture x colour / 128, at most white. Dots that are see-through are not drawn.
constexpr const char* kWorldFs = R"(#version 330
in vec2 at; in vec4 tint; in float away; out vec4 result;
uniform sampler2D picture; uniform float alpha, light; uniform vec4 fog; uniform float fogFar; uniform int edges;
void main() {
    vec4 t = texture(picture, at);
    vec3 c = min(t.rgb * tint.rgb, vec3(1.0)) * light;
    if (fog.a > 0.0) c = mix(c, fog.rgb * light, clamp((away - fog.a) / (fogFar - fog.a), 0.0, 1.0));
    c = min(c, vec3(1.0));
    if (edges == 2) { result = vec4(c, t.a * min(tint.a, 1.0) * alpha); return; } // blended over what is there
    // Leaves far away: their averaged pictures get thinner and thinner; this keeps about as much of them as there is near by.
    vec2 texels = at * vec2(textureSize(picture, 0)), dx = dFdx(texels), dy = dFdy(texels);
    float a = t.a * (1.0 + max(0.0, 0.5 * log2(max(dot(dx, dx), dot(dy, dy)))) * 0.25);
    if (edges == 1 ? a >= 0.5 || a < 0.03 : a < 0.5) discard; // edges: only the soft rims of leaves, blended over what is behind them
    result = vec4(c, edges == 1 ? a * alpha : alpha);
})";
constexpr const char* kSkyVs = R"(#version 330
layout(location = 0) in vec3 position; out vec2 screen;
void main() { screen = position.xy; gl_Position = vec4(position.xy, 1.0, 1.0); })";
// The game's sky is a band of clouds behind everything, above it one colour, below it the fog's. Here it stands around the stage, from the horizon to 38 degrees.
constexpr const char* kSkyFs = R"(#version 330
in vec2 screen; out vec4 result;
uniform sampler2D a; uniform int kind; uniform vec3 right, up, forward, fogColor, topColor; uniform vec2 lens; uniform float light, drift;
void main() {
    // The game slides the picture behind the view (0x13CA50): a turn is 256 dots, a view 48.6 of its lines, with line 104 in the middle when one looks straight
    // ahead. Over it lies the fog's colour, from nothing at line 80 to all of it at line 104 (0x13C900).
    vec3 way = normalize(forward + right * screen.x * lens.x + up * screen.y * lens.y);
    float line = 104.0 - 62.0 * asin(clamp(way.y, -1.0, 1.0)), turn = atan(way.x, -way.z) / 6.2831853 + drift;
    vec3 color = mix(topColor, textureLod(a, vec2(turn, line / 128.0), 0.0).rgb, kind == 0 ? 0.0 : smoothstep(5.0, 12.0, line));
    result = vec4(min(mix(color, fogColor, clamp((line - 80.0) / 24.0, 0.0, 1.0)) * light, vec3(1.0)), 1.0);
})";

struct Shaders {
    Shader world{}, sky{};
    int viewProjection, scroll, eye, alpha, light, fog, fogFar, edges;
    int right, up, forward, fogColor, topColor, lens, skyLight, drift, kind, picture;
    unsigned int quad = 0, quadBuffer = 0;
    void load()
    {
        world = LoadShaderFromMemory(kWorldVs, kWorldFs);
        sky = LoadShaderFromMemory(kSkyVs, kSkyFs);
        const auto w = [&](const char* n) { return GetShaderLocation(world, n); };
        const auto s = [&](const char* n) { return GetShaderLocation(sky, n); };
        viewProjection = w("viewProjection"); scroll = w("scroll"); eye = w("eye"); alpha = w("alpha"); light = w("light"); fog = w("fog"); fogFar = w("fogFar"); edges = w("edges");
        right = s("right"); up = s("up"); forward = s("forward"); fogColor = s("fogColor"); topColor = s("topColor");
        lens = s("lens"); skyLight = s("light"); drift = s("drift"); kind = s("kind"); picture = s("a");
        const float corners[9] = {-1, -1, 0, 3, -1, 0, -1, 3, 0};
        quad = rlLoadVertexArray();
        rlEnableVertexArray(quad);
        quadBuffer = rlLoadVertexBuffer(corners, sizeof(corners), false);
        rlSetVertexAttribute(0, 3, RL_FLOAT, false, 0, 0);
        rlEnableVertexAttribute(0);
        rlDisableVertexArray();
    }
};

// ---------------------------------------------------------------- the camera
struct View {
    Vector3 eye{};
    float pitch = -0.55f, yaw = 0.785f; // yaw 0 looks at the far (south) side, as the game's
    Vector3 speed{};
    Vector3 forward() const { return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)}; }
    Vector3 right() const { return {std::cos(yaw), 0, std::sin(yaw)}; }
    Vector3 up() const { return Vector3CrossProduct(right(), forward()); }
};
inline float sizeOf(const StageData& d) { return std::max({d.high[0] - d.low[0], d.high[2] - d.low[2], 100.0f}); }
inline View startView(const StageData& d) // from a corner, over the whole field
{
    const float s = sizeOf(d);
    View v;
    v.eye = {(d.low[0] + d.high[0]) / 2 - s * 0.60f, (d.low[1] + d.high[1]) / 2 + s * 0.40f, (d.low[2] + d.high[2]) / 2 + s * 0.60f};
    return v;
}
inline View topView(const StageData& d) { View v; v.eye = {(d.low[0] + d.high[0]) / 2, d.high[1] + sizeOf(d) * 1.35f, (d.low[2] + d.high[2]) / 2 - 0.001f}; v.pitch = -1.5607f; v.yaw = 0; return v; }
struct Look { bool fog = false; float light = 1.0f, lens = 45.0f; }; // lens: degrees from top to bottom

inline void drawStage(const Stage& s, const Shaders& sh, const View& v, const Look& look, double time, int width, int height)
{
    const float fovY = look.lens * DEG2RAD, aspect = float(width) / float(std::max(height, 1));
    // Close things must not be cut when standing among them, far ones must not flicker when looking from high up.
    const float nearest = std::clamp(std::fabs(v.eye.y - s.data->low[1]) * 0.02f, 0.25f, 6.0f), farthest = 3500.0f;
    const Matrix projection = MatrixPerspective(fovY, aspect, nearest, farthest);
    const Matrix all = MatrixMultiply(MatrixLookAt(v.eye, Vector3Add(v.eye, v.forward()), v.up()), projection);
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();

    rlDisableDepthTest(); rlDisableDepthMask(); rlDisableColorBlend();
    rlEnableShader(sh.sky.id);
    const Vector3 r = v.right(), u = v.up(), f = v.forward();
    const Vector2 lens{std::tan(fovY / 2) * aspect, std::tan(fovY / 2)};
    const auto set3 = [](int at, Vector3 value) { rlSetUniform(at, &value, RL_SHADER_UNIFORM_VEC3, 1); };
    set3(sh.right, r); set3(sh.up, u); set3(sh.forward, f); set3(sh.fogColor, s.data->fog); set3(sh.topColor, s.data->top);
    rlSetUniform(sh.lens, &lens, RL_SHADER_UNIFORM_VEC2, 1);
    rlSetUniform(sh.skyLight, &look.light, RL_SHADER_UNIFORM_FLOAT, 1);
    const float drift = float(std::fmod(time * 60.0 * 0.0011519173 / 2 / 6.2831853, 1.0));
    rlSetUniform(sh.drift, &drift, RL_SHADER_UNIFORM_FLOAT, 1);
    const int kind = s.sky.empty() ? 0 : 1, slot = 0;
    rlSetUniform(sh.kind, &kind, RL_SHADER_UNIFORM_INT, 1);
    if (kind) { rlActiveTextureSlot(0); rlEnableTexture(s.sky[0].id); rlSetUniform(sh.picture, &slot, RL_SHADER_UNIFORM_INT, 1); }
    rlEnableVertexArray(sh.quad);
    rlDrawVertexArray(0, 3);
    rlDisableTexture();

    rlEnableDepthTest(); rlEnableDepthMask();
    rlEnableShader(sh.world.id);
    rlSetUniformMatrix(sh.viewProjection, all);
    set3(sh.eye, v.eye);
    rlSetUniform(sh.light, &look.light, RL_SHADER_UNIFORM_FLOAT, 1);
    // The game's fog lies 70 to 80 m away; from high up that would hide the whole stage, so it moves back as one climbs.
    const float lift = std::max(0.0f, v.eye.y - s.data->low[1] - 20.0f) * 2.2f, fogEnd = 80.0f + lift * 1.3f;
    const Vector4 fog{s.data->fog.x, s.data->fog.y, s.data->fog.z, look.fog ? 70.0f + lift : 0.0f};
    rlSetUniform(sh.fog, &fog, RL_SHADER_UNIFORM_VEC4, 1);
    rlSetUniform(sh.fogFar, &fogEnd, RL_SHADER_UNIFORM_FLOAT, 1);
    rlEnableVertexArray(s.vao);
    // The four sides of the view, as planes through the eye.
    const Vector3 sides[4] = {Vector3Add(Vector3Scale(f, lens.x), r), Vector3Subtract(Vector3Scale(f, lens.x), r), Vector3Add(Vector3Scale(f, lens.y), u), Vector3Subtract(Vector3Scale(f, lens.y), u)};
    const auto seen = [&](const Batch& b) {
        for (const Vector3& n : sides) {
            const Vector3 p{(n.x > 0 ? b.max[0] : b.min[0]) - v.eye.x, (n.y > 0 ? b.max[1] : b.min[1]) - v.eye.y, (n.z > 0 ? b.max[2] : b.min[2]) - v.eye.z};
            if (Vector3DotProduct(n, p) < 0) return false;
        }
        return true;
    };
    int texture = -1;
    // Solid things, the pictures blended over them, things with holes, water's two surfaces, the soft rims of the holes.
    for (const auto& [layer, edges] : {std::pair{0, 0}, {1, 0}, {2, 2}, {3, 2}, {4, 2}, {1, 1}}) {
        if (edges) { rlEnableColorBlend(); rlSetBlendMode(RL_BLEND_ALPHA); rlEnableShader(sh.world.id); rlDisableDepthMask(); }
        rlSetUniform(sh.edges, &edges, RL_SHADER_UNIFORM_INT, 1);
        for (const Batch& b : s.data->batches) {
            if (b.layer != layer || !seen(b) || size_t(b.texture) >= s.textures.size()) continue;
            if (texture != b.texture) { rlActiveTextureSlot(0); rlEnableTexture(s.textures[size_t(texture = b.texture)].id); }
            const Vector2 scroll{float(std::fmod(time * 60.0 * double(b.scrollU), 1.0)), float(std::fmod(time * 60.0 * double(b.scrollV), 1.0))};
            rlSetUniform(sh.scroll, &scroll, RL_SHADER_UNIFORM_VEC2, 1);
            rlSetUniform(sh.alpha, &b.alpha, RL_SHADER_UNIFORM_FLOAT, 1);
            rlDrawVertexArray(int(b.first), int(b.count));
        }
    }
    rlEnableDepthMask();
    rlDisableVertexArray(); rlDisableTexture(); rlDisableShader();
    rlDisableDepthTest(); rlEnableColorBlend(); rlSetBlendMode(RL_BLEND_ALPHA); rlEnableBackfaceCulling();
}
