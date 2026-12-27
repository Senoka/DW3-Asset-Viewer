// Everything but the stages: who and what there is (read from the game's own tables on the person's disc), and how it is drawn, with the game's own
// movements. Part of viewer.cpp.
#pragma once
#include "stage.h"
#include "words.h"
#include "objects.h"

#include <deque>
#include <set>
#include <sstream>

struct PictureInfo { int file; uint32_t at; uint64_t clamp; uint32_t width, height, palettes, step; uint8_t wrapU, wrapV, clear; float times[2], plus[2]; int cut[2], size[2]; }; // step: tables for one set of colours
struct Move { std::string name; uint16_t number; uint8_t group; int mount, steed; int file, index; }; // mount: 0 on foot, 1 horse, 2 elephant; steed: what it does meanwhile
struct MoveSet { int body = -1, style = -1, animal = 0; bool ready = false; std::vector<Move> moves; };
struct Style { std::string name; int set, right, left; };
struct ModelInfo { enum Kind { File, Object, Flat } kind; int a, b, apart; }; // the file; the stage and the number in it; the file and the picture in it
struct Thing {
    enum Kind { Person, Animal, Weapon, Item, Object, Flat } kind = Object;
    int category = 0;
    std::string name, about;
    int model = -1;
    std::vector<int> skins; // the files of its pictures: one for each costume
    int colour = 0;
    float hip = 1;
    std::vector<Style> styles;
    bool upright() const { return kind == Weapon; } // stood on its end
    bool flat() const { return kind == Flat; }
};
struct Category { std::string key, name; int cover = -1, count = 0; };

// ---------------------------------------------------------------- places and turns, as the game has them: v' = v * M
struct Place { float m[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}}; };
inline Place operator*(const Place& a, const Place& b)
{
    Place r;
    for (int i = 0; i < 4; ++i) for (int k = 0; k < 3; ++k) r.m[i][k] = a.m[i][0] * b.m[0][k] + a.m[i][1] * b.m[1][k] + a.m[i][2] * b.m[2][k] + (i == 3 ? b.m[3][k] : 0.0f);
    return r;
}
inline Place turned(const float* r, const float* move) // X first, then Y, then Z
{
    const float sx = std::sin(r[0]), cx = std::cos(r[0]), sy = std::sin(r[1]), cy = std::cos(r[1]), sz = std::sin(r[2]), cz = std::cos(r[2]);
    const Place x{{{1, 0, 0}, {0, cx, sx}, {0, -sx, cx}, {0, 0, 0}}}, y{{{cy, 0, -sy}, {0, 1, 0}, {sy, 0, cy}, {0, 0, 0}}}, z{{{cz, sz, 0}, {-sz, cz, 0}, {0, 0, 1}, {move[0], move[1], move[2]}}};
    return x * y * z;
}
// From the game's space (up is -y, 100 units) to the viewer's, for things whose corners are already in the viewer's.
inline Matrix seen(const Place& p)
{
    const float f[3] = {1, -1, -1};
    const auto v = [&](int i, int k) { return p.m[i][k] * f[i] * f[k]; };
    Matrix r = MatrixIdentity();
    r.m0 = v(0, 0); r.m4 = v(1, 0); r.m8 = v(2, 0); r.m12 = p.m[3][0] / 100;
    r.m1 = v(0, 1); r.m5 = v(1, 1); r.m9 = v(2, 1); r.m13 = -p.m[3][1] / 100;
    r.m2 = v(0, 2); r.m6 = v(1, 2); r.m10 = v(2, 2); r.m14 = -p.m[3][2] / 100;
    return r;
}

// ---------------------------------------------------------------- the game's motions: a file of them, one of them, a moment of it
inline std::vector<Data> motions(const Data& d)
{
    std::vector<Data> out;
    const uint32_t n = d.u32(0);
    if (n > 4000) throw Fault("The movements could not be read.");
    size_t at = (4 + 4 * size_t(n) + 15) / 16 * 16;
    for (uint32_t i = 0; i < n; ++i) { const uint32_t size = d.u32(4 + 4 * size_t(i)); out.push_back(size > 12 && at + size <= d.n ? d.part(at, size) : Data{}); at += size & ~3u; }
    return out;
}
inline uint32_t moveFrames(const Bytes& b) { uint32_t n[3]{}; if (b.size() >= 12) std::memcpy(n, b.data(), 12); return n[2]; }
// Channels {bone | axis << 8 | floats a key << 13 | keys << 18}; a key {end frame, a, b, c, d}: a s^3 + b s^2 + c s + d.
inline void sampleMove(const Bytes& b, float t, std::vector<std::array<float, 6>>& pose, float hip)
{
    uint32_t channels = 0;
    if (b.size() < 12) return;
    std::memcpy(&channels, b.data() + 4, 4);
    size_t at = 12;
    for (uint32_t c = 0; c < channels && at + 4 <= b.size(); ++c) {
        uint32_t w = 0;
        std::memcpy(&w, b.data() + at, 4); at += 4;
        const uint32_t bone = w & 255, axis = w >> 8 & 31, wide = w >> 13 & 7, keys = w >> 18;
        const size_t bytes = size_t(wide) * keys * 4;
        if (at + bytes > b.size()) return;
        const auto key = [&](uint32_t k, uint32_t i) { float f = 0; std::memcpy(&f, b.data() + at + (size_t(k) * wide + i) * 4, 4); return f; };
        float value = wide && keys ? key(0, 0) : 0.0f; // (no numbers: nought)
        if (wide == 5 && keys) {
            uint32_t k = 0;
            while (k + 1 < keys && key(k, 0) <= t) ++k;
            const float from = k ? key(k - 1, 0) : 0.0f, end = key(k, 0), s = end != from ? std::min((t - from) / (end - from), 1.0f) : 0.0f;
            value = ((key(k, 1) * s + key(k, 2)) * s + key(k, 3)) * s + key(k, 4);
        }
        if (bone < pose.size() && axis < 6) pose[bone][axis] = bone == 0 && axis == 4 ? value * hip : value;
        at += bytes;
    }
}

// ---------------------------------------------------------------- what there is
class Library {
public:
    const Game* game = nullptr;
    std::vector<Category> categories;
    std::vector<Thing> things;
    std::vector<ModelInfo> models;
    std::vector<MoveSet> sets;
    std::deque<PictureInfo> pictures; // the ones looked at so far
    int bow = -1, arrow = -1, horse = -1, elephant = -1, horseSet = -1, elephantSet = -1;
    static constexpr int kHorseSkin = 222, kElephantSkin = 226, kWeaponSheet = 541, kFifthSheet = 2044, kJoinedSheet = 9999, kItemSheet = 1448, kCommonMoves = 540;

    void build(const Game& g)
    {
        *this = Library{};
        game = &g;
        for (const CategoryName& c : kCategories) if (g.first.ready() || std::string(c.key) != "first") categories.push_back({c.key, c.name, -1, 0});
        weapons(); people(); animals(); itemsAndObjects(); flats();
        for (size_t i = 0; i < things.size(); ++i) { Category& c = categories[size_t(things[i].category)]; ++c.count; if (c.cover < 0 || (things[i].name == coverOf(c.key) && things[size_t(c.cover)].name != things[i].name)) c.cover = int(i); }
    }

