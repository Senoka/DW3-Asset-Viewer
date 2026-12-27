// What is shown, gathered so that it can be written in formats other programs read (writers.h, rigwriters.h). Part of viewer.cpp.
// Everything here is in the viewer's space: y up, 1 = one metre, people look along +z.
#pragma once
#include "library.h"

#include <functional>

namespace take {
struct Picture { std::string name; int w = 0, h = 0; std::vector<uint8_t> dots; bool clampU = false, clampV = false, clear = false; };
struct Look { int picture = 0, kind = 0; float alpha = 1; }; // kind: 0 solid, 1 with holes, 2 see-through
struct Corner { float at[3], normal[3], uv[2], colour[4]; uint16_t bone[4]; float weight[4]; }; // the last colour: how solid; the strongest bone first
static_assert(sizeof(Corner) == 72);
struct Part { int look = 0; std::vector<Corner> corners; std::vector<uint32_t> index; };
struct Mesh { std::string name; bool normals = true, colours = false; std::vector<Part> parts; };
using Key = std::array<float, 7>; // turns about x, then y, then z (radians); place; size
struct Joint { std::string name; int parent = -1; Key rest{}; Place at; }; // at: where it is at rest
struct Clip { std::string name; uint32_t frames = 0; std::vector<Key> keys; }; // 60 a second; keys: frame * joints + joint
struct Scene {
    std::string name;
    std::vector<Picture> pictures;
    std::vector<Look> looks;
    std::vector<Mesh> meshes;
    std::vector<Joint> joints; // parents come first
    std::vector<Clip> clips;
};
enum class Moves { None, This, All };
constexpr float kGone = 0.0001f; // the size of a thing that is not there in a move

// ---------------------------------------------------------------- corners, each kept once
class Welder {
public:
    explicit Welder(Part& p) : part(p) {}
    void add(const Corner& c)
    {
        if ((part.corners.size() + 1) * 2 > table.size()) grow();
        size_t i = hash(c) & (table.size() - 1);
        while (table[i] != kNone && std::memcmp(&part.corners[table[i]], &c, sizeof(c)) != 0) i = (i + 1) & (table.size() - 1);
        if (table[i] == kNone) { table[i] = uint32_t(part.corners.size()); part.corners.push_back(c); }
        part.index.push_back(table[i]);
    }

private:
    static constexpr uint32_t kNone = 0xFFFFFFFF;
    Part& part;
    std::vector<uint32_t> table;
    static size_t hash(const Corner& c)
    {
        uint64_t h = 1469598103934665603ull;
        uint32_t w[18];
        std::memcpy(w, &c, sizeof(w));
        for (const uint32_t x : w) { h ^= x; h *= 1099511628211ull; h ^= h >> 29; }
        return size_t(h);
    }
    void grow()
    {
        table.assign(std::max<size_t>(1024, table.size() * 2), kNone);
        for (size_t k = 0; k < part.corners.size(); ++k) { size_t i = hash(part.corners[k]) & (table.size() - 1); while (table[i] != kNone) i = (i + 1) & (table.size() - 1); table[i] = uint32_t(k); }
    }
};
enum class Facing { ByNormals, TurnRound };
// The game draws both sides of everything, so many triangles have their front inside. Other programs hide the back: here every front looks outside.
inline void triangle(Welder& to, std::array<Corner, 3> t, Facing facing)
{
    const auto v = [&](int i) { return Vector3{t[size_t(i)].at[0], t[size_t(i)].at[1], t[size_t(i)].at[2]}; };
    const Vector3 n = Vector3CrossProduct(Vector3Subtract(v(1), v(0)), Vector3Subtract(v(2), v(0)));
    if (n.x == 0 && n.y == 0 && n.z == 0) return;
    float with = 0;
    for (const Corner& c : t) with += n.x * c.normal[0] + n.y * c.normal[1] + n.z * c.normal[2];
    if (facing == Facing::TurnRound || with < 0) std::swap(t[1], t[2]);
    for (Corner& c : t) { for (float& f : c.at) f += 0.0f; for (float& f : c.normal) f += 0.0f; to.add(c); } // (+ 0: never "-0")
}
inline void setNormal(Corner& c, Vector3 n)
{
    const float size = Vector3Length(n);
    if (size < 1e-6f) n = {0, 1, 0}; else n = Vector3Scale(n, 1 / size);
    c.normal[0] = n.x; c.normal[1] = n.y; c.normal[2] = n.z;
}

// ---------------------------------------------------------------- pictures
inline Picture picture(const Library& lib, int which, int palette, bool neighbours)
{
    const PictureInfo& i = lib.pictures[size_t(which)];
    Picture p;
    p.w = int(i.width); p.h = int(i.height); p.clampU = i.wrapU != 0; p.clampV = i.wrapV != 0;
    p.dots = lib.pixels(which, palette);
    for (size_t k = 3; k < p.dots.size() && !p.clear; k += 4) p.clear = p.dots[k] < 128;
    if (neighbours && p.clear) Library::spread(p.dots, p.w, p.h);
    return p;
}
class Looks {
public:
    Looks(Scene& s, const Library& l) : scene(s), lib(l) {}
    int of(const GameModel& m, size_t part)
    {
        const std::array<int, 2> key = m.textureOf[size_t(m.partTexture[part])];
        size_t p = std::find(have.begin(), have.end(), key) - have.begin();
        if (p == have.size()) { have.push_back(key); scene.pictures.push_back(picture(lib, key[0], key[1], true)); scene.pictures.back().name = std::to_string(have.size()); }
        const float alpha = m.parts[part].alpha;
        const int kind = alpha < 0.99f || (scene.pictures[p].clear && m.parts[part].layer == 5) ? 2 : scene.pictures[p].clear ? 1 : 0;
        for (size_t i = 0; i < scene.looks.size(); ++i) if (scene.looks[i].picture == int(p) && scene.looks[i].kind == kind && scene.looks[i].alpha == alpha) return int(i);
        scene.looks.push_back({int(p), kind, alpha});
        return int(scene.looks.size()) - 1;
    }

private:
    Scene& scene;
    const Library& lib;
    std::vector<std::array<int, 2>> have;
};
// The pictures painted on a figure (or the picture itself), as they are.
inline std::vector<Picture> pictures(Figure& f)
{
    std::vector<Picture> out;
    std::vector<std::array<int, 2>> done;
    f.each([&](const GameModel& m, const Matrix&) {
        for (const auto& k : m.textureOf) if (std::find(done.begin(), done.end(), k) == done.end()) { done.push_back(k); out.push_back(picture(*f.lib, k[0], k[1], false)); out.back().name = std::to_string(done.size()); }
    });
    return out;
}

// ---------------------------------------------------------------- shapes
// How far a model's own dark colours may be lifted without losing their shading. (The viewer shows such models under a stronger light.)
inline float lift(const GameModel& m)
{
    if (m.gain <= 1.0f || !m.skin.empty()) return 1.0f;
    std::vector<uint8_t> all;
    for (const ::Corner& c : m.triangles) all.push_back(std::max({c.colour[0], c.colour[1], c.colour[2]}));
    if (all.empty()) return 1.0f;
    const auto high = all.begin() + std::ptrdiff_t(double(all.size() - 1) * 0.98);
    std::nth_element(all.begin(), high, all.end());
    return std::clamp(128.0f / float(std::max<uint8_t>(*high, 1)), 1.0f, m.gain);
}
// `corner(i, c)` gives place, normal and bones of the i-th corner of the model's triangles.
template <class F> Mesh shape(const std::string& name, const GameModel& m, Looks& looks, F&& corner)
{
    Mesh mesh;
    mesh.name = name; mesh.normals = m.normals;
    const float up = lift(m);
    std::vector<std::vector<size_t>> of; // the model's parts, by their look
    std::vector<int> look;
    for (size_t i = 0; i < m.parts.size(); ++i) {
        const int l = looks.of(m, i);
        const size_t k = size_t(std::find(look.begin(), look.end(), l) - look.begin());
        if (k == look.size()) { look.push_back(l); of.emplace_back(); }
        of[k].push_back(i);
    }
    for (size_t k = 0; k < look.size(); ++k) {
        Part part;
        part.look = look[k];
        Welder to(part);
        for (const size_t i : of[k]) for (uint32_t c = m.parts[i].first; c + 3 <= m.parts[i].first + m.parts[i].count; c += 3) {
            std::array<Corner, 3> t{};
            for (uint32_t e = 0; e < 3; ++e) {
                const ::Corner& from = m.triangles[c + e];
                Corner& to3 = t[e];
                for (int x = 0; x < 3; ++x) { to3.colour[x] = std::min(float(from.colour[x]) / 128.0f * up, 1.0f); mesh.colours |= to3.colour[x] < 0.995f; }
                to3.uv[0] = from.uv[0]; to3.uv[1] = from.uv[1]; to3.colour[3] = 1;
                corner(size_t(c + e), to3);
            }
            triangle(to, t, m.normals ? Facing::ByNormals : Facing::TurnRound);
        }
        if (!part.index.empty()) mesh.parts.push_back(std::move(part));
    }
    return mesh;
}
// Everything as it stands at this moment, each thing in its place.
inline Scene posed(Figure& f)
{
    Scene s;
    s.name = f.info().name;
    Looks looks(s, *f.lib);
    f.each([&](const GameModel& m, const Matrix& w) {
        const char* name = &m == &f.right ? "weapon right" : &m == &f.left ? "weapon left" : &m == &f.bow ? "bow" : &m == &f.arrow ? "arrow" : &m == &f.horse ? "horse" : f.info().flat() ? "picture" : f.people() ? "body" : "model";
        const Vector3 zero = Vector3Transform({0, 0, 0}, w);
        Mesh mesh = shape(name, m, looks, [&](size_t i, Corner& c) {
            const ::Corner& from = m.triangles[i];
            const Vector3 p = Vector3Transform({from.at[0], from.at[1], from.at[2]}, w), n = Vector3Subtract(Vector3Transform({from.normal[0], from.normal[1], from.normal[2]}, w), zero);
            c.at[0] = p.x; c.at[1] = p.y; c.at[2] = p.z;
            setNormal(c, n);
        });
        if (!mesh.parts.empty()) s.meshes.push_back(std::move(mesh));
    });
    return s;
}

// ---------------------------------------------------------------- with bones and moves
inline Key toViewer(const std::array<float, 6>& p) { return {p[0], -p[1], -p[2], p[3] / 100, -p[4] / 100, -p[5] / 100, 1}; }
inline Place toViewer(const Place& p)
{
    static constexpr float f[3] = {1, -1, -1};
    Place r;
    for (int i = 0; i < 4; ++i) for (int k = 0; k < 3; ++k) r.m[i][k] = i < 3 ? p.m[i][k] * f[i] * f[k] : p.m[i][k] * f[k] / 100;
    return r;
}
inline Place inverse(const Place& p) // (of a turn and a place)
{
    Place r;
    for (int i = 0; i < 3; ++i) for (int k = 0; k < 3; ++k) r.m[i][k] = p.m[k][i];
    for (int k = 0; k < 3; ++k) r.m[3][k] = -(p.m[3][0] * r.m[0][k] + p.m[3][1] * r.m[1][k] + p.m[3][2] * r.m[2][k]);
    return r;
}
// The three turns of a place; of the two ways to say it, the one nearer to `near`.
inline Key turnsOf(const Place& p, const Key* near)
{
    const auto close = [](float a, float to) { return a + 2 * PI * std::round((to - a) / (2 * PI)); };
    const float a = std::atan2(p.m[1][2], p.m[2][2]), b = std::asin(std::clamp(-p.m[0][2], -1.0f, 1.0f)), c = std::atan2(p.m[0][1], p.m[0][0]);
    Key r{a, b, c, p.m[3][0], p.m[3][1], p.m[3][2], 1};
    if (!near) return r;
    const Key& n = *near;
    const float one[3] = {close(a, n[0]), close(b, n[1]), close(c, n[2])}, two[3] = {close(a + PI, n[0]), close(PI - b, n[1]), close(c + PI, n[2])};
    const auto far = [&](const float* x) { return std::fabs(x[0] - n[0]) + std::fabs(x[1] - n[1]) + std::fabs(x[2] - n[2]); };
    const float* best = far(one) <= far(two) ? one : two;
    for (size_t i = 0; i < 3; ++i) r[i] = best[i];
    return r;
}
// Names for the moves: the same name twice (on foot and on horseback) gets its group before it.
inline std::vector<std::string> moveNames(const Figure& f, const char* const* groups)
{
    std::vector<std::string> out;
    for (size_t i = 0; i < f.moves.size(); ++i) {
        std::string n = f.moves[i]->name;
        for (size_t k = 0; k < f.moves.size(); ++k) if (k != i && f.moves[k]->name == n) { n = std::string(groups[std::min<int>(f.moves[i]->group, kLastGroup)]) + " - " + n; break; }
        const std::string base = n;
        for (int k = 2; std::find(out.begin(), out.end(), n) != out.end(); ++k) n = base + " " + std::to_string(k);
        out.push_back(n);
    }
    return out;
}
// `sizes`: can the format make a thing vanish in some moves? Else bow and horse are left out when all moves are wanted.
inline Scene rigged(Figure& f, Moves which, const char* const* groups, bool sizes)
{
    if (f.body.skin.empty()) return posed(f);
    Scene s;
    s.name = f.info().name;
    Looks looks(s, *f.lib);
    const int moveWas = f.move;
    const double frameWas = f.frame, waitWas = f.wait;
    std::vector<int> wanted;
    if (f.move >= 0 && which == Moves::This) wanted.push_back(f.move);
    if (f.move >= 0 && which == Moves::All) for (int i = 0; i < int(f.moves.size()); ++i) wanted.push_back(i);

    // What is held in which move.
    enum { Right, Left, Bow, Arrow, Horse, Elephant, Things };
    const GameModel* things[Things] = {&f.right, &f.left, &f.bow, &f.arrow, &f.horse, nullptr}; // (what he rides is one or the other)
    static constexpr const char* names[Things] = {"weapon_right", "weapon_left", "bow", "arrow", "horse", "elephant"};
    using Held = std::array<bool, Things>;
    const auto holds = [&] { Held h{}; f.each([&](const GameModel& m, const Matrix&) { for (int i = 0; i < Things; ++i) if (&m == things[i]) h[size_t(i == Horse && f.horseIs == 2 ? int(Elephant) : i)] = true; }); return h; };
    std::vector<Held> held;
    Held any{};
    for (const int m : wanted) { f.setMove(m); held.push_back(holds()); for (size_t i = 0; i < Things; ++i) any[i] |= held.back()[i]; }
    if (wanted.empty() && f.move >= 0) any = {f.armed && f.right.vao != 0, f.armed && f.left.vao != 0, false, false, false, false};

    if (which == Moves::All && !sizes) any[Bow] = any[Arrow] = any[Horse] = any[Elephant] = false;

    // The skeleton, parents first.
    const auto skeleton = [&](const GameModel& m, const char* before, bool person) {
        const std::vector<std::array<float, 6>> rest = restPose(m);
        std::vector<int> to(m.bones.size(), -1);
        const auto add = [&](auto&& self, size_t i, int depth) -> int {
            if (to[i] >= 0) return to[i];
            const int p = m.bones[i].parent;
            Joint j;
            j.parent = p < 0 || size_t(p) >= m.bones.size() || depth > 100 ? -1 : self(self, size_t(p), depth + 1);
            j.name = std::string(before) + (i < 10 ? "0" : "") + std::to_string(i) + (person && i == 32 ? "_right_hand" : person && i == 33 ? "_left_hand" : "");
            j.rest = toViewer(rest[i]);
            j.at = turned(j.rest.data(), j.rest.data() + 3) * (j.parent < 0 ? Place{} : s.joints[size_t(j.parent)].at);
            s.joints.push_back(j);
            return to[i] = int(s.joints.size()) - 1;
        };
        for (size_t i = 0; i < m.bones.size(); ++i) add(add, i, 0);
        return to;
    };
    const std::vector<int> body = skeleton(f.body, "bone_", f.people());
    std::array<int, Things> joint{-1, -1, -1, -1, -1, -1};
    for (size_t i = 0; i < Horse; ++i) if (any[i] && body.size() > 33) {
        Joint j;
        j.name = names[i]; j.parent = body[i == Right || i == Arrow ? 32 : 33]; j.rest = {0, 0, 0, 0, 0, 0, 1}; j.at = s.joints[size_t(j.parent)].at;
        joint[i] = int(s.joints.size());
        s.joints.push_back(j);
    }
    GameModel animals[2]; // both, for he may ride one in one move and the other in the next
    std::vector<int> mounts[2];
    for (int k = 0; k < 2; ++k) if (any[size_t(Horse + k)]) { animals[k].load(*f.lib, k ? f.lib->elephant : f.lib->horse, k ? Library::kElephantSkin : Library::kHorseSkin); mounts[k] = skeleton(animals[k], k ? "elephant_" : "horse_", false); }

    // The shapes, on the resting skeleton.
    const auto skinned = [&](GameModel& m, const char* name, const std::vector<int>& to) {
        m.bend(placeBones(m, restPose(m), {}));
        s.meshes.push_back(shape(name, m, looks, [&](size_t i, Corner& c) {
            const ::Corner& from = m.triangles[i];
            const BoneCorner& b = m.skin[m.indices[i]];
            std::memcpy(c.at, from.at, 12);
            setNormal(c, {from.normal[0], from.normal[1], from.normal[2]});
            std::array<std::pair<float, int>, 3> on{};
            float sum = 0;
            for (int k = 0; k < 3; ++k) { const float w = std::max(b.at[k][3], 0.0f); on[size_t(k)] = {w, to[b.bone[k]]}; sum += w; }
            std::sort(on.begin(), on.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
            if (sum <= 0) { c.bone[0] = uint16_t(on[0].second); c.weight[0] = 1; return; }
            float left = 1;
            for (size_t k = 0; k < 3; ++k) { const float w = on[k].first / sum; if (w < 0.001f) break; c.bone[k] = uint16_t(on[k].second); c.weight[k] = w; left -= w; }
            c.weight[0] += left; // (all together exactly 1)
        }));
    };
    skinned(f.body, "body", body);
    for (size_t t = 0; t < Horse; ++t) if (joint[t] >= 0) {
        const GameModel& m = *things[t];
        const Place& p = s.joints[size_t(joint[t])].at;
        s.meshes.push_back(shape(names[t], m, looks, [&](size_t i, Corner& c) {
            const ::Corner& from = m.triangles[i];
            float n[3];
            for (int k = 0; k < 3; ++k) {
                c.at[k] = from.at[0] * p.m[0][k] + from.at[1] * p.m[1][k] + from.at[2] * p.m[2][k] + p.m[3][k];
                n[k] = from.normal[0] * p.m[0][k] + from.normal[1] * p.m[1][k] + from.normal[2] * p.m[2][k];
            }
            setNormal(c, {n[0], n[1], n[2]});
            c.bone[0] = uint16_t(joint[t]); c.weight[0] = 1;
        }));
    }
    for (int k = 0; k < 2; ++k) if (!mounts[k].empty()) { skinned(animals[k], names[Horse + k], mounts[k]); animals[k].unload(); }

    // The moves, a key for every bone at each of the game's 60 frames a second.
    const std::vector<std::string> called = moveNames(f, groups);
    const size_t n = s.joints.size();
    for (size_t w = 0; w < wanted.size(); ++w) {
        f.setMove(wanted[w]);
        Clip clip;
        clip.name = called[size_t(wanted[w])];
        clip.frames = std::max(1u, moveFrames(f.motion));
        clip.keys.resize(clip.frames * n);
        std::vector<std::array<float, 6>> p, h;
        for (uint32_t t = 0; t < clip.frames; ++t) {
            Key* now = clip.keys.data() + t * n;
            const Key* last = t ? now - n : nullptr;
            for (size_t i = 0; i < n; ++i) now[i] = s.joints[i].rest;
            f.locals(float(t), p, h);
            Place base;
            if (!h.empty()) base = placeBones(f.horse, h, {})[kSaddle];
            const std::vector<Place> at = placeBones(f.body, p, base);
            for (size_t i = 0; i < body.size(); ++i) {
                const size_t j = size_t(body[i]);
                now[j] = h.empty() || s.joints[j].parent >= 0 ? toViewer(p[i]) : turnsOf(toViewer(at[i]), last ? last + j : nullptr); // (on horseback his root goes with the saddle)
            }
            const std::vector<int>& horse = mounts[f.horseIs == 2 ? 1 : 0];
            for (size_t i = 0; i < std::min(horse.size(), h.size()); ++i) now[size_t(horse[i])] = toViewer(h[i]);
            if (joint[Arrow] >= 0 && held[w][Arrow] && !f.ownBow()) { const size_t j = size_t(joint[Arrow]); now[j] = turnsOf(toViewer(Figure::fromTo(at[32], at[33]) * inverse(at[32])), last ? last + j : nullptr); }
            for (size_t i = 0; i < Horse; ++i) if (joint[i] >= 0 && !held[w][i]) now[size_t(joint[i])][6] = kGone;
            for (size_t k = 0; k < 2; ++k) if (!held[w][Horse + k]) for (const int j : mounts[k]) if (s.joints[size_t(j)].parent < 0) now[size_t(j)][6] = kGone;
        }
        s.clips.push_back(std::move(clip));
    }
    if (moveWas >= 0) f.setMove(moveWas);
    f.frame = frameWas; f.wait = waitWas;
    f.pose(float(f.frame));
    return s;
}

// ---------------------------------------------------------------- a stage
// `blends`: can the format say for every corner how solid it is? The pictures that are blended over the ground need that; else they stay away.
inline void stage(const StageData& d, const std::string& name, Scene& s, bool blends)
{
    s.name = name;
    for (const StageDots& p : d.pictures) {
        s.pictures.push_back({p.name, p.width, p.height, p.dots, p.clampU, p.clampV, false});
        Picture& q = s.pictures.back();
        for (size_t k = 3; k < q.dots.size() && !q.clear; k += 4) q.clear = q.dots[k] < 128;
        if (q.clear) spread(q.dots, q.w, q.h);
    }
    static constexpr const char* names[3] = {"stage", "blended", "water"};
    for (int which = 0; which < 3; ++which) {
        if (which == 1 && !blends) continue;
        Mesh mesh;
        mesh.name = names[which]; mesh.normals = false; mesh.colours = true;
        std::vector<int> of(d.batches.size(), -1);
        std::map<int, size_t> partOf;
        for (size_t i = 0; i < d.batches.size(); ++i) { // all of one look together
            const Batch& b = d.batches[i];
            if ((b.layer < 2 ? 0 : b.layer == 2 ? 1 : 2) != which || size_t(b.texture) >= s.pictures.size()) continue;
            const Look look{b.texture, which ? 2 : s.pictures[size_t(b.texture)].clear ? 1 : 0, b.alpha};
            size_t k = 0;
            while (k < s.looks.size() && !(s.looks[k].picture == look.picture && s.looks[k].kind == look.kind && s.looks[k].alpha == look.alpha)) ++k;
            if (k == s.looks.size()) s.looks.push_back(look);
            if (!partOf.count(int(k))) { partOf[int(k)] = mesh.parts.size(); mesh.parts.emplace_back(); mesh.parts.back().look = int(k); }
            of[i] = int(partOf[int(k)]);
        }
        std::vector<Welder> to;
        for (Part& p : mesh.parts) to.emplace_back(p);
        for (size_t i = 0; i < d.batches.size(); ++i) if (of[i] >= 0) for (uint32_t c = d.batches[i].first; c + 3 <= d.batches[i].first + d.batches[i].count; c += 3) {
            std::array<Corner, 3> t{};
            for (uint32_t e = 0; e < 3; ++e) {
                const StageCorner& v = d.corners[c + e];
                std::memcpy(t[e].at, v.at, 12); t[e].uv[0] = v.uv[0]; t[e].uv[1] = v.uv[1];
                for (int x = 0; x < 4; ++x) t[e].colour[x] = which || x < 3 ? std::min(float(v.colour[x]) / 128.0f, 1.0f) : 1.0f;
            }
            if (which) { // a little above what it lies on, so that no program mixes the two up
                const auto v = [&](size_t k) { return Vector3{t[k].at[0], t[k].at[1], t[k].at[2]}; };
                const Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(v(2), v(0)), Vector3Subtract(v(1), v(0))));
                const float up = which == 1 ? 0.01f : 0.01f * float(d.batches[i].layer - 2);
                for (Corner& q : t) { q.at[0] += n.x * up; q.at[1] += n.y * up; q.at[2] += n.z * up; }
            }
            triangle(to[size_t(of[i])], t, Facing::TurnRound);
        }
        std::erase_if(mesh.parts, [](const Part& p) { return p.index.empty(); });
        if (!mesh.parts.empty()) s.meshes.push_back(std::move(mesh));
    }
}
inline std::vector<Picture> pictures(const StageData& d)
{
    std::vector<Picture> out;
    for (const auto* all : {&d.pictures, &d.sky}) for (const StageDots& p : *all) out.push_back({p.name, p.width, p.height, p.dots, p.clampU, p.clampV, p.clear});
    return out;
}
} // namespace take
