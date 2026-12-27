// Writes what extract.h gathered: GLB, glTF, OBJ, PLY, STL, 3MF, DXF and pictures. FBX, DAE, USDZ, SMD: rigwriters.h. BLEND: blendwriter.h. Part of viewer.cpp.
#pragma once
#include "extract.h"

#include <charconv>
#include <string_view>

extern "C" { // stb_image_write, a part of raylib
typedef void stbi_write_func(void* context, void* data, int size);
int stbi_write_png_to_func(stbi_write_func* func, void* context, int w, int h, int comp, const void* data, int stride);
int stbi_write_bmp_to_func(stbi_write_func* func, void* context, int w, int h, int comp, const void* data);
int stbi_write_tga_to_func(stbi_write_func* func, void* context, int w, int h, int comp, const void* data);
int stbi_write_jpg_to_func(stbi_write_func* func, void* context, int w, int h, int comp, const void* data, int quality);
}

namespace take {
// ---------------------------------------------------------------- small helpers
struct Text {
    std::string s;
    Text& operator<<(std::string_view t) { s += t; return *this; }
    Text& operator<<(const char* t) { s += t; return *this; }
    Text& operator<<(const std::string& t) { s += t; return *this; }
    Text& operator<<(char c) { s += c; return *this; }
    Text& operator<<(float v) { char b[40]; if (!std::isfinite(v) || v == 0) v = 0; const auto r = std::to_chars(b, b + sizeof(b), v); s.append(b, r.ptr); return *this; }
    template <class T> requires std::is_integral_v<T> Text& operator<<(T v) { char b[24]; const auto r = std::to_chars(b, b + sizeof(b), v); s.append(b, r.ptr); return *this; }
};
inline bool put(const fs::path& path, std::string_view data)
{
    std::ofstream out(path, std::ios::binary);
    out.write(data.data(), std::streamsize(data.size()));
    out.close();
    return bool(out);
}
inline fs::path named(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
inline std::string fileName(std::string s) // what Windows allows
{
    for (char& c : s) if (static_cast<unsigned char>(c) < 32 || std::strchr("<>:\"/\\|?*", c)) c = '-';
    while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back();
    return s.empty() ? "thing" : s;
}
inline std::string plain(const std::string& s) // letters, digits and _ only
{
    std::string r;
    for (const char c : s) if (std::isalnum(static_cast<unsigned char>(c))) r += c; else if (!r.empty() && r.back() != '_') r += '_';
    while (!r.empty() && r.back() == '_') r.pop_back();
    return r.empty() || std::isdigit(static_cast<unsigned char>(r[0])) ? "x_" + r : r;
}
inline std::string marked(const std::string& s) // for XML
{
    std::string r;
    for (const char c : s) if (c == '&') r += "&amp;"; else if (c == '<') r += "&lt;"; else if (c == '>') r += "&gt;"; else if (c == '"') r += "&quot;"; else r += c;
    return r;
}
inline std::string quoted(const std::string& s) { std::string r = "\""; for (const char c : s) { if (c == '"' || c == '\\') r += '\\'; if (static_cast<unsigned char>(c) >= 32) r += c; } return r + "\""; }
inline std::string pictureName(const Scene& s, size_t i) { return plain(s.name) + "_" + plain("p" + s.pictures[i].name).substr(1); }

// Corners that differ only in picture or shine, as one point. `of`: the point of every corner, part after part.
struct Points { std::vector<Corner> at; std::vector<uint32_t> of; };
inline Points points(const Mesh& m, bool bones, bool colours)
{
    Part all;
    Welder to(all);
    for (const Part& p : m.parts) for (Corner c : p.corners) {
        std::memset(c.normal, 0, sizeof(c.normal)); std::memset(c.uv, 0, sizeof(c.uv));
        if (!colours) std::memset(c.colour, 0, sizeof(c.colour));
        if (!bones) { std::memset(c.bone, 0, sizeof(c.bone)); std::memset(c.weight, 0, sizeof(c.weight)); }
        to.add(c);
    }
    return {std::move(all.corners), std::move(all.index)};
}
struct Quat { float x, y, z, w; };
inline Quat quatOf(const Key& k)
{
    const float sx = std::sin(k[0] / 2), cx = std::cos(k[0] / 2), sy = std::sin(k[1] / 2), cy = std::cos(k[1] / 2), sz = std::sin(k[2] / 2), cz = std::cos(k[2] / 2);
    return {sx * cy * cz - cx * sy * sz, cx * sy * cz + sx * cy * sz, cx * cy * sz - sx * sy * cz, cx * cy * cz + sx * sy * sz};
}
inline bool differs(const Key& a, const Key& b, size_t from, size_t to) { for (size_t i = from; i < to; ++i) if (std::fabs(a[i] - b[i]) > 1e-6f) return true; return false; }
// Which bones turn, move or change size in any of the moves. Every move then says so of all of them: many programs keep what the move before left.
using Moving = std::vector<std::array<bool, 3>>;
inline Moving moving(const Scene& s)
{
    const size_t n = s.joints.size();
    Moving m(n, {false, false, false});
    for (const Clip& c : s.clips) for (size_t i = 0; i < c.keys.size(); ++i) for (size_t k = 0; k < 3; ++k) if (!m[i % n][k]) m[i % n][k] = differs(c.keys[i], s.joints[i % n].rest, k * 3, k == 2 ? 7 : k * 3 + 3);
    if (n) m[0][0] = true; // (a move of one pose still has its length)
    return m;
}
inline Vector3 facing(const Part& p, size_t first) // of one triangle, for things without shine directions of their own
{
    const auto at = [&](size_t e) { const float* v = p.corners[p.index[first + e]].at; return Vector3{v[0], v[1], v[2]}; };
    return Vector3Normalize(Vector3CrossProduct(Vector3Subtract(at(1), at(0)), Vector3Subtract(at(2), at(0))));
}
inline float linear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
inline Vector3 standing(const float* p) { return {p[0], -p[2], p[1]}; } // for programs where z is up

// ---------------------------------------------------------------- pictures
inline std::string picture(const Picture& p, std::string_view kind)
{
    std::string out;
    const auto to = [](void* o, void* d, int n) { static_cast<std::string*>(o)->append(static_cast<const char*>(d), size_t(n)); };
    bool whole = true;
    for (size_t i = 3; i < p.dots.size() && whole; i += 4) whole = p.dots[i] == 255;
    if (kind == "dds") { // not packed: 32 bits a dot
        uint32_t h[32]{0x20534444, 124, 0x100F, uint32_t(p.h), uint32_t(p.w), uint32_t(p.w) * 4};
        h[19] = 32; h[20] = 0x41; h[22] = 32; h[23] = 0xFF0000; h[24] = 0xFF00; h[25] = 0xFF; h[26] = 0xFF000000; h[27] = 0x1000;
        out.assign(reinterpret_cast<const char*>(h), sizeof(h));
        for (size_t i = 0; i < p.dots.size(); i += 4) { const char q[4] = {char(p.dots[i + 2]), char(p.dots[i + 1]), char(p.dots[i]), char(p.dots[i + 3])}; out.append(q, 4); }
        return out;
    }
    if (kind == "tif") { // not packed; keeps what is see-through
        const uint32_t bytes = uint32_t(p.dots.size());
        const auto w16 = [&](uint32_t v) { out += char(v); out += char(v >> 8); };
        const auto w32 = [&](uint32_t v) { w16(v & 0xFFFF); w16(v >> 16); };
        const auto field = [&](uint32_t tag, uint32_t type, uint32_t count, uint32_t value) { w16(tag); w16(type); w32(count); w32(value); };
        out = "II"; w16(42); w32(8);
        constexpr uint32_t fields = 11, after = 8 + 2 + fields * 12 + 4;
        w16(fields);
        field(256, 4, 1, uint32_t(p.w)); field(257, 4, 1, uint32_t(p.h)); field(258, 3, 4, after); field(259, 3, 1, 1); field(262, 3, 1, 2); field(273, 4, 1, after + 8);
        field(277, 3, 1, 4); field(278, 4, 1, uint32_t(p.h)); field(279, 4, 1, bytes); field(284, 3, 1, 1); field(338, 3, 1, 2);
        w32(0);
        for (int i = 0; i < 4; ++i) w16(8);
        out.append(reinterpret_cast<const char*>(p.dots.data()), bytes);
        return out;
    }
    std::vector<uint8_t> three;
    if (whole || kind == "jpg" || kind == "bmp") for (size_t i = 0; i < p.dots.size(); i += 4) three.insert(three.end(), &p.dots[i], &p.dots[i] + 3);
    const int n = three.empty() ? 4 : 3;
    const void* dots = three.empty() ? p.dots.data() : three.data();
    if (kind == "tga") stbi_write_tga_to_func(to, &out, p.w, p.h, n, dots);
    else if (kind == "bmp") stbi_write_bmp_to_func(to, &out, p.w, p.h, 3, dots);
    else if (kind == "jpg") stbi_write_jpg_to_func(to, &out, p.w, p.h, 3, dots, 92);
    else stbi_write_png_to_func(to, &out, p.w, p.h, n, dots, p.w * n);
    return out;
}

// ---------------------------------------------------------------- GLB: glTF 2.0 in one file; or as .gltf with its .bin and pictures beside it
class Glb {
public:
    bool write(const Scene& s, const fs::path& folder, const std::string& name)
    {
        apart = name;
        const std::string text = write(s);
        bool ok = put(folder / named(name + ".gltf"), text) && put(folder / named(name + ".bin"), bin);
        for (size_t i = 0; i < s.pictures.size(); ++i) ok &= put(folder / named(pictureName(s, i) + ".png"), picture(s.pictures[i], "png"));
        return ok;
    }
    std::string write(const Scene& s)
    {
        Text materials, textures, images, samplers, meshes, nodes, skins, animations;
        for (size_t i = 0; i < s.pictures.size(); ++i) {
            const Picture& p = s.pictures[i];
            if (apart.empty()) {
                const std::string png = picture(p, "png");
                images << (i ? "," : "") << "{\"name\":" << quoted(pictureName(s, i)) << ",\"mimeType\":\"image/png\",\"bufferView\":" << view(png.data(), png.size(), 0) << "}";
            } else images << (i ? "," : "") << "{\"name\":" << quoted(pictureName(s, i)) << ",\"uri\":" << quoted(pictureName(s, i) + ".png") << "}";
            samplers << (i ? "," : "") << "{\"magFilter\":9729,\"minFilter\":9987,\"wrapS\":" << (p.clampU ? 33071 : 10497) << ",\"wrapT\":" << (p.clampV ? 33071 : 10497) << "}";
            textures << (i ? "," : "") << "{\"sampler\":" << i << ",\"source\":" << i << "}";
        }
        for (size_t i = 0; i < s.looks.size(); ++i) {
            const Look& l = s.looks[i];
            materials << (i ? "," : "") << "{\"name\":" << quoted(pictureName(s, size_t(l.picture)) + (l.kind == 2 ? "_clear" : "")) << ",\"doubleSided\":true,\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":" << l.picture
                      << "},\"metallicFactor\":0,\"roughnessFactor\":1";
            if (l.alpha < 1) materials << ",\"baseColorFactor\":[1,1,1," << l.alpha << "]";
            materials << "}" << (l.kind == 1 ? ",\"alphaMode\":\"MASK\",\"alphaCutoff\":0.5" : l.kind >= 2 ? ",\"alphaMode\":\"BLEND\"" : "") << "}";
        }
        // node 0: everything; then the bones; then the shapes
        const size_t bones = s.joints.size();
        nodes << "{\"name\":" << quoted(s.name) << ",\"children\":[";
        bool first = true;
        for (size_t i = 0; i < bones; ++i) if (s.joints[i].parent < 0) { nodes << (first ? "" : ",") << i + 1; first = false; }
        for (size_t i = 0; i < s.meshes.size(); ++i) { nodes << (first ? "" : ",") << bones + 1 + i; first = false; }
        nodes << "]}";
        for (size_t i = 0; i < bones; ++i) {
            const Joint& j = s.joints[i];
            const Quat q = quatOf(j.rest);
            nodes << ",{\"name\":" << quoted(j.name) << ",\"translation\":[" << j.rest[3] << "," << j.rest[4] << "," << j.rest[5] << "],\"rotation\":[" << q.x << "," << q.y << "," << q.z << "," << q.w << "]";
            bool any = false;
            for (size_t k = 0; k < bones; ++k) if (s.joints[k].parent == int(i)) { nodes << (any ? "," : ",\"children\":[") << k + 1; any = true; }
            nodes << (any ? "]}" : "}");
        }
        for (size_t i = 0; i < s.meshes.size(); ++i) nodes << ",{\"name\":" << quoted(s.meshes[i].name) << ",\"mesh\":" << i << (bones ? ",\"skin\":0}" : "}");
        if (bones) {
            std::vector<float> back;
            for (const Joint& j : s.joints) { const Place p = inverse(j.at); for (int r = 0; r < 4; ++r) for (int k = 0; k < 4; ++k) back.push_back(k < 3 ? p.m[r][k] : r == 3 ? 1.0f : 0.0f); }
            skins << "{\"inverseBindMatrices\":" << accessor(view(back.data(), back.size() * 4, 0), 5126, bones, "MAT4") << ",\"skeleton\":0,\"joints\":[";
            for (size_t i = 0; i < bones; ++i) skins << (i ? "," : "") << i + 1;
            skins << "]}";
        }
        for (size_t i = 0; i < s.meshes.size(); ++i) {
            const Mesh& m = s.meshes[i];
            meshes << (i ? "," : "") << "{\"name\":" << quoted(m.name) << ",\"primitives\":[";
            for (size_t k = 0; k < m.parts.size(); ++k) meshes << (k ? "," : "") << part(m, m.parts[k], bones > 0);
            meshes << "]}";
        }
        const Moving used = moving(s);
        for (size_t i = 0; i < s.clips.size(); ++i) animations << (i ? "," : "") << clip(s, s.clips[i], used);
        Text all;
        all << "{\"asset\":{\"version\":\"2.0\",\"generator\":\"DW3 Asset Viewer\"},\"scene\":0,\"scenes\":[{\"name\":" << quoted(s.name) << ",\"nodes\":[0]}],\"nodes\":[" << nodes.s << "],\"meshes\":[" << meshes.s << "]";
        if (!materials.s.empty()) all << ",\"materials\":[" << materials.s << "],\"textures\":[" << textures.s << "],\"images\":[" << images.s << "],\"samplers\":[" << samplers.s << "]";
        if (bones) all << ",\"skins\":[" << skins.s << "]";
        if (!animations.s.empty()) all << ",\"animations\":[" << animations.s << "]";
        while (bin.size() % 4) bin += '\0';
        all << ",\"accessors\":[" << accessors.s << "],\"bufferViews\":[" << views.s << "],\"buffers\":[{\"byteLength\":" << bin.size();
        if (!apart.empty()) { all << ",\"uri\":" << quoted(apart + ".bin") << "}]}"; return all.s; }
        all << "}]}";
        while (all.s.size() % 4) all.s += ' ';
        const uint32_t head[5] = {0x46546C67, 2, uint32_t(28 + all.s.size() + bin.size()), uint32_t(all.s.size()), 0x4E4F534A}, second[2] = {uint32_t(bin.size()), 0x004E4942};
        std::string out(reinterpret_cast<const char*>(head), sizeof(head));
        out += all.s; out.append(reinterpret_cast<const char*>(second), sizeof(second)); out += bin;
        return out;
    }

private:
    std::string bin, apart;
    Text views, accessors;
    int viewCount = 0, accessorCount = 0;
    int view(const void* data, size_t bytes, int target)
    {
        while (bin.size() % 4) bin += '\0';
        views << (viewCount ? "," : "") << "{\"buffer\":0,\"byteOffset\":" << bin.size() << ",\"byteLength\":" << bytes;
        if (target) views << ",\"target\":" << target;
        views << "}";
        bin.append(static_cast<const char*>(data), bytes);
        return viewCount++;
    }
    int accessor(int of, int component, size_t count, const char* type, const std::string& more = "")
    {
        accessors << (accessorCount ? "," : "") << "{\"bufferView\":" << of << ",\"componentType\":" << component << ",\"count\":" << count << ",\"type\":\"" << type << "\"" << more << "}";
        return accessorCount++;
    }
    std::string part(const Mesh& m, const Part& p, bool bones)
    {
        const size_t n = p.corners.size();
        std::vector<float> at, normal, uv, weight;
        std::vector<uint16_t> colour, joint;
        float low[3] = {1e9f, 1e9f, 1e9f}, high[3] = {-1e9f, -1e9f, -1e9f};
        for (const Corner& c : p.corners) {
            for (int k = 0; k < 3; ++k) { at.push_back(c.at[k]); normal.push_back(c.normal[k]); low[k] = std::min(low[k], c.at[k]); high[k] = std::max(high[k], c.at[k]); colour.push_back(uint16_t(std::lround(linear(c.colour[k]) * 65535))); }
            colour.push_back(uint16_t(std::lround(std::clamp(c.colour[3], 0.0f, 1.0f) * 65535)));
            uv.push_back(c.uv[0]); uv.push_back(c.uv[1]);
            for (int k = 0; k < 4; ++k) { joint.push_back(c.bone[k]); weight.push_back(c.weight[k]); }
        }
        Text bounds, t;
        bounds << ",\"min\":[" << low[0] << "," << low[1] << "," << low[2] << "],\"max\":[" << high[0] << "," << high[1] << "," << high[2] << "]";
        t << "{\"attributes\":{\"POSITION\":" << accessor(view(at.data(), at.size() * 4, 34962), 5126, n, "VEC3", bounds.s);
        if (m.normals) t << ",\"NORMAL\":" << accessor(view(normal.data(), normal.size() * 4, 34962), 5126, n, "VEC3");
        t << ",\"TEXCOORD_0\":" << accessor(view(uv.data(), uv.size() * 4, 34962), 5126, n, "VEC2");
        if (m.colours) t << ",\"COLOR_0\":" << accessor(view(colour.data(), colour.size() * 2, 34962), 5123, n, "VEC4", ",\"normalized\":true");
        if (bones) t << ",\"JOINTS_0\":" << accessor(view(joint.data(), joint.size() * 2, 34962), 5123, n, "VEC4") << ",\"WEIGHTS_0\":" << accessor(view(weight.data(), weight.size() * 4, 34962), 5126, n, "VEC4");
        int index;
        if (n < 65535) { std::vector<uint16_t> small; small.reserve(p.index.size()); for (const uint32_t i : p.index) small.push_back(uint16_t(i)); index = accessor(view(small.data(), small.size() * 2, 34963), 5123, small.size(), "SCALAR"); }
        else index = accessor(view(p.index.data(), p.index.size() * 4, 34963), 5125, p.index.size(), "SCALAR");
        t << "},\"indices\":" << index << ",\"material\":" << p.look << "}";
        return t.s;
    }
    std::string clip(const Scene& s, const Clip& c, const Moving& used)
    {
        const size_t bones = s.joints.size();
        const uint32_t frames = c.frames;
        std::vector<float> times(frames);
        for (uint32_t i = 0; i < frames; ++i) times[i] = float(i) / 60;
        Text end, samplers, channels;
        end << ",\"min\":[0],\"max\":[" << times.back() << "]";
        const int every = accessor(view(times.data(), times.size() * 4, 0), 5126, frames, "SCALAR", end.s);
        const float two[2] = {0, times.back()};
        const int ends = frames > 1 ? accessor(view(two, 8, 0), 5126, 2, "SCALAR", end.s) : every; // for what stays the same
        int count = 0;
        const auto add = [&](size_t bone, const char* path, const std::vector<float>& values, int wide, bool still) {
            const size_t n = values.size() / size_t(wide);
            samplers << (count ? "," : "") << "{\"input\":" << (still ? ends : every) << ",\"output\":" << accessor(view(values.data(), values.size() * 4, 0), 5126, n, wide == 4 ? "VEC4" : "VEC3") << ",\"interpolation\":\"LINEAR\"}";
            channels << (count ? "," : "") << "{\"sampler\":" << count << ",\"target\":{\"node\":" << bone + 1 << ",\"path\":\"" << path << "\"}}";
            ++count;
        };
        for (size_t b = 0; b < bones; ++b) {
            const auto key = [&](uint32_t t) -> const Key& { return c.keys[t * bones + b]; };
            const auto stays = [&](size_t from, size_t to) { for (uint32_t t = 1; t < frames; ++t) if (differs(key(t), key(0), from, to)) return false; return true; };
            bool still = stays(0, 3);
            if (used[b][0]) {
                std::vector<float> v;
                Quat last{0, 0, 0, 0};
                for (uint32_t t = 0; t < frames; t += still && frames > 1 ? frames - 1 : 1) {
                    Quat q = quatOf(key(t));
                    if (q.x * last.x + q.y * last.y + q.z * last.z + q.w * last.w < 0) q = {-q.x, -q.y, -q.z, -q.w};
                    v.insert(v.end(), {q.x, q.y, q.z, q.w}); last = q;
                }
                add(b, "rotation", v, 4, still);
            }
            still = stays(3, 6);
            if (used[b][1]) { std::vector<float> v; for (uint32_t t = 0; t < frames; t += still && frames > 1 ? frames - 1 : 1) v.insert(v.end(), {key(t)[3], key(t)[4], key(t)[5]}); add(b, "translation", v, 3, still); }
            still = stays(6, 7);
            if (used[b][2]) { std::vector<float> v; for (uint32_t t = 0; t < frames; t += still && frames > 1 ? frames - 1 : 1) v.insert(v.end(), {key(t)[6], key(t)[6], key(t)[6]}); add(b, "scale", v, 3, still); }
        }
        return "{\"name\":" + quoted(c.name) + ",\"samplers\":[" + samplers.s + "],\"channels\":[" + channels.s + "]}";
    }
};

// ---------------------------------------------------------------- OBJ with its MTL
inline bool obj(const Scene& s, const fs::path& folder, const std::string& name)
{
    Text o, m;
    o << "# DW3 Asset Viewer. 1 = one metre, y is up.\nmtllib " << name << ".mtl\n";
    size_t points0 = 1, corners0 = 1, normals0 = 1;
    for (const Mesh& mesh : s.meshes) {
        const Points p = points(mesh, false, mesh.colours);
        o << "o " << plain(mesh.name) << "\n";
        for (const Corner& c : p.at) { o << "v " << c.at[0] << " " << c.at[1] << " " << c.at[2]; if (mesh.colours) o << " " << c.colour[0] << " " << c.colour[1] << " " << c.colour[2]; o << "\n"; }
        for (const Part& part : mesh.parts) for (const Corner& c : part.corners) o << "vt " << c.uv[0] << " " << 1 - c.uv[1] << "\n";
        if (mesh.normals) for (const Part& part : mesh.parts) for (const Corner& c : part.corners) o << "vn " << c.normal[0] << " " << c.normal[1] << " " << c.normal[2] << "\n";
        size_t before = 0;
        for (const Part& part : mesh.parts) {
            o << "usemtl look_" << part.look + 1 << "\n";
            for (size_t i = 0; i < part.index.size(); i += 3) {
                o << "f";
                for (size_t e = 0; e < 3; ++e) { const size_t k = before + part.index[i + e]; o << " " << points0 + p.of[k] << "/" << corners0 + k; if (mesh.normals) o << "/" << normals0 + k; }
                o << "\n";
            }
            before += part.corners.size();
        }
        points0 += p.at.size(); corners0 += before; if (mesh.normals) normals0 += before;
    }
    for (size_t i = 0; i < s.looks.size(); ++i) {
        const Look& l = s.looks[i];
        const std::string file = pictureName(s, size_t(l.picture)) + ".png";
        m << "newmtl look_" << i + 1 << "\nKa 1 1 1\nKd 1 1 1\nKs 0 0 0\nd " << l.alpha << "\nillum 1\nmap_Kd " << file << "\n";
        if (l.kind == 1) m << "map_d " << file << "\n";
        m << "\n";
    }
    bool ok = put(folder / (name + ".obj"), o.s) && put(folder / (name + ".mtl"), m.s);
    for (size_t i = 0; i < s.pictures.size(); ++i) ok &= put(folder / (pictureName(s, i) + ".png"), picture(s.pictures[i], "png"));
    return ok;
}

// ---------------------------------------------------------------- shapes only: STL, DXF
// For printers: the longest side is 10 cm, the lowest point is on the plate.
struct Print { float size = 1; Vector3 off{}; };
inline Print forPrinting(const Scene& s)
{
    Box b;
    for (const Mesh& m : s.meshes) for (const Part& p : m.parts) for (const Corner& c : p.corners) b.add(standing(c.at));
    const Vector3 d = Vector3Subtract(b.max, b.min);
    const float size = 100 / std::max({d.x, d.y, d.z, 1e-6f});
    return {size, {-(b.min.x + b.max.x) / 2, -(b.min.y + b.max.y) / 2, -b.min.z}};
}
inline std::string stl(const Scene& s)
{
    const Print print = forPrinting(s);
    std::string out = "DW3 Asset Viewer: millimetres, z is up";
    out.resize(84, ' ');
    uint32_t count = 0;
    for (const Mesh& m : s.meshes) for (const Part& p : m.parts) for (size_t i = 0; i < p.index.size(); i += 3) {
        Vector3 v[4];
        for (size_t e = 0; e < 3; ++e) v[e + 1] = Vector3Scale(Vector3Add(standing(p.corners[p.index[i + e]].at), print.off), print.size);
        v[0] = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(v[2], v[1]), Vector3Subtract(v[3], v[1])));
        out.append(reinterpret_cast<const char*>(v), 48); out.append(2, '\0');
        ++count;
    }
    std::memcpy(out.data() + 80, &count, 4);
    return out;
}
inline std::string dxf(const Scene& s)
{
    Text o;
    o << "0\nSECTION\n2\nHEADER\n9\n$ACADVER\n1\nAC1009\n0\nENDSEC\n0\nSECTION\n2\nENTITIES\n";
    for (const Mesh& m : s.meshes) for (const Part& p : m.parts) for (size_t i = 0; i < p.index.size(); i += 3) {
        o << "0\n3DFACE\n8\n" << plain(m.name) << "\n";
        for (int e = 0; e < 4; ++e) { const Vector3 v = standing(p.corners[p.index[i + size_t(std::min(e, 2))]].at); o << 10 + e << "\n" << v.x << "\n" << 20 + e << "\n" << v.y << "\n" << 30 + e << "\n" << v.z << "\n"; }
    }
    o << "0\nENDSEC\n0\nEOF\n";
    return o.s;
}