    // ---- pictures
    // The pictures in a file, one after the other.
    const std::vector<uint32_t>& picturesIn(int file)
    {
        const auto have = places.find(file);
        if (have != places.end()) return have->second;
        std::vector<uint32_t> at;
        if (file == kJoinedSheet) return places[file] = {0};
        const File f = game->file(file);
        const Data d(*f);
        if (d.n > 0xA0 && d.u32(0) == kTm3) at.push_back(0);
        else for (size_t o = 0; o + 64 <= d.n;) {
            if (d.u32(o) != kTim2) { o += 4; continue; }
            try { const Tim t = tim2(d, o); at.push_back(uint32_t(o)); o = std::max(o + 64, (t.end + 3) & ~size_t(3)); } catch (const Fault&) { o += 4; }
        }
        return places[file] = at;
    }
    int picture(int file, uint32_t at, uint64_t clamp)
    {
        const std::tuple key{file, at, clamp};
        if (const auto i = known.find(key); i != known.end()) return i->second;
        const File f = game->file(file == kJoinedSheet ? kWeaponSheet : file);
        const Data d(*f);
        Tim t = d.u32(at) == kTm3 ? tm3(d) : tim2(d, at);
        if (file == kJoinedSheet) t.h = 640;
        if (isSky(file)) t.tables = 1;
        PictureInfo p{file, at, clamp, 0, 0, t.tables, t.people && t.each == 0x1070 ? 4u : file == kItemSheet ? t.tables : 1u, 0, 0, 0, {1, 1}, {0, 0}, {0, 0}, {0, 0}};
        cutOut(int(t.w), int(t.h), clamp, p.cut, p.size, p.times, p.plus, p.wrapU, p.wrapV);
        if (file == kJoinedSheet) { p.times[1] = 1024.0f / 640; p.wrapV = 0; }
        p.width = uint32_t(p.size[0]); p.height = uint32_t(p.size[1]);
        pictures.push_back(p);
        const int which = int(pictures.size()) - 1;
        known[key] = which;
        const Bytes dots = pixels(which, 0);
        for (size_t k = 3; k < dots.size() && !pictures.back().clear; k += 4) pictures.back().clear = dots[k] < 250;
        return which;
    }
    // The skies: five parts on one sheet, each with colours of its own (0x13CA50): clear, clouded, the strip at the horizon, the sun or moon, its glow.
    static bool isSky(int file) { return file >= 1489 && file <= 1511; }
    // The small maps lie on the disc with their lowest row first, as the ground does; the game shows them the other way up, and so does the viewer.
    static bool isMap(int file) { return (file >= 1424 && file <= 1447) || (file >= kOtherDisc + 1511 && file <= kOtherDisc + 1534); }
    static Bytes skySheet(const Data& d, const Tim& t)
    {
        Bytes all[5], out(512 * 256 * 4);
        for (uint32_t k = 0; k < 5; ++k) all[k] = dotsOf(d, t, k);
        for (size_t y = 0; y < 256; ++y) for (size_t x = 0; x < 512; ++x) {
            const int part = x >= 384 ? (y < 128 ? 3 : 4) : x >= 304 && x < 312 ? 2 : y < 128 ? 0 : 1;
            std::memcpy(&out[(y * 512 + x) * 4], &all[part][(y * 512 + x) * 4], 4);
        }
        return out;
    }
    // A picture with one of its tables of colours, as RGBA.
    Bytes pixels(int which, int palette) const
    {
        const PictureInfo& p = pictures[size_t(which)];
        if (p.file == kJoinedSheet) { // the game lays the fifth weapons' sheet right below the others' (0x1956F0): one picture, 1024 lines high, of which 640 are there
            Bytes out;
            for (const int part : {kWeaponSheet, kFifthSheet}) { const File f = game->file(part); const Data d(*f); const Bytes b = dotsOf(d, tim2(d, 0), 0); out.insert(out.end(), b.begin(), b.end()); }
            if (out.size() != 256 * 640 * 4) throw Fault("The weapons' picture is not as expected.");
            return out;
        }
        const File f = game->file(p.file);
        const Data d(*f);
        const Tim t = d.u32(p.at) == kTm3 ? tm3(d) : tim2(d, p.at);
        if (isSky(p.file) && t.w == 512 && t.h == 256 && t.tables == 5) return skySheet(d, t);
        Bytes dots = ::cut(dotsOf(d, t, uint32_t(std::max(palette, 0))), int(t.w), int(t.h), p.cut, p.size);
        if (isMap(p.file)) for (size_t row = size_t(p.width) * 4, y = 0; y < p.height / 2; ++y) std::swap_ranges(&dots[y * row], &dots[y * row] + row, &dots[(p.height - 1 - y) * row]);
        return dots;
    }
    Texture2D texture(int which, int palette, bool smooth) const
    {
        if (which < 0 || size_t(which) >= pictures.size()) return {};
        const PictureInfo& p = pictures[size_t(which)];
        Bytes dots = pixels(which, palette);
        return makeTexture(dots, int(p.width), int(p.height), p.wrapU != 0, p.wrapV != 0, smooth, p.clear != 0);
    }
    // The picture of a weapon: the fifth ones use the two sheets joined.
    int sheetOf(int model) const { const int f = model < 0 ? 0 : models[size_t(model)].a; return f > kFifthSheet && f <= kFifthSheet + 41 ? kJoinedSheet : kWeaponSheet; }
    static void spread(Bytes& a, int w, int h) { ::spread(a, w, h); }

    // ---- models
    // The shape of a model; its parts' pictures are entered with `skin`, the file of its pictures (stages' things have their own).
    Shape shape(int number, int skin)
    {
        const ModelInfo& m = models[size_t(number)];
        Shape s;
        if (m.kind == ModelInfo::Object) return object(m.a, m.b);
        if (m.kind == ModelInfo::Flat) { // a picture, stood up in space: a dot is a centimetre
            const std::vector<uint32_t>& all = picturesIn(m.a);
            if (size_t(m.b) >= all.size()) throw Fault("A picture of the game is missing.");
            const int p = picture(m.a, all[size_t(m.b)], 5);
            const float w = float(pictures[size_t(p)].width) / 200, h = float(pictures[size_t(p)].height) / 100;
            s.parts.push_back({p, 0, 5, 0, 6, 0, 0, 1, 5});
            for (int i = 0; i < 4; ++i) s.corners.push_back({{i & 1 ? w : -w, i & 2 ? h : 0, 0}, {i & 1 ? 1.0f : 0.0f, i & 2 ? 0.0f : 1.0f}, {0, 0, 1}, {128, 128, 128, 128}});
            s.indices = {0, 1, 2, 2, 1, 3};
            return s;
        }
        const File f = game->file(m.a);
        s = model(*f, m.apart);
        fit(s, skin);
        return s;
    }
    // Enters the pictures of another costume.
    void fit(Shape& s, int skin)
    {
        std::vector<uint8_t> done(s.skin.size() + s.corners.size());
        for (Part& p : s.parts) {
            p.picture = picture(skin, picturesIn(skin).at(0), p.clamp);
            const PictureInfo& i = pictures[size_t(p.picture)];
            p.layer = i.clear ? 1 : 0;
            for (uint32_t k = p.first; k < p.first + p.count; ++k) {
                const uint32_t c = s.indices[k];
                if (done[c]) continue;
                done[c] = 1;
                float* uv = s.skin.empty() ? s.corners[c].uv : s.skin[c].uv;
                for (int e = 0; e < 2; ++e) uv[e] = uv[e] * i.times[e] + i.plus[e];
            }
        }
    }

