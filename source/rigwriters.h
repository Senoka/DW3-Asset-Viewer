// The other formats with bones and moves: FBX, DAE, USDZ, SMD. GLB and the shapes without bones: writers.h. Part of viewer.cpp.
#pragma once
#include "writers.h"

#include <memory>

namespace take {
inline int bonesOf(const Corner& c) { int n = 1; while (n < 4 && c.weight[n] > 0) ++n; return n; }
// ---------------------------------------------------------------- FBX 7.4, binary, with the pictures inside; centimetres, as most programs expect
class Fbx {
public:
    std::string write(const Scene& s)
    {
        Node top;
        header(top);
        Node& objects = root(top, s); // (says how many of each kind there are; the objects come after)
        std::vector<int64_t> materials, bones;
        int64_t armature = 0;
        const size_t n = s.joints.size();

        for (size_t i = 0; i < s.looks.size(); ++i) {
            const Look& l = s.looks[i];
            Node& m = object(objects, "Material", pictureName(s, size_t(l.picture)) + (l.kind == 2 ? "_clear" : ""), "Material", "");
            materials.push_back(last);
            m.add("Version").i32(102); m.add("ShadingModel").str("Phong"); m.add("MultiLayer").i32(0);
            Node& p = m.add("Properties70");
            prop(p, "DiffuseColor", "Color", "", "A", {1, 1, 1}); prop(p, "AmbientColor", "Color", "", "A", {1, 1, 1}); prop(p, "EmissiveColor", "Color", "", "A", {0, 0, 0});
            prop(p, "Opacity", "double", "Number", "", {double(l.alpha)}); prop(p, "TransparencyFactor", "Number", "", "A", {1.0 - double(l.alpha)});
            prop(p, "Shininess", "double", "Number", "", {0}); prop(p, "ShininessExponent", "Number", "", "A", {0}); prop(p, "SpecularFactor", "Number", "", "A", {0}); // cloth and paint, no shine
        }
        for (size_t i = 0; i < s.pictures.size(); ++i) {
            const Picture& p = s.pictures[i];
            const std::string name = pictureName(s, i), file = name + ".png";
            Node& v = object(objects, "Video", name, "Video", "Clip");
            const int64_t video = last;
            v.add("Type").str("Clip");
            v.add("Properties70").add("P").str("Path").str("KString").str("XRefUrl").str("").str(file);
            v.add("UseMipMap").i32(0); v.add("Filename").str(file); v.add("RelativeFilename").str(file);
            v.add("Content").raw(picture(p, "png"));
            Node& t = object(objects, "Texture", name, "Texture", "");
            t.add("Type").str("TextureVideoClip"); t.add("Version").i32(202); t.add("TextureName").str(tagged(name, "Texture"));
            Node& q = t.add("Properties70");
            whole(q, "WrapModeU", "enum", "", p.clampU ? 1 : 0); whole(q, "WrapModeV", "enum", "", p.clampV ? 1 : 0); whole(q, "UseMaterial", "bool", "", 1);
            t.add("Media").str(tagged(name, "Video")); t.add("FileName").str(file); t.add("RelativeFilename").str(file);
            t.add("ModelUVTranslation").f64(0).f64(0); t.add("ModelUVScaling").f64(1).f64(1); t.add("Texture_Alpha_Source").str(p.clear ? "Alpha_Black" : "None"); t.add("Cropping").i32(0).i32(0).i32(0).i32(0);
            connect(video, last);
            for (size_t k = 0; k < s.looks.size(); ++k) if (s.looks[k].picture == int(i)) { connect(last, materials[k], "DiffuseColor"); if (p.clear) connect(last, materials[k], "TransparentColor"); }
        }
        if (n) {
            armature = model(objects, s.name, "Null", {0, 0, 0, 0, 0, 0, 1});
            connect(armature, 0);
            Node& a = object(objects, "NodeAttribute", s.name, "NodeAttribute", "Null");
            a.add("TypeFlags").str("Null");
            connect(last, armature);
            for (const Joint& j : s.joints) {
                bones.push_back(model(objects, j.name, "LimbNode", j.rest));
                connect(bones.back(), j.parent < 0 ? armature : bones[size_t(j.parent)]);
                Node& b = object(objects, "NodeAttribute", j.name, "NodeAttribute", "LimbNode");
                prop(b.add("Properties70"), "Size", "double", "Number", "", {3.0});
                b.add("TypeFlags").str("Skeleton");
                connect(last, bones.back());
            }
        }
        std::vector<int64_t> bodies;
        for (const Mesh& m : s.meshes) {
            const int64_t body = model(objects, m.name, "Mesh", {0, 0, 0, 0, 0, 0, 1});
            bodies.push_back(body);
            connect(body, armature);
            for (const Part& p : m.parts) connect(materials[size_t(p.look)], body);
            const Points at = points(m, n > 0, false);
            geometry(objects, m, at);
            const int64_t shape = last;
            connect(shape, body);
            if (n) skin(objects, s, at, bones, shape);
        }
        if (n) {
            Node& p = object(objects, "Pose", s.name, "Pose", "BindPose");
            p.add("Type").str("BindPose"); p.add("Version").i32(100); p.add("NbPoseNodes").i32(int32_t(1 + bodies.size() + n));
            const auto one = [&](int64_t id, const Place& at) { Node& q = p.add("PoseNode"); q.add("Node").i64(id); q.add("Matrix").list('d', matrix(at)); };
            one(armature, {});
            for (const int64_t b : bodies) one(b, {});
            for (size_t i = 0; i < n; ++i) one(bones[i], s.joints[i].at);
        }
        Node takes("Takes");
        takes.add("Current").str("");
        const Moving used = moving(s);
        for (const Clip& c : s.clips) moves(objects, takes, c, bones, used);
        for (const auto& [kind, count] : kinds) { Node& t = definitions->add("ObjectType"); t.str(kind); t.add("Count").i32(count); }
        int32_t all = 1;
        for (const auto& [kind, count] : kinds) all += count;
        definitionCount->i32(all);
        Node& c = top.add("Connections");
        for (const Link& l : links) { Node& k = c.add("C"); k.str(l.property.empty() ? "OO" : "OP").i64(l.from).i64(l.to); if (!l.property.empty()) k.str(l.property); }
        top.kids.push_back(std::make_unique<Node>(std::move(takes)));

        // The file: a mark, the tree, and the closing bytes that programs of Autodesk look for.
        std::string out("Kaydara FBX Binary  \0\x1a\0", 23);
        word(out, 7400);
        for (const auto& k : top.kids) k->put(out);
        out.append(13, '\0');
        out.append("\xfa\xbc\xab\x09\xd0\xc8\xd4\x66\xb1\x76\xfb\x83\x1c\xf7\x26\x7e", 16);
        out.append(4, '\0');
        out.append(16 - out.size() % 16, '\0');
        word(out, 7400);
        out.append(120, '\0');
        out.append("\xf8\x5a\x8c\x6a\xde\xf5\xd9\x7e\xec\xe9\x0c\xe3\x75\x8f\x29\x0b", 16);
        return out;
    }

private:
    static void word(std::string& o, uint32_t v) { o.append(reinterpret_cast<const char*>(&v), 4); }
    struct Node {
        std::string name, values;
        uint32_t count = 0;
        std::vector<std::unique_ptr<Node>> kids;
        Node() = default;
        explicit Node(std::string n) : name(std::move(n)) {}
        Node& add(const char* n) { kids.push_back(std::make_unique<Node>(n)); return *kids.back(); }
        template <class T> Node& value(char type, T v) { values += type; values.append(reinterpret_cast<const char*>(&v), sizeof(v)); ++count; return *this; }
        Node& i32(int32_t v) { return value('I', v); }
        Node& i64(int64_t v) { return value('L', v); }
        Node& f64(double v) { return value('D', v); }
        Node& flag(bool v) { return value('C', uint8_t(v)); }
        Node& bytes(char type, std::string_view s) { values += type; word(values, uint32_t(s.size())); values += s; ++count; return *this; }
        Node& str(std::string_view s) { return bytes('S', s); }
        Node& raw(std::string_view s) { return bytes('R', s); }
        template <class T> Node& list(char type, const std::vector<T>& v)
        {
            values += type; word(values, uint32_t(v.size())); word(values, 0); word(values, uint32_t(v.size() * sizeof(T)));
            values.append(reinterpret_cast<const char*>(v.data()), v.size() * sizeof(T)); ++count;
            return *this;
        }
        void put(std::string& o) const
        {
            const size_t at = o.size();
            word(o, 0); word(o, count); word(o, uint32_t(values.size())); o += char(name.size()); o += name; o += values;
            for (const auto& k : kids) k->put(o);
            if (!kids.empty() || !count || name == "AnimationStack" || name == "AnimationLayer") o.append(13, '\0');
            const uint32_t end = uint32_t(o.size());
            std::memcpy(o.data() + at, &end, 4);
        }
    };
    struct Link { int64_t from, to; std::string property; };
    std::vector<Link> links;
    std::map<std::string, int32_t> kinds;
    int64_t last = 1000000;
    Node *definitions = nullptr, *definitionCount = nullptr;