// ---------------------------------------------------------------- ZIP, not packed (3MF and USDZ are such files)
class Zip {
public:
    explicit Zip(size_t each) : align(each) {}
    void add(const std::string& name, const std::string& data)
    {
        uint32_t crc = 0xFFFFFFFF;
        for (const char c : data) crc = table()[(crc ^ uint8_t(c)) & 255] ^ crc >> 8;
        crc = ~crc;
        size_t extra = 0;
        if (align > 1) { extra = (align - (out.size() + 30 + name.size()) % align) % align; if (extra && extra < 4) extra += align; }
        const size_t at = out.size();
        std::string h;
        const auto w2 = [&](std::string& t, size_t v) { t += char(v & 255); t += char(v >> 8 & 255); };
        const auto w4 = [&](std::string& t, size_t v) { w2(t, v & 0xFFFF); w2(t, v >> 16 & 0xFFFF); };
        const auto common = [&](std::string& t) { w2(t, 20); w2(t, 0); w2(t, 0); w2(t, 0); w2(t, 0x21); w4(t, crc); w4(t, data.size()); w4(t, data.size()); w2(t, name.size()); };
        w4(h, 0x04034B50); common(h); w2(h, extra);
        out += h; out += name;
        if (extra) { std::string e; w2(e, 0x1986); w2(e, extra - 4); e.resize(extra, '\0'); out += e; }
        out += data;
        w4(list, 0x02014B50); w2(list, 20); common(list); w2(list, 0); w2(list, 0); w2(list, 0); w2(list, 0); w4(list, 0); w4(list, at); list += name;
        ++count;
        end.clear();
        w4(end, 0x06054B50); w4(end, 0); w2(end, count); w2(end, count); w4(end, list.size()); w4(end, out.size()); w2(end, 0);
    }
    std::string done() const { return out + list + end; }

private:
    size_t align, count = 0;
    std::string out, list, end;
    static const std::array<uint32_t, 256>& table()
    {
        static const std::array<uint32_t, 256> t = [] { std::array<uint32_t, 256> r{}; for (uint32_t i = 0; i < 256; ++i) { uint32_t c = i; for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320 ^ c >> 1 : c >> 1; r[i] = c; } return r; }();
        return t;
    }
};
inline std::string threeMf(const Scene& s)
{
    const Print print = forPrinting(s);
    Text o, links;
    o << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<model unit=\"millimeter\" xml:lang=\"en-US\" xmlns=\"http://schemas.microsoft.com/3dmanufacturing/core/2015/02\" xmlns:m=\"http://schemas.microsoft.com/3dmanufacturing/material/2015/02\">\n"
         "<metadata name=\"Title\">" << marked(s.name) << "</metadata>\n<metadata name=\"Application\">DW3 Asset Viewer</metadata>\n<resources>\n";
    links << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
    Zip zip(1);
    for (size_t i = 0; i < s.pictures.size(); ++i) {
        const std::string path = "3D/Textures/" + pictureName(s, i) + ".png";
        zip.add(path, picture(s.pictures[i], "png"));
        o << "<m:texture2d id=\"" << i + 1 << "\" path=\"/" << path << "\" contenttype=\"image/png\" tilestyleu=\"" << (s.pictures[i].clampU ? "clamp" : "wrap") << "\" tilestylev=\"" << (s.pictures[i].clampV ? "clamp" : "wrap") << "\"/>\n";
        links << "<Relationship Target=\"/" << path << "\" Id=\"p" << i + 1 << "\" Type=\"http://schemas.microsoft.com/3dmanufacturing/2013/01/3dtexture\"/>";
    }
    links << "</Relationships>";
    size_t id = s.pictures.size() + 1;
    Text groups, items, objects;
    for (const Mesh& m : s.meshes) {
        const Points p = points(m, false, false);
        Text faces;
        const size_t own = id;
        size_t before = 0;
        for (const Part& part : m.parts) {
            groups << "<m:texture2dgroup id=\"" << id << "\" texid=\"" << s.looks[size_t(part.look)].picture + 1 << "\">";
            for (const Corner& c : part.corners) groups << "<m:tex2coord u=\"" << c.uv[0] << "\" v=\"" << 1 - c.uv[1] << "\"/>";
            groups << "</m:texture2dgroup>\n";
            for (size_t i = 0; i < part.index.size(); i += 3) {
                const uint32_t a = part.index[i], b = part.index[i + 1], c = part.index[i + 2];
                faces << "<triangle v1=\"" << p.of[before + a] << "\" v2=\"" << p.of[before + b] << "\" v3=\"" << p.of[before + c] << "\" pid=\"" << id << "\" p1=\"" << a << "\" p2=\"" << b << "\" p3=\"" << c << "\"/>\n";
            }
            before += part.corners.size(); ++id;
        }
        objects << "<object id=\"" << id << "\" type=\"model\" name=\"" << marked(m.name) << "\" pid=\"" << own << "\" pindex=\"0\"><mesh><vertices>\n";
        for (const Corner& c : p.at) { const Vector3 v = Vector3Scale(Vector3Add(standing(c.at), print.off), print.size); objects << "<vertex x=\"" << v.x << "\" y=\"" << v.y << "\" z=\"" << v.z << "\"/>\n"; }
        objects << "</vertices><triangles>\n" << faces.s << "</triangles></mesh></object>\n";
        items << "<item objectid=\"" << id << "\"/>";
        ++id;
    }
    o << groups.s << objects.s << "</resources>\n<build>" << items.s << "</build>\n</model>\n";
    zip.add("3D/3dmodel.model", o.s);
    zip.add("3D/_rels/3dmodel.model.rels", links.s);
    zip.add("_rels/.rels", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Target=\"/3D/3dmodel.model\" Id=\"m1\" Type=\"http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel\"/></Relationships>");
    zip.add("[Content_Types].xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"model\" ContentType=\"application/vnd.ms-package.3dmanufacturing-3dmodel+xml\"/><Default Extension=\"png\" ContentType=\"image/png\"/></Types>");
    return zip.done();
}
// ---------------------------------------------------------------- PLY: one shape; every corner has its picture's colour there
inline std::string ply(const Scene& s)
{
    size_t corners = 0, faces = 0;
    for (const Mesh& m : s.meshes) for (const Part& p : m.parts) { corners += p.corners.size(); faces += p.index.size() / 3; }
    Text o;
    o << "ply\nformat binary_little_endian 1.0\ncomment DW3 Asset Viewer: 1 = one metre, y is up\nelement vertex " << corners
      << "\nproperty float x\nproperty float y\nproperty float z\nproperty float nx\nproperty float ny\nproperty float nz\nproperty float s\nproperty float t\nproperty uchar red\nproperty uchar green\nproperty uchar blue\nproperty uchar alpha\nelement face "
      << faces << "\nproperty list uchar int vertex_indices\nend_header\n";
    std::string& out = o.s;
    const auto real = [&](float v) { out.append(reinterpret_cast<const char*>(&v), 4); };
    for (const Mesh& m : s.meshes) for (const Part& p : m.parts) {
        const Picture& q = s.pictures[size_t(s.looks[size_t(p.look)].picture)];
        std::vector<Vector3> normal(p.corners.size());
        if (!m.normals) for (size_t i = 0; i + 2 < p.index.size(); i += 3) { const Vector3 n = facing(p, i); for (size_t e = 0; e < 3; ++e) normal[p.index[i + e]] = Vector3Add(normal[p.index[i + e]], n); }
        for (size_t i = 0; i < p.corners.size(); ++i) {
            const Corner& c = p.corners[i];
            const Vector3 n = m.normals ? Vector3{c.normal[0], c.normal[1], c.normal[2]} : Vector3Normalize(normal[i]);
            for (const float v : {c.at[0], c.at[1], c.at[2], n.x, n.y, n.z, c.uv[0], 1 - c.uv[1]}) real(v);
            const auto dot = [](float v, int size, bool clamp) { const float t = clamp ? std::clamp(v, 0.0f, 0.9999f) : v - std::floor(v); return std::clamp(int(t * float(size)), 0, size - 1); };
            const uint8_t* t = q.dots.empty() ? nullptr : &q.dots[(size_t(dot(c.uv[1], q.h, q.clampV)) * size_t(q.w) + size_t(dot(c.uv[0], q.w, q.clampU))) * 4];
            for (int k = 0; k < 3; ++k) out += char(uint8_t(std::clamp((t ? float(t[k]) : 200.0f) * (m.colours ? c.colour[k] : 1.0f), 0.0f, 255.0f)));
            out += char(uint8_t(255 * std::clamp(c.colour[3], 0.0f, 1.0f)));
        }
    }
    uint32_t first = 0;
    for (const Mesh& m : s.meshes) for (const Part& p : m.parts) {
        for (size_t i = 0; i + 2 < p.index.size(); i += 3) { out += char(3); for (size_t e = 0; e < 3; ++e) { const uint32_t v = first + p.index[i + e]; out.append(reinterpret_cast<const char*>(&v), 4); } }
        first += uint32_t(p.corners.size());
    }
    return out;
}
} // namespace take