    // ---- movements
    const MoveSet& moves(int set)
    {
        MoveSet& s = sets[size_t(set)];
        if (!s.ready) { s.ready = true; s.animal ? animalMoves(s) : personMoves(s); }
        return s;
    }
    Bytes motion(const Move& m) const
    {
        const File f = game->file(m.file);
        const std::vector<Data> all = motions(*f);
        if (size_t(m.index) >= all.size() || !all[size_t(m.index)].n) return {};
        return Bytes(all[size_t(m.index)].p, all[size_t(m.index)].p + all[size_t(m.index)].n);
    }

private:
    std::map<int, std::vector<uint32_t>> places;
    std::map<std::tuple<int, uint32_t, uint64_t>, int> known;
    struct Held { int right = -1, left = -1; };
    std::map<int, int> weaponModel; // the game's number of a weapon's model -> ours

    static const char* coverOf(const std::string& key) { for (const CategoryName& c : kCategories) if (key == c.key) return c.cover; return ""; }
    int category(const char* key) const { for (size_t i = 0; i < categories.size(); ++i) if (categories[i].key == key) return int(i); return 0; }
    int addModel(ModelInfo m) { models.push_back(m); return int(models.size()) - 1; }
    const Disc& disc() const { return game->xtreme; }

    // ---- the game's tables
    struct Body { std::array<uint16_t, 12> file; float hip; };
    Body body(int n) const
    {
        const Data row = disc().memory(0x24B170 + 0x110 * uint32_t(n), 0x110);
        Body b{};
        for (size_t i = 0; i < 12; ++i) b.file[i] = row.u16(0xF4 + 2 * i);
        b.hip = row.f32(0xE8);
        return b;
    }
    struct Fighting { uint16_t body, moves, list, blows; std::array<int, 5> weapon; };
    Fighting fighting(int style) const
    {
        const Data r = disc().memory(0x28AEC0 + 18 * uint32_t(style), 18);
        return {r.u16(2), r.u16(6), r.u16(8), r.u16(10), {r.u8(12), r.u8(13), r.u8(14), r.u8(15), r.u16(16)}};
    }
    // What a weapon puts into the hands (0x115220).
    uint32_t record(int weapon) const { return 0x283270 + 0x40 * uint32_t(weapon <= 0x58 ? weapon : weapon <= 0x81 ? weapon - 41 : weapon - 0x29); }
    int modelOf(int m)
    {
        const auto have = weaponModel.find(m);
        if (have != weaponModel.end()) return have->second;
        const int file = int(disc().word(0x283070 + 4 * uint32_t(m > 0x56 ? m - 9 : m)));
        return weaponModel[m] = file >= 3015 ? -1 : addModel({ModelInfo::File, file, 0, 4});
    }
    Held held(int weapon)
    {
        const Data r = disc().memory(record(weapon), 0x40);
        const int m = r.u16(0x38), hand = r.u8(0x3A), flags = r.u16(0x34);
        const int one = modelOf(m);
        if (hand == 1) return {-1, one};
        if (hand == 3) return {one, one};
        if (hand == 4) return {one, modelOf(flags & 0x100 ? 0x31 : flags & 0x200 ? 0x4E : 0x30)};
        return {one, -1};
    }
    std::string weaponName(int weapon) const { return weapon < 171 ? disc().text(disc().word(0x253080 + 4 * uint32_t(weapon))) : weapon == 171 ? "Bow" : "Crossbow"; }
    std::string personName(int n) const { return disc().text(disc().word(0x252930 + 4 * uint32_t(n))); }

    // ---- the catalogue
    std::map<std::pair<int, int>, int> setOf;
    int setFor(int who, int style)
    {
        const auto key = std::pair(who, style);
        if (const auto i = setOf.find(key); i != setOf.end()) return i->second;
        sets.push_back({who, style, 0, false, {}});
        return setOf[key] = int(sets.size()) - 1;
    }
    Style styleWith(int who, int style, int weapon) { const Held h = held(weapon); return {weaponName(weapon), setFor(who, style), h.right, h.left}; }
    float hipOf(int who, int style) const { const float own = body(who).hip, made = body(fighting(style).body).hip; return made > 1 && own > 1 ? own / made : 1.0f; }