    static std::string tagged(const std::string& name, const char* kind) { std::string r = name; r += '\0'; r += '\1'; return r + kind; }
    void connect(int64_t from, int64_t to, const char* property = "") { links.push_back({from, to, property}); }
    static void prop(Node& p, const char* name, const char* type, const char* label, const char* flags, std::initializer_list<double> v) { Node& q = p.add("P"); q.str(name).str(type).str(label).str(flags); for (const double d : v) q.f64(d); }
    static void whole(Node& p, const char* name, const char* type, const char* label, int32_t v) { p.add("P").str(name).str(type).str(label).str("").i32(v); }
    static void time(Node& p, const char* name, int64_t v) { p.add("P").str(name).str("KTime").str("Time").str("").i64(v); }
    static int64_t ticks(uint32_t frame) { return int64_t(frame) * 46186158000 / 60; }
    static std::vector<double> matrix(const Place& p)
    {
        std::vector<double> m;
        for (int i = 0; i < 4; ++i) { for (int k = 0; k < 3; ++k) m.push_back(double(p.m[i][k]) * (i == 3 ? 100 : 1)); m.push_back(i == 3 ? 1 : 0); }
        return m;
    }
    Node& object(Node& objects, const char* kind, const std::string& name, const char* tag, const char* type)
    {
        ++kinds[kind];
        return objects.add(kind).i64(++last).str(tagged(name, tag)).str(type);
    }
    static void header(Node& top)
    {
        Node& h = top.add("FBXHeaderExtension");
        h.add("FBXHeaderVersion").i32(1003); h.add("FBXVersion").i32(7400); h.add("EncryptionType").i32(0);
        Node& t = h.add("CreationTimeStamp");
        t.add("Version").i32(1000); t.add("Year").i32(1970); t.add("Month").i32(1); t.add("Day").i32(1); t.add("Hour").i32(10); t.add("Minute").i32(0); t.add("Second").i32(0); t.add("Millisecond").i32(0);
        h.add("Creator").str("DW3 Asset Viewer");
        Node& i = h.add("SceneInfo");
        i.str(tagged("GlobalInfo", "SceneInfo")).str("UserData");
        i.add("Type").str("UserData"); i.add("Version").i32(100);
        Node& m = i.add("MetaData");
        m.add("Version").i32(100);
        for (const char* k : {"Title", "Subject", "Author", "Keywords", "Revision", "Comment"}) m.add(k).str("");
        top.add("FileId").raw(std::string_view("\x28\xb3\x2a\xeb\xb6\x24\xcc\xc2\xbf\xc8\xb0\x2a\xa9\x2b\xfc\xf1", 16));
        top.add("CreationTime").str("1970-01-01 10:00:00:000");
        top.add("Creator").str("DW3 Asset Viewer");
        Node& g = top.add("GlobalSettings");
        g.add("Version").i32(1000);
        Node& p = g.add("Properties70");
        const auto axis = [&](const char* name, int32_t v) { whole(p, name, "int", "Integer", v); };
        axis("UpAxis", 1); axis("UpAxisSign", 1); axis("FrontAxis", 2); axis("FrontAxisSign", 1); axis("CoordAxis", 0); axis("CoordAxisSign", 1); axis("OriginalUpAxis", 1); axis("OriginalUpAxisSign", 1);
        prop(p, "UnitScaleFactor", "double", "Number", "", {1}); prop(p, "OriginalUnitScaleFactor", "double", "Number", "", {1});
        whole(p, "TimeMode", "enum", "", 3); // 60 a second
        prop(p, "CustomFrameRate", "double", "Number", "", {60});
    }
    Node& root(Node& top, const Scene& s)
    {
        Node& d = top.add("Documents");
        d.add("Count").i32(1);
        Node& one = d.add("Document");
        one.i64(++last).str("Scene").str("Scene");
        Node& p = one.add("Properties70");
        p.add("P").str("SourceObject").str("object").str("").str("");
        p.add("P").str("ActiveAnimStackName").str("KString").str("").str("").str(s.clips.empty() ? "" : s.clips[0].name);
        one.add("RootNode").i64(0);
        top.add("References");
        definitions = &top.add("Definitions");
        definitions->add("Version").i32(100);
        definitionCount = &definitions->add("Count");
        Node& g = definitions->add("ObjectType");
        g.str("GlobalSettings"); g.add("Count").i32(1);
        return top.add("Objects");
    }
    int64_t model(Node& objects, const std::string& name, const char* type, const Key& at)
    {
        Node& m = object(objects, "Model", name, "Model", type);
        m.add("Version").i32(232);
        Node& p = m.add("Properties70");
        whole(p, "RotationActive", "bool", "", 1); whole(p, "InheritType", "enum", "", 1); whole(p, "DefaultAttributeIndex", "int", "Integer", 0);
        prop(p, "Lcl Translation", "Lcl Translation", "", "A", {at[3] * 100.0, at[4] * 100.0, at[5] * 100.0});
        prop(p, "Lcl Rotation", "Lcl Rotation", "", "A", {at[0] * 180.0 / PI, at[1] * 180.0 / PI, at[2] * 180.0 / PI}); // (x first, then y, then z: the same order as the game's)
        prop(p, "Lcl Scaling", "Lcl Scaling", "", "A", {1, 1, 1});
        m.add("Shading").flag(true); m.add("Culling").str("CullingOff");
        return last;
    }
    void geometry(Node& objects, const Mesh& m, const Points& at)
    {
        std::vector<double> places, normals, uvs, colours;
        std::vector<int32_t> faces, uvOf, material;
        for (const Corner& c : at.at) for (const float f : c.at) places.push_back(double(f) * 100);
        int32_t before = 0, which = 0;
        for (const Part& p : m.parts) {
            for (const Corner& c : p.corners) { uvs.push_back(c.uv[0]); uvs.push_back(1.0 - c.uv[1]); if (m.colours) { for (const float f : c.colour) colours.push_back(f); } }
            for (size_t i = 0; i < p.index.size(); ++i) {
                const int32_t k = before + int32_t(p.index[i]), v = int32_t(at.of[size_t(k)]);
                faces.push_back(i % 3 == 2 ? ~v : v); uvOf.push_back(k);
                if (m.normals) for (const float f : p.corners[p.index[i]].normal) normals.push_back(f);
                if (i % 3 == 0) material.push_back(which);
            }
            before += int32_t(p.corners.size()); ++which;
        }
        Node& g = object(objects, "Geometry", m.name, "Geometry", "Mesh");
        g.add("GeometryVersion").i32(124);
        g.add("Vertices").list('d', places); g.add("PolygonVertexIndex").list('i', faces);
        Node layer("Layer");
        layer.i32(0).add("Version").i32(100);
        const auto element = [&](const char* kind, const char* name, const char* by, const char* how) -> Node& {
            Node& e = g.add(kind);
            e.i32(0).add("Version").i32(101);
            e.add("Name").str(name); e.add("MappingInformationType").str(by); e.add("ReferenceInformationType").str(how);
            Node& l = layer.add("LayerElement");
            l.add("Type").str(kind); l.add("TypedIndex").i32(0);
            return e;
        };
        if (m.normals) element("LayerElementNormal", "", "ByPolygonVertex", "Direct").add("Normals").list('d', normals);
        else element("LayerElementSmoothing", "", "ByPolygon", "Direct").add("Smoothing").list('i', std::vector<int32_t>(material.size(), 0)); // flat
        { Node& e = element("LayerElementUV", "UVMap", "ByPolygonVertex", "IndexToDirect"); e.add("UV").list('d', uvs); e.add("UVIndex").list('i', uvOf); }
        if (m.colours) { Node& e = element("LayerElementColor", "Color", "ByPolygonVertex", "IndexToDirect"); e.add("Colors").list('d', colours); e.add("ColorIndex").list('i', uvOf); }
        element("LayerElementMaterial", "", "ByPolygon", "IndexToDirect").add("Materials").list('i', material);
        g.kids.push_back(std::make_unique<Node>(std::move(layer)));
    }
    void skin(Node& objects, const Scene& s, const Points& at, const std::vector<int64_t>& bones, int64_t shape)
    {
        object(objects, "Deformer", "", "Deformer", "Skin").add("Version").i32(101);
        const int64_t skin = last;
        connect(skin, shape);
        std::vector<std::vector<int32_t>> index(bones.size());
        std::vector<std::vector<double>> weight(bones.size());
        for (size_t i = 0; i < at.at.size(); ++i) for (int b = 0; b < 4; ++b) if (at.at[i].weight[b] > 0) { index[at.at[i].bone[b]].push_back(int32_t(i)); weight[at.at[i].bone[b]].push_back(at.at[i].weight[b]); }
        for (size_t i = 0; i < bones.size(); ++i) if (!index[i].empty()) {
            Node& c = object(objects, "Deformer", s.joints[i].name, "SubDeformer", "Cluster");
            c.add("Version").i32(100); c.add("UserData").str("").str("");
            c.add("Indexes").list('i', index[i]); c.add("Weights").list('d', weight[i]);
            c.add("Transform").list('d', matrix(inverse(s.joints[i].at))); c.add("TransformLink").list('d', matrix(s.joints[i].at)); c.add("TransformAssociateModel").list('d', matrix({}));
            connect(last, skin); connect(bones[i], last);
        }
    }
    void moves(Node& objects, Node& takes, const Clip& c, const std::vector<int64_t>& bones, const Moving& used)
    {
        const int64_t end = ticks(c.frames - 1);
        const size_t n = bones.size();
        Node& stack = object(objects, "AnimationStack", c.name, "AnimStack", "");
        const int64_t stackId = last;
        Node& p = stack.add("Properties70");
        time(p, "LocalStart", 0); time(p, "LocalStop", end); time(p, "ReferenceStart", 0); time(p, "ReferenceStop", end);
        object(objects, "AnimationLayer", c.name, "AnimLayer", "");
        const int64_t layer = last;
        connect(layer, stackId);
        std::vector<int64_t> every(c.frames);
        for (uint32_t t = 0; t < c.frames; ++t) every[t] = ticks(t);
        static constexpr const char *kinds3[3] = {"R", "T", "S"}, *names[3] = {"Lcl Rotation", "Lcl Translation", "Lcl Scaling"}, *axes[3] = {"d|X", "d|Y", "d|Z"};
        for (size_t b = 0; b < n; ++b) for (size_t kind = 0; kind < 3; ++kind) {
            if (!used[b][kind]) continue;
            const size_t from = kind * 3, wide = kind == 2 ? 1 : 3;
            const auto key = [&](uint32_t t) -> const Key& { return c.keys[t * n + b]; };
            bool still = true;
            for (uint32_t t = 1; t < c.frames && still; ++t) still = !differs(key(t), key(0), from, from + wide);
            const double factor = kind == 0 ? 180.0 / PI : kind == 1 ? 100.0 : 1.0;
            Node& cn = object(objects, "AnimationCurveNode", kinds3[kind], "AnimCurveNode", "");
            const int64_t node = last;
            Node& q = cn.add("Properties70");
            for (size_t e = 0; e < 3; ++e) prop(q, axes[e], "Number", "", "A", {key(0)[from + (wide == 1 ? 0 : e)] * factor});
            connect(node, layer); connect(node, bones[b], names[kind]);
            for (size_t e = 0; e < 3; ++e) {
                std::vector<int64_t> when = every;
                std::vector<float> value;
                if (still && c.frames > 1) { when = {0, end}; }
                for (uint32_t t = 0; t < c.frames; t += still && c.frames > 1 ? c.frames - 1 : 1) value.push_back(float(key(t)[from + (wide == 1 ? 0 : e)] * factor));
                Node& a = object(objects, "AnimationCurve", "", "AnimCurve", "");
                a.add("Default").f64(value[0]); a.add("KeyVer").i32(4008);
                a.add("KeyTime").list('l', when); a.add("KeyValueFloat").list('f', value);
                a.add("KeyAttrFlags").list('i', std::vector<int32_t>{0x6104}); // straight from key to key
                a.add("KeyAttrDataFloat").list('f', std::vector<float>{0, 0, 9.419963346924634e-30f, 0}); a.add("KeyAttrRefCount").list('i', std::vector<int32_t>{int32_t(value.size())});
                connect(last, node, axes[e]);
            }
        }
        Node& t = takes.add("Take");
        t.str(c.name); t.add("FileName").str(plain(c.name) + ".tak"); t.add("LocalTime").i64(0).i64(end); t.add("ReferenceTime").i64(0).i64(end);
    }
};

// ---------------------------------------------------------------- DAE: COLLADA 1.4.1, pictures beside it; one move at most
inline bool dae(const Scene& s, const fs::path& folder, const std::string& name)
{
    Text o;
    const size_t n = s.joints.size();
    const auto matrix = [&](const Place& p, float size) { for (int k = 0; k < 3; ++k) o << p.m[0][k] * size << " " << p.m[1][k] * size << " " << p.m[2][k] * size << " " << p.m[3][k] << " "; o << "0 0 0 1"; };
    const auto source = [&](const std::string& id, const std::string& values, size_t count, std::initializer_list<const char*> names) {
        o << "<source id=\"" << id << "\"><float_array id=\"" << id << "-a\" count=\"" << count * names.size() << "\">" << values << "</float_array><technique_common><accessor source=\"#" << id << "-a\" count=\"" << count << "\" stride=\"" << names.size() << "\">";
        for (const char* p : names) o << "<param name=\"" << p << "\" type=\"float\"/>";
        o << "</accessor></technique_common></source>\n";
    };
    o << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<COLLADA xmlns=\"http://www.collada.org/2005/11/COLLADASchema\" version=\"1.4.1\">\n<asset><contributor><authoring_tool>DW3 Asset Viewer</authoring_tool></contributor>"
         "<created>1970-01-01T00:00:00</created><modified>1970-01-01T00:00:00</modified><unit name=\"meter\" meter=\"1\"/><up_axis>Y_UP</up_axis></asset>\n<library_images>\n";
    for (size_t i = 0; i < s.pictures.size(); ++i) o << "<image id=\"picture_" << i << "\" name=\"picture_" << i << "\"><init_from>" << pictureName(s, i) << ".png</init_from></image>\n";
    o << "</library_images>\n<library_effects>\n";
    for (size_t i = 0; i < s.looks.size(); ++i) {
        const Look& l = s.looks[i];
        const char *u = s.pictures[size_t(l.picture)].clampU ? "CLAMP" : "WRAP", *v = s.pictures[size_t(l.picture)].clampV ? "CLAMP" : "WRAP";
        o << "<effect id=\"look_" << i << "-fx\"><profile_COMMON><newparam sid=\"surface\"><surface type=\"2D\"><init_from>picture_" << l.picture << "</init_from></surface></newparam><newparam sid=\"sampler\"><sampler2D><source>surface</source><wrap_s>" << u
          << "</wrap_s><wrap_t>" << v << "</wrap_t></sampler2D></newparam><technique sid=\"common\"><lambert><diffuse><texture texture=\"sampler\" texcoord=\"UVMap\"/></diffuse>";
        if (l.kind) o << "<transparent opaque=\"A_ONE\"><texture texture=\"sampler\" texcoord=\"UVMap\"/></transparent><transparency><float>" << l.alpha << "</float></transparency>";
        o << "</lambert></technique></profile_COMMON></effect>\n";
    }
    o << "</library_effects>\n<library_materials>\n";
    for (size_t i = 0; i < s.looks.size(); ++i) o << "<material id=\"look_" << i << "\" name=\"" << pictureName(s, size_t(s.looks[i].picture)) << (s.looks[i].kind == 2 ? "_clear" : "") << "\"><instance_effect url=\"#look_" << i << "-fx\"/></material>\n";
    o << "</library_materials>\n<library_geometries>\n";
    std::vector<Points> all;
    for (const Mesh& m : s.meshes) {
        const std::string id = "shape_" + std::to_string(all.size());
        all.push_back(points(m, n > 0, false));
        const Points& p = all.back();
        Text at, normal, uv, colour;
        size_t corners = 0, flat = 0;
        for (const Corner& c : p.at) at << c.at[0] << " " << c.at[1] << " " << c.at[2] << " ";
        for (const Part& part : m.parts) for (const Corner& c : part.corners) {
            if (m.normals) normal << c.normal[0] << " " << c.normal[1] << " " << c.normal[2] << " ";
            uv << c.uv[0] << " " << 1 - c.uv[1] << " "; colour << c.colour[0] << " " << c.colour[1] << " " << c.colour[2] << " ";
            ++corners;
        }
        if (!m.normals) for (const Part& part : m.parts) for (size_t i = 0; i < part.index.size(); i += 3) { const Vector3 v = facing(part, i); normal << v.x << " " << v.y << " " << v.z << " "; ++flat; }
        o << "<geometry id=\"" << id << "\" name=\"" << marked(m.name) << "\"><mesh>\n";
        source(id + "-at", at.s, p.at.size(), {"X", "Y", "Z"});
        source(id + "-normal", normal.s, m.normals ? corners : flat, {"X", "Y", "Z"});
        source(id + "-uv", uv.s, corners, {"S", "T"});
        if (m.colours) source(id + "-colour", colour.s, corners, {"R", "G", "B"});
        o << "<vertices id=\"" << id << "-v\"><input semantic=\"POSITION\" source=\"#" << id << "-at\"/></vertices>\n";
        size_t before = 0, face = 0;
        for (const Part& part : m.parts) {
            o << "<triangles material=\"look_" << part.look << "\" count=\"" << part.index.size() / 3 << "\"><input semantic=\"VERTEX\" source=\"#" << id << "-v\" offset=\"0\"/>";
            o << "<input semantic=\"NORMAL\" source=\"#" << id << "-normal\" offset=\"" << (m.normals ? 1 : 2) << "\"/>";
            o << "<input semantic=\"TEXCOORD\" source=\"#" << id << "-uv\" offset=\"1\" set=\"0\"/>";
            if (m.colours) o << "<input semantic=\"COLOR\" source=\"#" << id << "-colour\" offset=\"1\" set=\"0\"/>";
            o << "<p>";
            for (size_t i = 0; i < part.index.size(); ++i) { const size_t k = before + part.index[i]; o << p.of[k] << " " << k << " "; if (!m.normals) o << face + i / 3 << " "; }
            face += part.index.size() / 3;
            o << "</p></triangles>\n";
            before += part.corners.size();
        }
        o << "</mesh></geometry>\n";
    }
    o << "</library_geometries>\n";
    if (n) {
        o << "<library_controllers>\n";
        for (size_t i = 0; i < s.meshes.size(); ++i) {
            const std::string id = "skin_" + std::to_string(i);
            o << "<controller id=\"" << id << "\"><skin source=\"#shape_" << i << "\"><bind_shape_matrix>1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1</bind_shape_matrix>\n<source id=\"" << id << "-j\"><Name_array id=\"" << id << "-j-a\" count=\"" << n << "\">";
            for (const Joint& j : s.joints) o << j.name << " ";
            o << "</Name_array><technique_common><accessor source=\"#" << id << "-j-a\" count=\"" << n << "\" stride=\"1\"><param name=\"JOINT\" type=\"name\"/></accessor></technique_common></source>\n<source id=\"" << id << "-b\"><float_array id=\"" << id << "-b-a\" count=\"" << n * 16 << "\">";
            for (const Joint& j : s.joints) { matrix(inverse(j.at), 1); o << " "; }
            o << "</float_array><technique_common><accessor source=\"#" << id << "-b-a\" count=\"" << n << "\" stride=\"16\"><param name=\"TRANSFORM\" type=\"float4x4\"/></accessor></technique_common></source>\n";
            Text weights, counts, pairs;
            size_t k = 0;
            for (const Corner& c : all[i].at) {
                counts << bonesOf(c) << " ";
                for (int b = 0; b < bonesOf(c); ++b) { weights << c.weight[b] << " "; pairs << c.bone[b] << " " << k++ << " "; }
            }
            source(id + "-w", weights.s, k, {"WEIGHT"});
            o << "<joints><input semantic=\"JOINT\" source=\"#" << id << "-j\"/><input semantic=\"INV_BIND_MATRIX\" source=\"#" << id << "-b\"/></joints>\n<vertex_weights count=\"" << all[i].at.size() << "\"><input semantic=\"JOINT\" source=\"#" << id
              << "-j\" offset=\"0\"/><input semantic=\"WEIGHT\" source=\"#" << id << "-w\" offset=\"1\"/><vcount>" << counts.s << "</vcount><v>" << pairs.s << "</v></vertex_weights></skin></controller>\n";
        }
        o << "</library_controllers>\n";
    }
    if (!s.clips.empty()) {
        const Clip& c = s.clips[0];
        Text times;
        for (uint32_t t = 0; t < c.frames; ++t) times << float(t) / 60 << " ";
        o << "<library_animations>\n";
        for (size_t b = 0; b < n; ++b) {
            const std::string id = "move_" + s.joints[b].name;
            o << "<animation id=\"" << id << "\">";
            source(id + "-t", times.s, c.frames, {"TIME"});
            o << "<source id=\"" << id << "-m\"><float_array id=\"" << id << "-m-a\" count=\"" << c.frames * 16 << "\">";
            for (uint32_t t = 0; t < c.frames; ++t) { const Key& k = c.keys[t * n + b]; matrix(turned(k.data(), k.data() + 3), k[6]); o << " "; }
            o << "</float_array><technique_common><accessor source=\"#" << id << "-m-a\" count=\"" << c.frames << "\" stride=\"16\"><param name=\"TRANSFORM\" type=\"float4x4\"/></accessor></technique_common></source><source id=\"" << id << "-i\"><Name_array id=\"" << id << "-i-a\" count=\"" << c.frames << "\">";
            for (uint32_t t = 0; t < c.frames; ++t) o << "LINEAR ";
            o << "</Name_array><technique_common><accessor source=\"#" << id << "-i-a\" count=\"" << c.frames << "\" stride=\"1\"><param name=\"INTERPOLATION\" type=\"name\"/></accessor></technique_common></source><sampler id=\"" << id << "-s\"><input semantic=\"INPUT\" source=\"#" << id
              << "-t\"/><input semantic=\"OUTPUT\" source=\"#" << id << "-m\"/><input semantic=\"INTERPOLATION\" source=\"#" << id << "-i\"/></sampler><channel source=\"#" << id << "-s\" target=\"" << s.joints[b].name << "/transform\"/></animation>\n";
        }
        o << "</library_animations>\n";
    }
    o << "<library_visual_scenes><visual_scene id=\"scene\" name=\"scene\">\n";
    if (n) o << "<node id=\"" << plain(s.name) << "\" name=\"" << marked(s.name) << "\" type=\"NODE\"><matrix sid=\"transform\">1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1</matrix>\n";
    const auto node = [&](auto&& self, size_t i) -> void {
        const Joint& j = s.joints[i];
        o << "<node id=\"" << j.name << "\" sid=\"" << j.name << "\" name=\"" << j.name << "\" type=\"JOINT\"><matrix sid=\"transform\">"; matrix(turned(j.rest.data(), j.rest.data() + 3), 1); o << "</matrix>\n";
        for (size_t k = i + 1; k < n; ++k) if (s.joints[k].parent == int(i)) self(self, k);
        o << "</node>\n";
    };
    for (size_t i = 0; i < n; ++i) if (s.joints[i].parent < 0) node(node, i);
    for (size_t i = 0; i < s.meshes.size(); ++i) {
        o << "<node id=\"node_" << i << "\" name=\"" << marked(s.meshes[i].name) << "\" type=\"NODE\"><instance_" << (n ? "controller url=\"#skin_" : "geometry url=\"#shape_") << i << "\">";
        for (size_t k = 0; k < n; ++k) if (s.joints[k].parent < 0) o << "<skeleton>#" << s.joints[k].name << "</skeleton>";
        o << "<bind_material><technique_common>";
        for (const Part& p : s.meshes[i].parts) o << "<instance_material symbol=\"look_" << p.look << "\" target=\"#look_" << p.look << "\"><bind_vertex_input semantic=\"UVMap\" input_semantic=\"TEXCOORD\" input_set=\"0\"/></instance_material>";
        o << "</technique_common></bind_material></instance_" << (n ? "controller" : "geometry") << "></node>\n";
    }
    if (n) o << "</node>\n";
    o << "</visual_scene></library_visual_scenes>\n<scene><instance_visual_scene url=\"#scene\"/></scene>\n</COLLADA>\n";
    bool ok = put(folder / (name + ".dae"), o.s);
    for (size_t i = 0; i < s.pictures.size(); ++i) ok &= put(folder / (pictureName(s, i) + ".png"), picture(s.pictures[i], "png"));
    return ok;
}

// ---------------------------------------------------------------- USDZ: one move at most
inline std::string usdz(const Scene& s)
{
    Text o;
    const size_t n = s.joints.size();
    std::vector<std::string> paths;
    for (const Joint& j : s.joints) paths.push_back((j.parent < 0 ? "" : paths[size_t(j.parent)] + "/") + plain(j.name));
    const auto matrix = [&](const Place& p) { o << "("; for (int i = 0; i < 4; ++i) o << (i ? ", (" : "(") << p.m[i][0] << ", " << p.m[i][1] << ", " << p.m[i][2] << (i < 3 ? ", 0)" : ", 1)"); o << ")"; };
    const auto joints = [&] { o << "uniform token[] joints = ["; for (size_t i = 0; i < n; ++i) o << (i ? ", " : "") << "\"" << paths[i] << "\""; o << "]\n"; };
    const uint32_t frames = s.clips.empty() ? 1 : s.clips[0].frames;
    o << "#usda 1.0\n(\ndefaultPrim = \"Model\"\nmetersPerUnit = 1\nupAxis = \"Y\"\nstartTimeCode = 0\nendTimeCode = " << frames - 1 << "\ntimeCodesPerSecond = 60\nframesPerSecond = 60\n)\n\n";
    o << "def " << (n ? "SkelRoot" : "Xform") << " \"Model\" (\nkind = \"component\"\n)\n{\n";
    if (n) {
        o << "def Skeleton \"Skeleton\" (\nprepend apiSchemas = [\"SkelBindingAPI\"]\n)\n{\n"; joints();
        o << "uniform matrix4d[] bindTransforms = ["; for (size_t i = 0; i < n; ++i) { if (i) o << ", "; matrix(s.joints[i].at); }
        o << "]\nuniform matrix4d[] restTransforms = ["; for (size_t i = 0; i < n; ++i) { if (i) o << ", "; matrix(turned(s.joints[i].rest.data(), s.joints[i].rest.data() + 3)); } o << "]\n";
        if (!s.clips.empty()) {
            const Clip& c = s.clips[0];
            o << "rel skel:animationSource = </Model/Skeleton/Move>\ndef SkelAnimation \"Move\"\n{\n"; joints();
            const auto samples = [&](const char* what, auto&& one) { o << what << ".timeSamples = {\n"; for (uint32_t t = 0; t < c.frames; ++t) { o << t << ": ["; for (size_t b = 0; b < n; ++b) { if (b) o << ", "; one(c.keys[t * n + b]); } o << "],\n"; } o << "}\n"; };
            samples("float3[] translations", [&](const Key& k) { o << "(" << k[3] << ", " << k[4] << ", " << k[5] << ")"; });
            samples("quatf[] rotations", [&](const Key& k) { const Quat q = quatOf(k); o << "(" << q.w << ", " << q.x << ", " << q.y << ", " << q.z << ")"; });
            samples("half3[] scales", [&](const Key& k) { o << "(" << k[6] << ", " << k[6] << ", " << k[6] << ")"; });
            o << "}\n";
        }
        o << "}\n";
    }
    for (const Mesh& m : s.meshes) for (size_t k = 0; k < m.parts.size(); ++k) { // a shape for every look
        const Part& p = m.parts[k];
        Box b;
        for (const Corner& c : p.corners) b.add({c.at[0], c.at[1], c.at[2]});
        const auto list = [&](const char* what, auto&& one, const char* end) { o << what << " = ["; for (size_t i = 0; i < p.corners.size(); ++i) { if (i) o << ", "; one(p.corners[i]); } o << "]" << end << "\n"; };
        o << "def Mesh \"" << plain(m.name) << "_" << k + 1 << "\" (\nprepend apiSchemas = [" << (n ? "\"SkelBindingAPI\", " : "") << "\"MaterialBindingAPI\"]\n)\n{\nuniform bool doubleSided = 1\nuniform token subdivisionScheme = \"none\"\n"
          << "float3[] extent = [(" << b.min.x << ", " << b.min.y << ", " << b.min.z << "), (" << b.max.x << ", " << b.max.y << ", " << b.max.z << ")]\nint[] faceVertexCounts = [";
        for (size_t i = 0; i < p.index.size() / 3; ++i) o << (i ? ", 3" : "3");
        o << "]\nint[] faceVertexIndices = ["; for (size_t i = 0; i < p.index.size(); ++i) { if (i) o << ", "; o << p.index[i]; } o << "]\n";
        list("point3f[] points", [&](const Corner& c) { o << "(" << c.at[0] << ", " << c.at[1] << ", " << c.at[2] << ")"; }, "");
        if (m.normals) list("normal3f[] normals", [&](const Corner& c) { o << "(" << c.normal[0] << ", " << c.normal[1] << ", " << c.normal[2] << ")"; }, " (\ninterpolation = \"vertex\"\n)");
        else { o << "normal3f[] normals = ["; for (size_t i = 0; i < p.index.size(); i += 3) { const Vector3 v = facing(p, i); o << (i ? ", (" : "(") << v.x << ", " << v.y << ", " << v.z << ")"; } o << "] (\ninterpolation = \"uniform\"\n)\n"; }
        list("texCoord2f[] primvars:st", [&](const Corner& c) { o << "(" << c.uv[0] << ", " << 1 - c.uv[1] << ")"; }, " (\ninterpolation = \"vertex\"\n)");
        if (m.colours) list("color3f[] primvars:displayColor", [&](const Corner& c) { o << "(" << linear(c.colour[0]) << ", " << linear(c.colour[1]) << ", " << linear(c.colour[2]) << ")"; }, " (\ninterpolation = \"vertex\"\n)");
        if (n) {
            list("int[] primvars:skel:jointIndices", [&](const Corner& c) { for (int k = 0; k < 4; ++k) o << (k ? ", " : "") << c.bone[k]; }, " (\nelementSize = 4\ninterpolation = \"vertex\"\n)");
            list("float[] primvars:skel:jointWeights", [&](const Corner& c) { for (int k = 0; k < 4; ++k) o << (k ? ", " : "") << c.weight[k]; }, " (\nelementSize = 4\ninterpolation = \"vertex\"\n)");
            o << "matrix4d primvars:skel:geomBindTransform = ((1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 1, 0), (0, 0, 0, 1))\nrel skel:skeleton = </Model/Skeleton>\n";
        }
        o << "rel material:binding = </Model/Looks/look_" << p.look + 1 << ">\n}\n";
    }
    o << "def Scope \"Looks\"\n{\n";
    for (size_t i = 0; i < s.looks.size(); ++i) {
        const Look& l = s.looks[i];
        const Picture& p = s.pictures[size_t(l.picture)];
        const std::string at = "/Model/Looks/look_" + std::to_string(i + 1);
        o << "def Material \"look_" << i + 1 << "\"\n{\ntoken outputs:surface.connect = <" << at << "/surface.outputs:surface>\ndef Shader \"surface\"\n{\nuniform token info:id = \"UsdPreviewSurface\"\ncolor3f inputs:diffuseColor.connect = <" << at << "/picture.outputs:rgb>\n";
        if (l.kind == 1) o << "float inputs:opacity.connect = <" << at << "/picture.outputs:a>\nfloat inputs:opacityThreshold = 0.5\n";
        if (l.kind == 2) o << "float inputs:opacity = " << l.alpha << "\n";
        o << "float inputs:roughness = 1\nfloat inputs:metallic = 0\ntoken outputs:surface\n}\ndef Shader \"picture\"\n{\nuniform token info:id = \"UsdUVTexture\"\nasset inputs:file = @textures/" << pictureName(s, size_t(l.picture)) << ".png@\nfloat2 inputs:st.connect = <" << at
          << "/uv.outputs:result>\ntoken inputs:sourceColorSpace = \"sRGB\"\ntoken inputs:wrapS = \"" << (p.clampU ? "clamp" : "repeat") << "\"\ntoken inputs:wrapT = \"" << (p.clampV ? "clamp" : "repeat")
          << "\"\nfloat3 outputs:rgb\nfloat outputs:a\n}\ndef Shader \"uv\"\n{\nuniform token info:id = \"UsdPrimvarReader_float2\"\nstring inputs:varname = \"st\"\nfloat2 outputs:result\n}\n}\n";
    }
    o << "}\n}\n";
    Zip zip(64);
    zip.add("model.usda", o.s);
    for (size_t i = 0; i < s.pictures.size(); ++i) zip.add("textures/" + pictureName(s, i) + ".png", picture(s.pictures[i], "png"));
    return zip.done();
}

// ---------------------------------------------------------------- SMD: the Source engine's models; inches, z is up; a file for the shape and one for every move
inline bool smd(const Scene& s, const fs::path& folder, const std::string& name)
{
    constexpr float kInch = 1 / 0.0254f;
    const size_t n = s.joints.size();
    const Place up{{{1, 0, 0}, {0, 0, 1}, {0, -1, 0}, {0, 0, 0}}};
    Text nodes, o, qc;
    nodes << "version 1\nnodes\n";
    for (size_t i = 0; i < n; ++i) nodes << i << " \"" << s.joints[i].name << "\" " << s.joints[i].parent << "\n";
    if (!n) nodes << "0 \"root\" -1\n";
    nodes << "end\nskeleton\n";
    const auto bone = [&](Text& t, size_t i, Key k, const Key* last) {
        if (s.joints[i].parent < 0) k = turnsOf(turned(k.data(), k.data() + 3) * up, last);
        t << i << " " << k[3] * kInch << " " << k[4] * kInch << " " << k[5] * kInch << " " << k[0] << " " << k[1] << " " << k[2] << "\n";
        return k;
    };
    o << nodes.s << "time 0\n";
    for (size_t i = 0; i < n; ++i) bone(o, i, s.joints[i].rest, nullptr);
    if (!n) o << "0 0 0 0 0 0 0\n";
    o << "end\ntriangles\n";
    for (const Mesh& m : s.meshes) for (const Part& p : m.parts) for (size_t i = 0; i < p.index.size(); i += 3) {
        o << pictureName(s, size_t(s.looks[size_t(p.look)].picture)) << "\n";
        for (size_t e = 0; e < 3; ++e) {
            const Corner& c = p.corners[p.index[i + e]];
            const Vector3 v = Vector3Scale(standing(c.at), kInch), d = standing(c.normal);
            o << c.bone[0] << " " << v.x << " " << v.y << " " << v.z << " " << d.x << " " << d.y << " " << d.z << " " << c.uv[0] << " " << 1 - c.uv[1];
            if (n) { o << " " << bonesOf(c); for (int b = 0; b < bonesOf(c); ++b) o << " " << c.bone[b] << " " << c.weight[b]; }
            o << "\n";
        }
    }
    o << "end\n";
    bool ok = put(folder / (name + ".smd"), o.s);
    qc << "// For studiomdl. Make a .vtf and .vmt from every .tga first and put them where $cdmaterials says.\n$modelname \"dw3/" << name << ".mdl\"\n$cdmaterials \"models/dw3/" << name << "\"\n$body body \"" << name << ".smd\"\n";
    std::error_code none;
    if (!s.clips.empty()) fs::create_directories(folder / "moves", none);
    for (const Clip& c : s.clips) {
        Text t;
        std::vector<Key> last(n);
        t << nodes.s;
        for (uint32_t f = 0; f < c.frames; ++f) { t << "time " << f << "\n"; for (size_t i = 0; i < n; ++i) last[i] = bone(t, i, c.keys[f * n + i], f ? &last[i] : nullptr); }
        t << "end\n";
        const std::string file = plain(c.name);
        ok &= put(folder / "moves" / (file + ".smd"), t.s);
        qc << "$sequence \"" << file << "\" \"moves/" << file << ".smd\" fps 60\n";
    }
    if (s.clips.empty()) qc << "$sequence \"idle\" \"" << name << ".smd\" fps 1\n";
    ok &= put(folder / (name + ".qc"), qc.s);
    for (size_t i = 0; i < s.pictures.size(); ++i) ok &= put(folder / (pictureName(s, i) + ".tga"), picture(s.pictures[i], "tga"));
    return ok;
}
} // namespace take