    void weapons()
    {
        const int c = category("weapons");
        std::map<int, int> of; // model -> its thing
        for (int w = 0; w < 173; ++w) {
            const Data r = disc().memory(record(w), 0x40);
            const int m = r.u16(0x38), number = modelOf(m);
            if (number < 0) continue;
            std::string about;
            if (w >= 48 && w < 171) { const int officer = w < 89 ? w - 48 : w < 130 ? w - 89 : w - 130; about = personName(officer) + (w < 89 ? ", third" : w < 130 ? ", fourth" : ", fifth"); }
            if (const auto i = of.find(m); i != of.end()) { Thing& t = things[size_t(i->second)]; if (t.name.find(weaponName(w)) == std::string::npos) t.name += ", " + weaponName(w); if (w >= 89) t.about += " and fourth"; continue; }
            of[m] = int(things.size());
            add(Thing::Weapon, c, weaponName(w), about, number, {sheetOf(number)});
        }
        const char* const more[][2] = {{"Shield 1", ""}, {"Shield 2", ""}, {"Shield 3", ""}, {"Arrow", ""}};
        const int numbers[] = {0x30, 0x31, 0x4E, 86};
        for (size_t i = 0; i < std::size(numbers); ++i) if (!of.count(numbers[i]) && modelOf(numbers[i]) >= 0) { of[numbers[i]] = int(things.size()); add(Thing::Weapon, c, more[i][0], more[i][1], modelOf(numbers[i]), {kWeaponSheet}); }
        bow = modelOf(disc().memory(record(171), 0x40).u16(0x38)); arrow = modelOf(86);
    }
    Thing& add(Thing::Kind kind, int c, const std::string& name, const std::string& about, int model, std::vector<int> skins)
    {
        Thing t;
        t.kind = kind; t.category = c; t.name = name; t.about = about; t.model = model; t.skins = std::move(skins);
        things.push_back(std::move(t));
        return things.back();
    }
    std::map<int, int> bodyModel;
    int modelOfBody(int n) { if (const auto i = bodyModel.find(n); i != bodyModel.end()) return i->second; return bodyModel[n] = addModel({ModelInfo::File, body(n).file[0], 0, 4}); }
    std::vector<int> skinsOf(int n) const { const Body b = body(n); std::vector<int> s{b.file[2]}; if (b.file[3] != b.file[2] && b.file[3] < 3015) s.push_back(b.file[3]); return s; }
    void people()
    {
        struct Row { int name, body, colour, style, weapon; };
        std::vector<Row> rows;
        for (uint32_t i = 0; i < 404; ++i) { const Data r = disc().memory(0x253B80 + 15 * i, 15); rows.push_back({r.u8(0), r.u8(2), r.u8(3), r.u8(4), r.u8(13)}); }
        for (int i = 0; i < 41; ++i) {
            const int style = rows[size_t(i)].style;
            Thing& t = add(Thing::Person, category("officers"), personName(i), "", modelOfBody(i), skinsOf(i));
            const int at = int(things.size()) - 1;
            t.hip = hipOf(i, style);
            const Fighting f = fighting(style);
            std::vector<Style> all;
            for (const int k : {2, 3, 4, 0, 1}) all.push_back(styleWith(i, style, k == 2 ? 48 + i : k == 3 ? 89 + i : k == 4 ? 130 + i : f.weapon[size_t(k)])); // his own first
            all.erase(all.begin() + 1); // (the fourth looks as the third)
            things[size_t(at)].styles = all;
        }
        for (int i = 57; i < 59; ++i) { // two more bodies, with the movements of Lu Bu and Sun Shang Xiang
            const int style = i == 57 ? 12 : 13;
            add(Thing::Person, category("officers"), personName(style) + ", other outfit", "", modelOfBody(i), skinsOf(i)).hip = hipOf(i, style);
            const int at = int(things.size()) - 1;
            const Style s = styleWith(i, style, 48 + style);
            things[size_t(at)].styles = {s};
        }
        for (size_t i = 44; i < 229; ++i) {
            const Row& r = rows[i];
            if (!r.name || r.body > 58) continue;
            const int at = int(things.size());
            add(Thing::Person, category("generals"), personName(r.name), "", modelOfBody(r.body), skinsOf(r.body));
            things[size_t(at)].hip = hipOf(r.body, r.style); things[size_t(at)].colour = r.colour;
            const Fighting f = fighting(r.style);
            if (r.weapon != 255) things[size_t(at)].styles.push_back(styleWith(r.body, r.style, r.weapon));
            else for (const int k : {0, 1}) { const Style s = styleWith(r.body, r.style, f.weapon[size_t(k)]); things[size_t(at)].styles.push_back(s); }
        }
        std::map<std::pair<std::string, int>, std::pair<int, std::set<int>>> troops;
        for (size_t i = 229; i < 404; ++i) {
            const Row& r = rows[i];
            if (!r.name || r.body < 41 || r.body > 56) continue;
            const std::string name = personName(r.name);
            const auto key = std::pair(name, r.body);
            if (!troops.count(key)) {
                troops[key] = {int(things.size()), {}};
                add(Thing::Person, category("soldiers"), name, "", modelOfBody(r.body), skinsOf(r.body));
                things.back().colour = r.colour; things.back().hip = hipOf(r.body, r.style);
            }
            auto& [at, have] = troops[key];
            if (!have.insert(r.style).second) continue;
            const Style s = styleWith(r.body, r.style, fighting(r.style).weapon[0]);
            things[size_t(at)].styles.push_back(s);
        }
    }
    void animals()
    {
        const int c = category("horses");
        sets.push_back({-1, -1, 1, false, {}}); horseSet = int(sets.size()) - 1;
        sets.push_back({-1, -1, 2, false, {}}); elephantSet = int(sets.size()) - 1;
        horse = addModel({ModelInfo::File, 228, 0, 4}); elephant = addModel({ModelInfo::File, 229, 0, 4});
        for (int i = 0; i < 4; ++i) add(Thing::Animal, c, i ? "Horse " + std::to_string(i + 1) : "Horse", "", horse, {kHorseSkin + i}).styles = {{"", horseSet, -1, -1}};
        add(Thing::Animal, c, "Elephant", "", elephant, {kElephantSkin}).styles = {{"", elephantSet, -1, -1}};
        add(Thing::Animal, c, "Elephant 2", "", addModel({ModelInfo::File, 230, 0, 4}), {kElephantSkin + 1}).styles = {{"", elephantSet, -1, -1}};
    }
    void itemsAndObjects()
    {
        const int items = category("items");
        for (int i = 0; i < 25; ++i) add(Thing::Item, items, kItemNames[i], "", addModel({ModelInfo::File, 1449 + i, 0, 1}), {kItemSheet});
        for (const ObjectName& o : kObjects) add(Thing::Object, category(o.category), o.name, stageName(o.stage), addModel({ModelInfo::Object, o.stage, o.number, 0}), {});
        for (const int f : {235, 236}) add(Thing::Object, category("things"), f == 235 ? "Carriage" : "Carriage, wheels", "", addModel({ModelInfo::File, f, 0, 4}), {237});
    }
    // "@person3|, portrait": what a picture shows, read from the game. After the | stand the words that follow the name, by turns.
    std::string wordsOf(const std::string& rule, int i, int file)
    {
        if (rule == "@skin") return skinName(file);
        const size_t bar = rule.find('|'), digit = rule.find_first_of("0123456789");
        std::vector<std::string> after(1);
        for (size_t k = bar + 1; k < rule.size(); ++k) if (rule[k] == ';') after.emplace_back(); else after.back() += rule[k];
        const int turns = int(after.size()), n = std::atoi(rule.c_str() + digit) + i / turns;
        const std::string kind = rule.substr(1, digit - 1);
        std::string name;
        if (kind == "person") name = personName(n);
        else if (kind == "stage") name = stageName(n);
        else if (kind == "xtreme") { name = kXtreme[n]; int before = 0, all = 0; for (int k = 0; k < int(std::size(kXtreme)); ++k) if (name == kXtreme[k]) { ++all; before += k <= n; } name += all > 1 ? ", Xtreme " + std::to_string(before) : ", Xtreme"; }
        else if (kind == "item") name = disc().text(disc().word(0x252EE0 + 4 * uint32_t(n)));
        else if (kind == "weapon") name = n < 48 ? weaponName(n) : n < 89 ? weaponName(n) + ", " + weaponName(n + 41) : weaponName(n + 41); // (0x1C2CB0)
        return name + after[size_t(i % turns)];
    }
    // The people's pictures: the table of the bodies says whose they are. 6 to 62 are the same in the common form.
    std::string skinName(int file) const
    {
        const auto whose = [&](int b) { return b < 41 ? personName(b) : b > 56 ? personName(b - 45) + ", other outfit" : "Soldier " + std::to_string(b - 40); };
        if (file <= 62) return whose(file - 6) + ", skin, single file";
        for (int b = 0; b < 59; ++b) {
            const Body body = this->body(b);
            for (size_t k = 2; k < 6; ++k) if (body.file[k] == file) return whose(b) + (k & 1 ? ", second skin" : ", skin") + (k > 3 ? ", small" : "");
        }
        return "Skin " + std::to_string(file);
    }
    void flats()
    {
        for (const PictureName& p : kPictures) {
            if (p.file >= kOtherDisc && !game->first.ready()) continue;
            const int c = category(p.category);
            for (int i = p.first; i <= p.last; ++i) {
                std::string name = p.name;
                if (name[0] == '@') name = wordsOf(name, i - p.first, p.file); // (these stand in the order of the people, stages, ...)
                else if (p.last > p.first) name += " " + std::to_string(i - p.first + 1);
                add(Thing::Flat, c, name, "", addModel({ModelInfo::Flat, p.file, i, 0}), {});
            }
        }
    }
public:
    std::string stageName(int stage) const { return disc().text(disc().word(0x252700 + 4 * (68 + uint32_t(stage)))); }
private:

    // ---- a thing of a stage
    Shape object(int stage, int number)
    {
        const StageFiles files(*game, stage, 0);
        const File meshes = game->file(files.objects);
        const Data d(*meshes);
        std::vector<StageStrip> strips;
        pieces(d, d.u32(16 * size_t(number)), strips);
        const File textures = game->file(files.textures), materials = game->file(files.materials);
        const StagePictures of(*textures, *materials);
        Shape s;
        s.normals = false;
        std::map<int, std::vector<uint32_t>> by;
        for (const StageStrip& strip : strips) {
            const StagePictures::Look look = of.material(strip.material);
            const int p = picture(files.textures, look.at, look.clamp);
            const PictureInfo& i = pictures[size_t(p)];
            const uint32_t base = uint32_t(s.corners.size());
            for (const StagePoint& v : strip.points) {
                Corner c{};
                c.at[0] = v.at[0] / 100; c.at[1] = -v.at[1] / 100; c.at[2] = -v.at[2] / 100;
                for (int e = 0; e < 2; ++e) c.uv[e] = v.uv[e] * i.times[e] + i.plus[e];
                for (int e = 0; e < 3; ++e) c.colour[e] = shade(v.colour[e]);
                c.colour[3] = 128;
                s.corners.push_back(c);
            }
            for (const uint32_t k : trianglesOf(strip)) by[p].push_back(base + k);
        }
        for (const auto& [p, t] : by) { s.parts.push_back({p, 0, pictures[size_t(p)].clear ? 1 : 0, uint32_t(s.indices.size()), uint32_t(t.size()), 0, 0, 1, pictures[size_t(p)].clamp}); s.indices.insert(s.indices.end(), t.begin(), t.end()); }
        return s;
    }

    // ---- the movements of a person with a weapon (0x112D90 says from which file each comes), and of the animals
    static std::string plain(const std::string& s) // without the number at its end
    {
        size_t k = s.size();
        while (k && std::isdigit(static_cast<unsigned char>(s[k - 1]))) --k;
        return k && k < s.size() && s[k - 1] == ' ' ? s.substr(0, k - 1) : s;
    }
    void personMoves(MoveSet& s)
    {
        struct Name { int group; std::string name; int order; };
        static const std::map<int, Name> names = [] {
            std::map<int, Name> n;
            for (const MoveName& m : kMoves) {
                std::vector<int> ids;
                std::istringstream in(m.numbers);
                for (std::string w; in >> w;) { const int a = std::stoi(w, nullptr, 16), b = w.size() > 2 ? std::stoi(w.substr(3), nullptr, 16) : a; for (int k = a; k <= b; ++k) ids.push_back(k); }
                for (size_t i = 0; i < ids.size(); ++i) n[ids[i]] = {m.group, ids.size() == 1 ? m.name : std::string(m.name) + " " + std::to_string(i + 1), int(n.size())};
            }
            return n;
        }();
        // What the animal does meanwhile.
        static const std::map<int, int> steeds{{0x50, 3}, {0x51, 4}, {0x52, 5}, {0x53, 6}, {0x54, 7}, {0x56, 10}, {0x57, 8}, {0x58, 9}, {0x5E, 6}, {0x5F, 7}, {0x60, 8}, {0x61, 9}, {0x62, 10}, {0x64, 13}, {0x65, 11}, {0x66, 12}};
        const Body b = body(s.body);
        const Fighting f = fighting(s.style);
        const int list = b.file[6] < 3015 ? b.file[6] : f.list;
        const int from[4] = {f.moves, kCommonMoves, b.file[8] < 3015 ? b.file[8] : -1, b.file[9] < 3015 ? b.file[9] : -1};
        std::array<File, 4> held;
        std::array<std::vector<Data>, 4> have;
        for (size_t i = 0; i < 4; ++i) if (from[i] >= 0) { held[i] = game->file(from[i]); have[i] = motions(*held[i]); }
        const File rows = game->file(list);
        const Data d(*rows);
        struct Entry { int group, order; Move m; };
        std::vector<Entry> all;
        std::set<std::tuple<int, int, int>> seenBefore;
        for (int number = 0; size_t(number) * 16 + 16 <= d.n; ++number) {
            const uint32_t flags = d.u32(size_t(number) * 16), index = d.u32(size_t(number) * 16 + 4);
            if (number && !flags) continue; // (not used)
            const size_t file = flags & 0x100000 ? 1 : flags & 0x200 ? 2 : flags & 0x10000000 ? 3 : 0;
            if (index >= have[file].size() || have[file][index].n < 12 || !have[file][index].u32(4)) continue;
            const bool rides = (flags & 0x8000000) != 0 && number != 0x3D && number != 0x3E;
            const int mount = !rides ? 0 : (number >= 0x5C && number <= 0x66) || number == 0x7E ? 2 : 1;
            const auto way = steeds.find(number);
            if (!seenBefore.insert({int(file), int(index), mount}).second) continue;
            char other[24];
            std::snprintf(other, sizeof(other), "Other move %02X", unsigned(number));
            const auto i = names.find(number);
            const Name name = i != names.end() ? i->second : Name{9, other, 1000 + number};
            all.push_back({name.group, name.order, {name.name, uint16_t(number), uint8_t(name.group), mount, rides && way != steeds.end() ? way->second : 0, from[file], int(index)}});
        }
        std::stable_sort(all.begin(), all.end(), [](const Entry& x, const Entry& y) { return std::pair(x.group == 0 ? 8 : x.group * 1, x.order) < std::pair(y.group == 0 ? 8 : y.group * 1, y.order); });
        std::map<std::pair<int, std::string>, int> many, count;
        for (const Entry& e : all) ++many[{e.group, plain(e.m.name)}];
        for (Entry& e : all) { // numbered anew: movements used twice are listed once
            const std::pair key{e.group, plain(e.m.name)};
            if (e.m.name.rfind("Other", 0) != 0) { const int k = ++count[key]; e.m.name = many[key] == 1 ? key.second : key.second + " " + std::to_string(k); }
            s.moves.push_back(e.m);
        }
    }
    void animalMoves(MoveSet& s)
    {
        const int file = s.animal == 1 ? 231 : 233;
        const File f = game->file(file);
        const std::vector<Data> all = motions(*f);
        const size_t n = s.animal == 1 ? std::size(kHorseMoves) : std::size(kElephantMoves);
        for (size_t i = 0; i < all.size() && i < n; ++i) if (all[i].n) s.moves.push_back({s.animal == 1 ? kHorseMoves[i] : kElephantMoves[i], uint16_t(i), 0, 0, 0, file, int(i)});
    }
};

struct Box {
    Vector3 min{1e9f, 1e9f, 1e9f}, max{-1e9f, -1e9f, -1e9f};
    void add(Vector3 p) { min = Vector3Min(min, p); max = Vector3Max(max, p); }
    bool empty() const { return min.x > max.x; }
};

// ---------------------------------------------------------------- models on the graphics card
constexpr const char* kModelVs = R"(#version 330
layout(location = 0) in vec3 position; layout(location = 1) in vec2 uv; layout(location = 2) in vec3 normal; layout(location = 3) in vec4 color;
uniform mat4 viewProjection, world; uniform vec2 scroll; uniform vec3 toLight; uniform vec2 strength; // strength: all around, from the light
out vec2 at; out vec3 tint;
void main() {
    gl_Position = viewProjection * (world * vec4(position, 1.0));
    vec3 n = mat3(world) * normal; float size = length(n);
    at = uv + scroll; tint = color.rgb * (255.0 / 128.0) * (strength.x + strength.y * max(size > 0.0 ? dot(n / size, toLight) : 0.0, 0.0));
})";
constexpr const char* kModelFs = R"(#version 330
in vec2 at; in vec3 tint; out vec4 result;
uniform sampler2D picture; uniform float alpha; uniform int edges;
void main() {
    vec4 t = texture(picture, at);
    if (edges == 2) { result = vec4(min(t.rgb * tint, vec3(1.0)), t.a * alpha); if (result.a < 0.004) discard; return; } // a picture: everything it has
    vec2 texels = at * vec2(textureSize(picture, 0)), dx = dFdx(texels), dy = dFdy(texels);
    float a = t.a * (1.0 + max(0.0, 0.5 * log2(max(dot(dx, dx), dot(dy, dy)))) * 0.25);
    if (edges == 1 ? a >= 0.5 || a < 0.03 : a < 0.5) discard;
    result = vec4(min(t.rgb * tint, vec3(1.0)), edges == 1 ? a * alpha : alpha);
})";

struct ModelShader {
    Shader shader{};
    int viewProjection = 0, world = 0, scroll = 0, toLight = 0, strength = 0, alpha = 0, edges = 0;
    void load()
    {
        shader = LoadShaderFromMemory(kModelVs, kModelFs);
        const auto at = [&](const char* n) { return GetShaderLocation(shader, n); };
        viewProjection = at("viewProjection"); world = at("world"); scroll = at("scroll"); toLight = at("toLight"); strength = at("strength"); alpha = at("alpha"); edges = at("edges");
    }
};

struct GameModel {
    int which = -1, skinFile = -1;
    Box box;
    std::vector<Bone> bones;
    std::vector<Part> parts;
    std::vector<BoneCorner> skin;
    std::vector<Corner> corners, triangles;
    std::vector<uint32_t> indices;
    bool normals = true;
    float gain = 1; // for things with dark colours of their own
    unsigned int vao = 0, vbo = 0;
    std::vector<Texture2D> textures;
    std::vector<std::array<int, 2>> textureOf; // picture, table of colours
    std::vector<int> partTexture;
    bool sharp = false;

    void unload()
    {
        dropTextures();
        if (vbo) rlUnloadVertexBuffer(vbo);
        if (vao) rlUnloadVertexArray(vao);
        *this = {};
    }
    void dropTextures()
    {
        for (const auto& t : textures) UnloadTexture(t);
        textures.clear(); textureOf.clear(); partTexture.clear();
    }
    void colour(Library& lib, int file, int set)
    {
        dropTextures();
        for (Part& p : parts) {
            if (file >= 0) p.picture = lib.picture(file, lib.picturesIn(file).at(0), p.clamp);
            const PictureInfo& i = lib.pictures[size_t(p.picture)];
            const std::array<int, 2> want{p.picture, set * int(i.step) + p.row % std::max(1, int(i.step))};
            size_t k = 0;
            while (k < textureOf.size() && textureOf[k] != want) ++k;
            if (k == textureOf.size()) { textureOf.push_back(want); textures.push_back(lib.texture(want[0], want[1], p.layer != 5)); if (p.layer == 5) SetTextureFilter(textures.back(), sharp ? TEXTURE_FILTER_POINT : TEXTURE_FILTER_BILINEAR); }
            partTexture.push_back(int(k));
        }
    }
    bool load(Library& lib, int number, int file = -1, int set = 0)
    {
        unload();
        if (number < 0 || size_t(number) >= lib.models.size()) return false;
        Shape s;
        try { s = lib.shape(number, file); } catch (const std::exception&) { return false; }
        if (s.indices.empty()) return false;
        which = number; skinFile = file; normals = s.normals;
        bones = std::move(s.bones); parts = std::move(s.parts); skin = std::move(s.skin); corners = std::move(s.corners); indices = std::move(s.indices);
        if (!skin.empty()) corners.resize(skin.size());
        for (size_t i = 0; i < skin.size(); ++i) { std::memcpy(corners[i].uv, skin[i].uv, 8); std::memset(corners[i].colour, 128, 4); }
        for (const uint32_t i : indices) if (i >= corners.size()) { unload(); return false; }
        for (const Corner& c : corners) box.add({c.at[0], c.at[1], c.at[2]});
        if (!normals) {
            double sum = 0;
            for (const uint32_t i : indices) sum += (corners[i].colour[0] + corners[i].colour[1] + corners[i].colour[2]) / 384.0;
            gain = std::clamp(float(double(indices.size()) / std::max(sum, 1.0)), 1.0f, 2.4f);
        }
        triangles.resize(indices.size());
        for (size_t i = 0; i < indices.size(); ++i) triangles[i] = corners[indices[i]];
        vao = rlLoadVertexArray();
        rlEnableVertexArray(vao);
        vbo = rlLoadVertexBuffer(triangles.data(), int(triangles.size() * sizeof(Corner)), !skin.empty());
        rlSetVertexAttribute(0, 3, RL_FLOAT, false, 36, 0); rlEnableVertexAttribute(0);
        rlSetVertexAttribute(1, 2, RL_FLOAT, false, 36, 12); rlEnableVertexAttribute(1);
        rlSetVertexAttribute(2, 3, RL_FLOAT, false, 36, 20); rlEnableVertexAttribute(2);
        rlSetVertexAttribute(3, 4, RL_UNSIGNED_BYTE, true, 36, 32); rlEnableVertexAttribute(3);
        rlDisableVertexArray();
        colour(lib, file, set);
        return true;
    }
    // The skin on its bones: a corner lies on up to three bones, its places are already multiplied by their weights.
    void bend(const std::vector<Place>& at)
    {
        box = {};
        for (size_t i = 0; i < skin.size(); ++i) {
            const BoneCorner& s = skin[i];
            float p[3]{}, n[3]{};
            for (int b = 0; b < 3; ++b) {
                if (b && s.at[b][3] == 0) continue;
                const Place& w = at[s.bone[b]];
                for (int k = 0; k < 3; ++k) {
                    p[k] += s.at[b][0] * w.m[0][k] + s.at[b][1] * w.m[1][k] + s.at[b][2] * w.m[2][k] + s.at[b][3] * w.m[3][k];
                    n[k] += s.normal[b][0] * w.m[0][k] + s.normal[b][1] * w.m[1][k] + s.normal[b][2] * w.m[2][k];
                }
            }
            Corner& c = corners[i];
            c.at[0] = p[0] / 100; c.at[1] = -p[1] / 100; c.at[2] = -p[2] / 100;
            c.normal[0] = n[0]; c.normal[1] = -n[1]; c.normal[2] = -n[2];
            box.add({c.at[0], c.at[1], c.at[2]});
        }
        for (size_t i = 0; i < indices.size(); ++i) { std::memcpy(triangles[i].at, corners[indices[i]].at, 12); std::memcpy(triangles[i].normal, corners[indices[i]].normal, 12); }
        rlUpdateVertexBuffer(vbo, triangles.data(), int(triangles.size() * sizeof(Corner)), 0);
    }
    void draw(const ModelShader& sh, const Matrix& place, double time, int edges, float light) const
    {
        if (!vao) return;
        // The game's people by day: 0.4 all around + 0.9 from the sun. Things of the stages have the light in their colours; pictures are as they are.
        const bool flat = !parts.empty() && parts[0].layer == 5;
        const Vector2 strength = flat ? Vector2{light, 0} : normals ? Vector2{0.42f * light, 0.9f * light} : Vector2{light * gain, 0};
        rlSetUniform(sh.strength, &strength, RL_SHADER_UNIFORM_VEC2, 1);
        rlSetUniformMatrix(sh.world, place);
        rlEnableVertexArray(vao);
        for (size_t i = 0; i < parts.size(); ++i) {
            const Part& p = parts[i];
            if (edges != 0 ? p.layer != 1 : false) continue;
            const int how = p.layer == 5 ? 2 : edges;
            rlSetUniform(sh.edges, &how, RL_SHADER_UNIFORM_INT, 1);
            if (p.layer == 5) { rlEnableColorBlend(); }
            rlActiveTextureSlot(0); rlEnableTexture(textures[size_t(partTexture[i])].id);
            const Vector2 scroll{float(std::fmod(time * 60.0 * double(p.scrollU), 1.0)), float(std::fmod(time * 60.0 * double(p.scrollV), 1.0))};
            rlSetUniform(sh.scroll, &scroll, RL_SHADER_UNIFORM_VEC2, 1);
            rlSetUniform(sh.alpha, &p.alpha, RL_SHADER_UNIFORM_FLOAT, 1);
            rlDrawVertexArray(int(p.first), int(p.count));
        }
        rlDisableVertexArray();
    }
};

inline std::vector<Place> placeBones(const GameModel& m, const std::vector<std::array<float, 6>>& pose, const Place& base)
{
    const size_t n = m.bones.size();
    std::vector<Place> own(n), out(n);
    std::vector<uint8_t> done(n);
    for (size_t i = 0; i < n; ++i) own[i] = turned(pose[i].data(), pose[i].data() + 3);
    const auto place = [&](auto&& self, size_t i, int depth) -> const Place& { // (parents can come later in the list)
        if (!done[i]) { const int p = m.bones[i].parent; out[i] = own[i] * (p < 0 || size_t(p) >= n || depth > 200 ? base : self(self, size_t(p), depth + 1)); done[i] = 1; }
        return out[i];
    };
    for (size_t i = 0; i < n; ++i) place(place, i, 0);
    return out;
}
inline std::vector<std::array<float, 6>> restPose(const GameModel& m)
{
    std::vector<std::array<float, 6>> p(m.bones.size());
    for (size_t i = 0; i < p.size(); ++i) { std::memcpy(p[i].data(), m.bones[i].turn, 12); std::memcpy(p[i].data() + 3, m.bones[i].move, 12); }
    return p;
}

// ---------------------------------------------------------------- a thing as it is shown: colours, weapon, move, horse
constexpr size_t kSaddle = 2; // the bone of horse and elephant that carries the rider
struct Figure {
    Library* lib = nullptr;
    int thing = -1, colour = 0, style = 0, move = -1; // move: in `moves`; -1: as it was modelled
    bool armed = true;
    double frame = 0, wait = 0;
    GameModel body, right, left, bow, arrow, horse;
    int horseIs = 0; // 1 horse, 2 elephant
    std::vector<const Move*> moves;
    std::vector<std::pair<int, int>> coats; // every costume in every colour: file, set
    Bytes motion, horseMotion, before;
    std::vector<Place> at, horseAt;
    bool loops = true;
    Vector3 root{};

    const Thing& info() const { return lib->things[size_t(thing)]; }
    int colourCount() const { return std::max(1, int(coats.size())); }
    bool people() const { return thing >= 0 && info().kind == Thing::Person; }
    void close() { body.unload(); right.unload(); left.unload(); bow.unload(); arrow.unload(); horse.unload(); horseIs = 0; moves.clear(); coats.clear(); thing = -1; move = -1; }

    bool open(Library& l, int number)
    {
        close();
        lib = &l; thing = number; style = 0; colour = 0; armed = true;
        const Thing& t = info();
        try {
            if (t.flat()) {
                if (!body.load(l, t.model)) return false;
                const PictureInfo& p = l.pictures[size_t(body.parts[0].picture)];
                for (uint32_t i = 0; i < std::min(p.palettes, 512u); ++i) coats.push_back({-1, int(i)});
            } else if (t.skins.empty()) { if (!body.load(l, t.model)) return false; coats.push_back({-1, 0}); }
            else {
                for (const int s : t.skins) {
                    const PictureInfo& p = l.pictures[size_t(l.picture(s, l.picturesIn(s).at(0), 5))];
                    const uint32_t sets = t.kind == Thing::Weapon || t.kind == Thing::Item ? 1 : std::max(1u, p.palettes / p.step);
                    for (uint32_t i = 0; i < sets; ++i) coats.push_back({s, int(i)});
                }
                colour = std::clamp(t.colour, 0, colourCount() - 1);
                if (!body.load(l, t.model, coats[size_t(colour)].first, coats[size_t(colour)].second)) return false;
                if (t.kind == Thing::Item) items();
            }
            setStyle(0);
        } catch (const std::exception&) { return false; }
        return true;
    }
    void items() { colour = 0; } // (each strip of an item names its own table of colours)
    void setColour(int c)
    {
        colour = (c + colourCount()) % colourCount();
        if (body.vao) body.colour(*lib, coats[size_t(colour)].first, coats[size_t(colour)].second);
    }
    void setStyle(int s)
    {
        const Thing& t = info();
        if (t.styles.empty()) { move = -1; return; }
        const int number = move >= 0 ? moves[size_t(move)]->number : 0;
        style = (s + int(t.styles.size())) % int(t.styles.size());
        const Style& st = t.styles[size_t(style)];
        moves.clear();
        for (const Move& m : lib->moves(st.set).moves) moves.push_back(&m);
        if (st.right >= 0) right.load(*lib, st.right, lib->sheetOf(st.right)); else right.unload();
        if (st.left >= 0) left.load(*lib, st.left, lib->sheetOf(st.left)); else left.unload();
        if (moves.empty()) { move = -1; return; }
        int pick = 0;
        for (size_t i = 0; i < moves.size(); ++i) if (moves[i]->number == number) { pick = int(i); break; }
        setMove(pick);
    }
    const Move* find(int number) const { for (const Move* m : moves) if (m->number == number) return m; return nullptr; }
    void setMove(int m)
    {
        move = (m + int(moves.size())) % int(moves.size());
        const Move& mv = *moves[size_t(move)];
        motion = lib->motion(mv);
        // Getting off and falling off begin in the saddle.
        before.clear();
        if (people() && (mv.number == 0x4F || mv.number == 0x3D || mv.number == 0x3E || mv.number == 0x5D)) if (const Move* one = find(mv.number == 0x5D ? 0x5C : 0x4E)) before = lib->motion(*one);
        frame = wait = 0;
        if (mv.mount) {
            if (horseIs != mv.mount) { horse.load(*lib, mv.mount == 1 ? lib->horse : lib->elephant, mv.mount == 1 ? Library::kHorseSkin : Library::kElephantSkin); horseIs = mv.mount; }
            const std::vector<Move>& all = lib->moves(mv.mount == 1 ? lib->horseSet : lib->elephantSet).moves;
            horseMotion = lib->motion(all[std::min(size_t(mv.steed), all.size() - 1)]);
        }
        if (people() && isAiming(mv.number)) { if (!bow.vao) bow.load(*lib, lib->bow, Library::kWeaponSheet); if (!arrow.vao) arrow.load(*lib, lib->arrow, Library::kWeaponSheet); }
        // Does the last frame lead back to the first? Then it goes round and round, else it rests a moment at its end.
        pose(float(std::max(1u, moveFrames(motion)) - 1));
        const std::vector<Place> end = at;
        pose(0);
        float apart = 0;
        for (size_t i = 0; i < std::min<size_t>(34, at.size()); ++i) for (int k = 0; k < 3; ++k) apart = std::max(apart, std::fabs(end[i].m[3][k] - at[i].m[3][k]));
        loops = apart < 9.0f;
    }
    bool rides() const { return move >= 0 && moves[size_t(move)]->mount != 0 && horse.vao; }
    // For an arrow (its tip is at +x): from one hand through the other, whatever the hand's own turn.
    static Place fromTo(const Place& a, const Place& b)
    {
        const Vector3 from{a.m[3][0], a.m[3][1], a.m[3][2]}, way = Vector3Normalize(Vector3Subtract({b.m[3][0], b.m[3][1], b.m[3][2]}, from));
        const Vector3 y = Vector3Normalize(Vector3CrossProduct({0, 0.6f, 0.8f}, way)), z = Vector3CrossProduct(way, y);
        return {{{way.x, way.y, way.z}, {y.x, y.y, y.z}, {z.x, z.y, z.z}, {from.x, from.y, from.z}}};
    }
    static bool isAiming(int number) { return number >= 0x40 && number <= 0x4B; }
    int number() const { return move < 0 ? -1 : moves[size_t(move)]->number; }
    bool aims() const { return people() && isAiming(number()) && bow.vao && !info().styles.empty(); }
    bool ownBow() const { return info().styles[size_t(style)].left == lib->bow && lib->bow >= 0; } // everybody else is given a bow for these moves
    bool arrowOn() const { return aims() && arrow.vao && (number() == 0x41 || (number() == 0x4B && ownBow())); }
    void advance(double dt)
    {
        if (move < 0) return;
        const double length = std::max(1u, moveFrames(motion));
        if (wait > 0) { wait -= dt; if (wait <= 0) frame = 0; return; }
        frame += dt * 60.0;
        if (loops) { if (frame >= length) frame = std::fmod(frame, length); }
        else if (frame >= length - 1) { frame = length - 1; wait = 0.5; }
    }
    // Every bone's own turn and place at a moment: his, and his horse's when he rides.
    void locals(float t, std::vector<std::array<float, 6>>& p, std::vector<std::array<float, 6>>& h) const
    {
        p = restPose(body); h.clear();
        if (move < 0) return;
        if (rides()) {
            h = restPose(horse);
            const int m = moves[size_t(move)]->steed;
            const bool once = horseIs == 1 ? m >= 3 && m != 7 && m < 10 : m >= 4 && m != 7 && m != 10 && m < 13; // setting off, turning, stopping, rearing up: the last frame stays; all others go round
            const float length = float(std::max(1u, moveFrames(horseMotion)));
            sampleMove(horseMotion, once ? std::min(t, length - 1) : std::fmod(t, length), h, 1.0f);
        }
        if (!before.empty()) sampleMove(before, 0, p, info().hip);
        sampleMove(motion, t, p, people() ? info().hip : 1.0f);
    }
    void pose(float t)
    {
        if (body.skin.empty()) return;
        std::vector<std::array<float, 6>> p, h;
        locals(t, p, h);
        Place base;
        if (!h.empty()) { horseAt = placeBones(horse, h, {}); horse.bend(horseAt); base = horseAt[kSaddle]; } // the rider's root hangs on the saddle
        at = placeBones(body, p, base);
        body.bend(at);
        root = {at[0].m[3][0] / 100, -at[0].m[3][1] / 100, -at[0].m[3][2] / 100};
    }
    // Everything drawn, with its place.
    template <class F> void each(F&& f)
    {
        if (!body.vao) return;
        f(body, thing >= 0 && info().upright() ? MatrixRotateZ(PI / 2) : MatrixIdentity());
        if (move >= 0 && people() && at.size() > 33) {
            if (arrowOn() && armed) f(arrow, seen(ownBow() ? at[32] : fromTo(at[32], at[33])));
            if (aims() && !ownBow()) { if (armed) f(bow, seen(at[33])); }
            else if (armed) { if (right.vao) f(right, seen(at[32])); if (left.vao) f(left, seen(at[33])); }
            if (rides()) f(horse, MatrixIdentity());
        }
    }
    Box box(bool weapons)
    {
        Box b;
        each([&](const GameModel& m, const Matrix& w) {
            if (!weapons && &m != &body && &m != &horse) return;
            for (int i = 0; i < 8; ++i) b.add(Vector3Transform({i & 1 ? m.box.max.x : m.box.min.x, i & 2 ? m.box.max.y : m.box.min.y, i & 4 ? m.box.max.z : m.box.min.z}, w));
        });
        return b;
    }
    void draw(const ModelShader& sh, const Matrix& viewProjection, Vector3 toLight, double time, float light)
    {
        rlDrawRenderBatchActive();
        rlDisableBackfaceCulling(); rlEnableDepthTest(); rlEnableDepthMask();
        rlEnableShader(sh.shader.id);
        rlSetUniformMatrix(sh.viewProjection, viewProjection);
        rlSetUniform(sh.toLight, &toLight, RL_SHADER_UNIFORM_VEC3, 1);
        for (int edges = 0; edges < 2; ++edges) {
            if (edges || info().flat()) { rlEnableColorBlend(); if (edges) rlDisableDepthMask(); rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_ONE, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD, RL_FUNC_ADD); rlSetBlendMode(RL_BLEND_CUSTOM_SEPARATE); rlEnableShader(sh.shader.id); } // (changing the mode switches the shader off)
            else rlDisableColorBlend();
            each([&](const GameModel& m, const Matrix& w) { m.draw(sh, w, time, edges, light); });
        }
        rlEnableDepthMask(); rlDisableTexture(); rlDisableShader();
        rlDisableDepthTest(); rlEnableColorBlend(); rlSetBlendMode(RL_BLEND_ALPHA); rlEnableBackfaceCulling();
    }
};
