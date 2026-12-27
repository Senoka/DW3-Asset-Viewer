// Blender's own file, written without Blender. Part of viewer.cpp.
// A .blend says itself how its records are laid out (its "DNA"), and Blender matches them by name: what is not there becomes nothing.
// So only what is needed is described and written here, with the names Blender 2.93 uses. That version and every newer one read it.
#pragma once
#include "rigwriters.h"

#include <deque>
#include <map>
#include <set>

namespace take {
class Blend {
public:
    std::string write(const Scene& s)
    {
        const size_t bones = s.joints.size();
        const uint64_t scene = fresh(), group = fresh(), rig = bones ? fresh() : 0;
        std::vector<uint64_t> images, materials, objects, meshes, actions;
        for (size_t i = 0; i < s.pictures.size(); ++i) images.push_back(fresh());
        for (size_t i = 0; i < s.looks.size(); ++i) materials.push_back(fresh());
        for (size_t i = 0; i < s.meshes.size(); ++i) { objects.push_back(fresh()); meshes.push_back(fresh()); }
        for (size_t i = 0; i < s.clips.size(); ++i) actions.push_back(fresh());
        edgesOf(s);
        std::vector<uint64_t> shown;
        if (rig) shown.push_back(rig);
        shown.insert(shown.end(), objects.begin(), objects.end());

        Block& g = add("GLOB", "FileGlobal");
        num(g, "subversion", {18}); num(g, "minversion", {290});
        pointer(g, "curscene", scene);
        theScene(s, scene, group);
        Block& c = id("GR", "Collection", s.name, group);
        inCollection(c, shown);
        if (rig) {
            const uint64_t bonesAt = fresh();
            object(s.name, "OB", 25, rig, bonesAt, 0, {});
            Block& o = blocks.back();
            num(o, "dtx", {64}); // seen through the body
            if (!actions.empty()) {
                Block& a = add("DATA", "AnimData");
                pointer(o, "adt", a.at); pointer(a, "action", actions[0]); num(a, "act_influence", {1});
            }
            pose(s, o);
            armature(s, bonesAt);
        }
        for (size_t i = 0; i < s.meshes.size(); ++i) mesh(s, s.meshes[i], objects[i], meshes[i], rig, materials);
        for (size_t i = 0; i < s.looks.size(); ++i) {
            bool colours = false;
            for (const Mesh& m : s.meshes) if (m.colours) for (const Part& p : m.parts) colours |= p.look == int(i);
            material(s, s.looks[i], materials[i], images, colours);
        }
        for (size_t i = 0; i < s.pictures.size(); ++i) image(s, i, images[i]);
        const Moving used = moving(s);
        for (size_t i = 0; i < s.clips.size(); ++i) action(s, s.clips[i], actions[i], used, i > 0);

        size_t bytes = 1 << 16;
        for (const Block& b : blocks) bytes += b.bytes.size() + 32;
        std::string out = "BLENDER-v293";
        out.reserve(bytes);
        for (Block& b : blocks) { while (b.bytes.size() % 4) b.bytes += '\0'; put(out, b.code, b.kind, b.count, b.at, b.bytes); }
        put(out, "DNA1", 0, 1, fresh(), dna());
        put(out, "ENDB", 0, 0, 0, "");
        return out;
    }

private:
    // ---------------------------------------------------------------- how the records are laid out
    static const char* layouts()
    {
        return
            "Link:Link *next;Link *prev\n"
            "ListBase:void *first;void *last\n"
            "ID:void *next;void *prev;ID *newid;Library *lib;char name[66];short flag;int tag;int us;int icon_id;int recalc;IDProperty *properties\n"
            "Library:ID id;char name[1024];char filepath[1024];Library *parent;PackedFile *packedfile;int temp_index;short versionfile;short subversionfile\n" // (Blender asks for this one before anything else)
            "FileGlobal:char subvstr[4];short subversion;short minversion;short minsubversion;bScreen *curscreen;Scene *curscene;ViewLayer *cur_view_layer;int fileflags;int globalf;char filename[1024]\n"
            "AnimData:bAction *action;bAction *tmpact;ListBase nla_tracks;ListBase drivers;ListBase overrides;int flag;int recalc;short act_blendmode;short act_extendmode;float act_influence\n"
            // the scene
            "ImageFormatData:char imtype;char depth;char planes;char flag;char quality;char compress\n"
            "RenderData:ImageFormatData im_format;int cfra;int sfra;int efra;float subframe;int images;int framapto;short threads;float framelen;int frame_step;short size;int xsch;int ysch;short planes;short imtype;int scemode;int mode;"
            "short frs_sec;float frs_sec_base;float xasp;float yasp;float gauss;float dither_intensity;int color_mgt_flag;char pic[1024];char engine[32];float simplify_particles;float simplify_particles_render;short simplify_subsurf;short simplify_subsurf_render;"
            "float unit_line_thickness;float motion_blur_shutter;int preview_pixel_size;int line_thickness_mode\n"
            "UnitSettings:float scale_length;char system;char system_rotation;short flag;char length_unit;char mass_unit;char time_unit;char temperature_unit\n"
            "PhysicsSettings:float gravity[3];int flag\n"
            "AudioData:int mixrate;float main;float speed_of_sound;float doppler_factor;int distance_model;short flag;float volume\n"
            "ColorManagedViewSettings:int flag;char look[64];char view_transform[64];float exposure;float gamma;void *curve_mapping\n"
            "ColorManagedDisplaySettings:char display_device[64]\n"
            "ColorManagedColorspaceSettings:char name[64]\n"
            "View3DShading:char type;char prev_type;char prev_type_wire;char color_type;short flag;char light;char background_type;char cavity_type;char wire_color_type;char studio_light[256];char lookdev_light[256];char matcap[256];"
            "float shadow_intensity;float single_color[3];float studiolight_intensity;float object_outline_color[3];float xray_alpha;float xray_alpha_wire;float cavity_valley_factor;float cavity_ridge_factor;float background_color[3];"
            "float curvature_ridge_factor;float curvature_valley_factor\n"
            "SceneDisplay:float light_direction[3];float shadow_shift;float shadow_focus;float matcap_ssao_distance;float matcap_ssao_attenuation;int matcap_ssao_samples;char viewport_aa;char render_aa;View3DShading shading\n"
            "SceneEEVEE:int flag;int gi_diffuse_bounces;int gi_cubemap_resolution;int gi_visibility_resolution;float gi_irradiance_smoothing;float gi_glossy_clamp;float gi_filter_quality;int taa_samples;int taa_render_samples;int sss_samples;float sss_jitter_threshold;"
            "float ssr_quality;float ssr_max_roughness;float ssr_thickness;float ssr_border_fade;float ssr_firefly_fac;float volumetric_start;float volumetric_end;int volumetric_tile_size;int volumetric_samples;float volumetric_sample_distribution;"
            "float volumetric_light_clamp;int volumetric_shadow_samples;float gtao_distance;float gtao_factor;float gtao_quality;float bokeh_max_size;float bokeh_threshold;float bloom_color[3];float bloom_threshold;float bloom_knee;float bloom_intensity;"
            "float bloom_radius;float bloom_clamp;int motion_blur_max;int motion_blur_steps;int motion_blur_position;float motion_blur_shutter;float motion_blur_depth_scale;int shadow_method;int shadow_cube_size;int shadow_cascade_size;float light_threshold;float overscan\n"
            "View3DCursor:float location[3];float rotation_quaternion[4];float rotation_euler[3];float rotation_axis[3];float rotation_angle;short rotation_mode\n"
            "TransformOrientationSlot:int type;int index_custom;char flag\n"
            "ToolSettings:float vgroup_weight;float doublimit;char automerge;char object_flag;char selectmode;char unwrapper;char uvcalc_flag;char uv_flag;char uv_selectmode;float uvcalc_margin;short autoik_chainlen;float proportional_size;float select_thresh;"
            "short autokey_mode;char keyframe_type;char edge_mode;char transform_pivot_point;char transform_flag;short snap_mode;char snap_node_mode;char snap_uv_mode;short snap_flag;short snap_target;short proportional;short prop_mode;char proportional_objects;"
            "char multipaint;char weightuser;char vgroupsubset;char workspace_tool_type;float normal_vector[3]\n"
            "Scene:ID id;AnimData *adt;Object *camera;World *world;Scene *set;ListBase base;void *basact;View3DCursor cursor;int lay;int layact;short flag;char use_nodes;bNodeTree *nodetree;void *ed;ToolSettings *toolsettings;RenderData r;AudioData audio;ListBase markers;"
            "ListBase transform_spaces;TransformOrientationSlot orientation_slots[4];PhysicsSettings physics_settings;UnitSettings unit;ColorManagedViewSettings view_settings;ColorManagedDisplaySettings display_settings;"
            "ColorManagedColorspaceSettings sequencer_colorspace_settings;ListBase view_layers;Collection *master_collection;SceneDisplay display;SceneEEVEE eevee\n"
            "CollectionObject:CollectionObject *next;CollectionObject *prev;Object *ob\n"
            "CollectionChild:CollectionChild *next;CollectionChild *prev;Collection *collection\n"
            "Collection:ID id;ListBase gobject;ListBase children;void *preview;int layer;float dupli_ofs[3];short flag;short color_tag\n"
            "Base:Base *next;Base *prev;short flag_legacy;short flag;int lay;Object *object\n"
            "LayerCollection:LayerCollection *next;LayerCollection *prev;Collection *collection;short flag;short runtime_flag;ListBase layer_collections;int local_collections_bits\n"
            "ViewLayer:ViewLayer *next;ViewLayer *prev;char name[64];short flag;ListBase object_bases;Base *basact;ListBase layer_collections;LayerCollection *active_collection;int layflag;int passflag;float pass_alpha_threshold;int samples\n"
            // what stands in it
            "Object:ID id;AnimData *adt;short type;short partype;int par1;int par2;int par3;char parsubstr[64];Object *parent;Object *track;bPose *pose;void *data;ListBase defbase;ListBase modifiers;int mode;int restore_mode;Material **mat;char *matbits;int totcol;int actcol;"
            "float loc[3];float dloc[3];float size[3];float dsize[3];float dscale[3];float rot[3];float drot[3];float quat[4];float dquat[4];float rotAxis[3];float drotAxis[3];float rotAngle;float drotAngle;float obmat[4][4];float parentinv[4][4];float constinv[4][4];"
            "int lay;short flag;short colbits;short transflag;short protectflag;short trackflag;short upflag;short nlaflag;short base_flag;short rotmode;char boundtype;char collision_boundtype;short dtx;char dt;char empty_drawtype;float empty_drawsize;float dupfacesca;"
            "short index;short actdef;float col[4];ListBase constraints;ListBase particlesystem;ListBase pc_ids;float ima_ofs[2]\n"
            "ModifierData:ModifierData *next;ModifierData *prev;int type;int mode;short flag;short ui_expand_flag;char name[64];char *error\n"
            "ArmatureModifierData:ModifierData modifier;short deformflag;short multi;Object *object;char defgrp_name[64]\n"
            "bDeformGroup:bDeformGroup *next;bDeformGroup *prev;char name[64];char flag\n"
            "Bone:Bone *next;Bone *prev;IDProperty *prop;Bone *parent;ListBase childbase;char name[64];float roll;float head[3];float tail[3];float bone_mat[3][3];int flag;char inherit_scale_mode;float arm_head[3];float arm_tail[3];float arm_mat[4][4];float arm_roll;float dist;"
            "float weight;float xwidth;float length;float zwidth;float rad_head;float rad_tail;float scaleIn;float scale_in_y;float scaleOut;float scale_out_y;float ease1;float ease2;float size[3];int layer;short segments\n"
            "bPoseChannel:bPoseChannel *next;bPoseChannel *prev;IDProperty *prop;ListBase constraints;char name[64];short flag;short ikflag;short protectflag;short agrp_index;char constflag;Bone *bone;bPoseChannel *parent;ListBase iktree;ListBase siktree;"
            "Object *custom;float custom_scale;bPoseChannel *custom_tx;float loc[3];float size[3];float eul[3];float quat[4];float rotAxis[3];float rotAngle;short rotmode;float chan_mat[4][4];float pose_mat[4][4];float constinv[4][4];float pose_head[3];float pose_tail[3];"
            "float limitmin[3];float limitmax[3];float stiffness[3];float ikstretch;float ikrotweight;float iklinweight;float scaleIn;float scale_in_y;float scaleOut;float scale_out_y\n"
            "bPose:ListBase chanbase;short flag;float ctime;float stride_offset[3];float cyclic_offset[3];ListBase agroups;int active_group;int iksolver;void *ikdata;void *ikparam\n"
            "bArmature:ID id;AnimData *adt;ListBase bonebase;int flag;int drawtype;short deformflag;short pathflag;int layer_used;int layer;int layer_protected;float axes_position\n"
            "CustomDataLayer:int type;int offset;int flag;int active;int active_rnd;int active_clone;int active_mask;int uid;char name[64];void *data\n"
            "CustomData:CustomDataLayer *layers;int typemap[51];int totlayer;int maxlayer;int totsize;void *pool;void *external\n"
            "MVert:float co[3];short no[3];char flag;char bweight\n"
            "MEdge:int v1;int v2;char crease;char bweight;short flag\n"
            "MPoly:int loopstart;int totloop;short mat_nr;char flag;char pad\n"
            "MLoop:int v;int e\n"
            "MLoopUV:float uv[2];int flag\n"
            "MLoopCol:uchar r;uchar g;uchar b;uchar a\n"
            "vec2s:short x;short y\n"
            "MDeformWeight:int def_nr;float weight\n"
            "MDeformVert:MDeformWeight *dw;int totweight;int flag\n"
            "Mesh:ID id;AnimData *adt;void *key;Material **mat;MPoly *mpoly;MLoop *mloop;MLoopUV *mloopuv;MLoopCol *mloopcol;MVert *mvert;MEdge *medge;MDeformVert *dvert;CustomData vdata;CustomData edata;CustomData fdata;CustomData pdata;CustomData ldata;"
            "int totvert;int totedge;int totface;int totselect;int totpoly;int totloop;int act_face;float loc[3];float size[3];short texflag;short flag;float smoothresh;char cd_flag;char subdiv;char subdivr;char subsurftype;char editflag;short totcol;"
            "float remesh_voxel_size;float remesh_voxel_adaptivity;char remesh_mode\n"
            // how it looks
            "Material:ID id;AnimData *adt;short flag;float r;float g;float b;float a;float specr;float specg;float specb;float alpha;float spec;float roughness;float metallic;char use_nodes;char pr_type;short pr_texture;short pr_flag;short index;bNodeTree *nodetree;"
            "float line_col[4];short paint_active_slot;short paint_clone_slot;float alpha_threshold;float refract_depth;char blend_method;char blend_shadow;char blend_flag\n"
            "bNodeSocketValueFloat:int subtype;float value;float min;float max\n"
            "bNodeSocketValueVector:int subtype;float value[3];float min;float max\n"
            "bNodeSocketValueRGBA:float value[4]\n"
            "bNodeSocket:bNodeSocket *next;bNodeSocket *prev;char identifier[64];char name[64];void *storage;short type;short flag;short limit;short in_out;void *typeinfo;char idname[64];void *default_value;char display_shape;char label[64]\n"
            "bNode:bNode *next;bNode *prev;char name[64];int flag;short type;short custom1;short custom2;float custom3;float custom4;char idname[64];void *typeinfo;ListBase inputs;ListBase outputs;bNode *parent;ID *id;void *storage;float locx;float locy;float width;float height;"
            "float miniwidth;char label[64];float color[3]\n"
            "bNodeLink:bNodeLink *next;bNodeLink *prev;bNode *fromnode;bNode *tonode;bNodeSocket *fromsock;bNodeSocket *tosock;int flag\n"
            "bNodeTree:ID id;AnimData *adt;void *typeinfo;char idname[64];float view_center[2];ListBase nodes;ListBase links;int type;int cur_index;int flag\n"
            "ImageUser:Scene *scene;int framenr;int frames;int offset;int sfra;char cycl;char ok;short pass;int tile;short multi_index;short view;short layer;short flag\n"
            "TexMapping:float loc[3];float rot[3];float size[3];int flag;char projx;char projy;char projz;char mapping;int type;float mat[4][4];float min[3];float max[3]\n"
            "ColorMapping:float bright;float contrast;float saturation;int flag;float blend_color[3];float blend_factor;int blend_type\n"
            "NodeTexBase:TexMapping tex_mapping;ColorMapping color_mapping\n"
            "NodeTexImage:NodeTexBase base;ImageUser iuser;int color_space;int projection;float projection_blend;int interpolation;int extension\n"
            "NodeShaderVertexColor:char layer_name[64]\n"
            "PackedFile:int size;int seek;void *data\n"
            "ImagePackedFile:ImagePackedFile *next;ImagePackedFile *prev;PackedFile *packedfile;char filepath[1024]\n"
            "ImageTile:ImageTile *next;ImageTile *prev;int tile_number;char label[64]\n"
            "Image:ID id;AnimData *adt;char name[1024];int flag;short source;short type;int lastframe;PackedFile *packedfile;ListBase packedfiles;void *preview;int gen_x;int gen_y;char gen_type;char gen_flag;short gen_depth;float gen_color[4];float aspx;float aspy;"
            "ColorManagedColorspaceSettings colorspace_settings;char alpha_mode;char eye;char views_format;int active_tile_index;ListBase tiles;ListBase views\n"
            // how it moves
            "BezTriple:float vec[3][3];float alfa;float weight;float radius;char ipo;uchar h1;uchar h2;uchar f1;uchar f2;uchar f3;char hide;char easing;float back;float amplitude;float period;char auto_handle_type\n"
            "bActionGroup:bActionGroup *next;bActionGroup *prev;ListBase channels;int flag;int customCol;char name[64]\n"
            "FCurve:FCurve *next;FCurve *prev;bActionGroup *grp;void *driver;ListBase modifiers;BezTriple *bezt;void *fpt;int totvert;float curval;short flag;short extend;char auto_smoothing;int array_index;char *rna_path;int color_mode;float color[3];float prev_norm_factor;float prev_offset\n"
            "bAction:ID id;ListBase curves;ListBase chanbase;ListBase groups;ListBase markers;int flag;int active_marker;int idroot\n";
    }
    struct Member { std::string kind, name; int type = 0, title = 0; size_t offset = 0, bytes = 0, one = 0; };
    struct Kind { std::string name; int type = 0; size_t bytes = 0; std::vector<Member> members; std::map<std::string, size_t, std::less<>> find; };
    // The layouts, read once. The first types have fixed places.
    struct Book {
        std::vector<std::string> titles, types{"char", "uchar", "short", "ushort", "int", "long", "ulong", "float", "double", "void", "int64_t", "uint64_t"};
        std::vector<size_t> sizes{1, 1, 2, 2, 4, 8, 8, 4, 8, 0, 8, 8};
        std::vector<Kind> kinds;
        std::map<std::string, size_t, std::less<>> find;
        int type(const std::string& t) { const auto i = std::find(types.begin(), types.end(), t); if (i != types.end()) return int(i - types.begin()); types.push_back(t); sizes.push_back(0); return int(types.size()) - 1; }
        int title(const std::string& t) { const auto i = std::find(titles.begin(), titles.end(), t); if (i != titles.end()) return int(i - titles.begin()); titles.push_back(t); return int(titles.size()) - 1; }
        void member(Kind& k, const std::string& kind, const std::string& name, size_t bytes, size_t one)
        {
            k.find[name.substr(name.find_first_not_of('*'), name.find('[') == std::string::npos ? std::string::npos : name.find('[') - name.find_first_not_of('*'))] = k.members.size();
            k.members.push_back({kind, name, type(kind), title(name), k.bytes, bytes, one});
            k.bytes += bytes;
        }
        Book()
        {
            std::vector<size_t> strict(types.size(), 1); // what a type wants its place to be a multiple of
            const std::string_view text = layouts();
            for (size_t at = 0; at < text.size();) {
                const size_t line = text.find('\n', at), colon = text.find(':', at);
                Kind k;
                k.name = text.substr(at, colon - at); k.type = type(k.name);
                size_t most = 4;
                int pads = 0;
                const auto pad = [&](size_t to) { if (const size_t n = (to - k.bytes % to) % to) member(k, "char", "_pad" + std::to_string(pads++) + "[" + std::to_string(n) + "]", n, 1); };
                for (size_t p = colon + 1; p < line;) {
                    const size_t end = std::min(line, text.find(';', p)), gap = text.find(' ', p);
                    const std::string kind(text.substr(p, gap - p)), name(text.substr(gap + 1, end - gap - 1));
                    const size_t one = name[0] == '*' ? 8 : sizes[size_t(type(kind))];
                    size_t many = 1;
                    for (size_t b = name.find('['); b != std::string::npos; b = name.find('[', b + 1)) many *= size_t(std::atoi(name.c_str() + b + 1));
                    const size_t want = name[0] == '*' ? 8 : find.count(kind) ? strict[find[kind]] : one;
                    pad(want); most = std::max(most, want);
                    member(k, kind, name, one * many, one);
                    p = end + 1;
                }
                pad(k.name == "MLoopCol" || k.name == "vec2s" ? 1 : most);
                sizes[size_t(k.type)] = k.bytes;
                strict.resize(std::max(strict.size(), kinds.size() + 1)); strict[kinds.size()] = most;
                find[k.name] = kinds.size(); kinds.push_back(std::move(k));
                at = line + 1;
            }
        }
    };
    static Book& book() { static Book b; return b; }
    static std::string dna()
    {
        Book& b = book();
        std::string o = "SDNA";
        const auto word = [&](uint32_t v) { o.append(reinterpret_cast<const char*>(&v), 4); };
        const auto half = [&](size_t v) { const uint16_t h = uint16_t(v); o.append(reinterpret_cast<const char*>(&h), 2); };
        const auto even = [&] { while (o.size() % 4) o += '\0'; };
        o += "NAME"; word(uint32_t(b.titles.size())); for (const std::string& t : b.titles) { o += t; o += '\0'; } even();
        o += "TYPE"; word(uint32_t(b.types.size())); for (const std::string& t : b.types) { o += t; o += '\0'; } even();
        o += "TLEN"; for (const size_t n : b.sizes) half(n); even();
        o += "STRC"; word(uint32_t(b.kinds.size()));
        for (const Kind& k : b.kinds) { half(size_t(k.type)); half(k.members.size()); for (const Member& m : k.members) { half(size_t(m.type)); half(size_t(m.title)); } }
        return o;
    }

    // ---------------------------------------------------------------- the records
    struct Block { std::string code; int kind = 0, count = 1; uint64_t at = 0; std::string bytes; };
    std::deque<Block> blocks;
    uint64_t next = 0x10000;
    uint64_t fresh() { return next += 16; }
    static void put(std::string& o, std::string code, int kind, int count, uint64_t at, const std::string& bytes)
    {
        code.resize(4, '\0');
        const int32_t size = int32_t(bytes.size()), two[2] = {kind, count};
        o += code; o.append(reinterpret_cast<const char*>(&size), 4); o.append(reinterpret_cast<const char*>(&at), 8); o.append(reinterpret_cast<const char*>(two), 8); o += bytes;
    }
    static size_t kindOf(std::string_view kind) { const auto i = book().find.find(kind); return i->second; }
    Block& add(const char* code, std::string_view kind, uint64_t at = 0)
    {
        const size_t k = kindOf(kind);
        blocks.push_back({code, int(k), 1, at ? at : fresh(), std::string(book().kinds[k].bytes, '\0')});
        return blocks.back();
    }
    template <class T> uint64_t many(std::string_view kind, const std::vector<T>& v) // records made elsewhere
    {
        if (v.empty()) return 0;
        blocks.push_back({"DATA", int(kindOf(kind)), int(v.size()), fresh(), std::string(reinterpret_cast<const char*>(v.data()), v.size() * sizeof(T))});
        return blocks.back().at;
    }
    uint64_t raw(std::string bytes)
    {
        blocks.push_back({"DATA", 0, 1, fresh(), std::move(bytes)});
        return blocks.back().at;
    }
    static std::pair<char*, const Member*> spot(Block& b, std::string_view path) // "r.im_format.imtype"
    {
        const Kind* k = &book().kinds[size_t(b.kind)];
        size_t at = 0;
        for (;;) {
            const size_t dot = path.find('.');
            const Member& m = k->members[k->find.find(path.substr(0, dot))->second];
            at += m.offset;
            if (dot == std::string_view::npos) return {b.bytes.data() + at, &m};
            k = &book().kinds[kindOf(m.kind)]; path = path.substr(dot + 1);
        }
    }
    static void num(Block& b, std::string_view path, std::initializer_list<double> v)
    {
        auto [p, m] = spot(b, path);
        for (const double x : v) {
            if (m->type == 7) { const float f = float(x); std::memcpy(p, &f, 4); }
            else { const int64_t i = int64_t(x); std::memcpy(p, &i, m->one); }
            p += m->one;
        }
    }
    static void text(Block& b, std::string_view path, const std::string& s) { auto [p, m] = spot(b, path); std::memcpy(p, s.data(), std::min(s.size(), m->bytes - 1)); }
    static void pointer(Block& b, std::string_view path, uint64_t to) { std::memcpy(spot(b, path).first, &to, 8); }
    static void list(Block& b, std::string_view path, const std::vector<Block*>& all)
    {
        for (size_t i = 0; i < all.size(); ++i) { pointer(*all[i], "next", i + 1 < all.size() ? all[i + 1]->at : 0); pointer(*all[i], "prev", i ? all[i - 1]->at : 0); }
        if (all.empty()) return;
        const uint64_t ends[2] = {all.front()->at, all.back()->at};
        std::memcpy(spot(b, path).first, ends, 16);
    }
    std::map<std::string, int> taken;
    static std::string shorter(const std::string& s, size_t n) { size_t k = std::min(s.size(), n); while (k && k < s.size() && (static_cast<unsigned char>(s[k]) & 0xC0) == 0x80) --k; return s.substr(0, k); }
    std::string once(const std::string& group, const std::string& name) // no two of a kind may have one name
    {
        std::string n = shorter(name.empty() ? "Unnamed" : name, 58);
        const std::string stem = n;
        for (int i = 1; taken[group + n]++; ++i) { char t[8]; std::snprintf(t, sizeof(t), ".%03d", i); n = stem + t; }
        return n;
    }
    Block& id(const char* code, const char* kind, const std::string& name, uint64_t at)
    {
        Block& b = add(code, kind, at);
        text(b, "id.name", code + once(code, name)); num(b, "id.us", {1});
        return b;
    }

    // ---------------------------------------------------------------- the scene
    void inCollection(Block& c, const std::vector<uint64_t>& shown)
    {
        std::vector<Block*> all;
        for (const uint64_t o : shown) { Block& e = add("DATA", "CollectionObject"); pointer(e, "ob", o); all.push_back(&e); }
        list(c, "gobject", all);
    }
    void theScene(const Scene& s, uint64_t at, uint64_t group)
    {
        Block& b = id("SC", "Scene", "Scene", at);
        uint32_t frames = 0;
        if (!s.clips.empty()) frames = s.clips[0].frames;
        num(b, "r.cfra", {1}); num(b, "r.sfra", {1}); num(b, "r.efra", {double(frames > 1 ? frames : 250)}); num(b, "r.frs_sec", {60}); num(b, "r.frs_sec_base", {1}); num(b, "r.frame_step", {1});
        num(b, "r.framapto", {100}); num(b, "r.images", {100}); num(b, "r.framelen", {1}); num(b, "r.size", {100}); num(b, "r.xsch", {1920}); num(b, "r.ysch", {1080}); num(b, "r.xasp", {1}); num(b, "r.yasp", {1});
        num(b, "r.im_format.imtype", {17}); num(b, "r.im_format.depth", {8}); num(b, "r.im_format.planes", {32}); num(b, "r.im_format.quality", {90}); num(b, "r.im_format.compress", {15});
        num(b, "r.gauss", {1.5}); num(b, "r.dither_intensity", {1}); num(b, "r.color_mgt_flag", {1}); num(b, "r.threads", {1}); num(b, "r.simplify_particles", {1}); num(b, "r.simplify_particles_render", {1});
        num(b, "r.simplify_subsurf", {6}); num(b, "r.simplify_subsurf_render", {6}); num(b, "r.unit_line_thickness", {1}); num(b, "r.motion_blur_shutter", {0.5}); num(b, "r.line_thickness_mode", {1});
        text(b, "r.engine", "BLENDER_EEVEE"); text(b, "r.pic", "/tmp\\");
        num(b, "audio.main", {1}); num(b, "audio.volume", {1}); num(b, "audio.speed_of_sound", {343.3}); num(b, "audio.doppler_factor", {1}); num(b, "audio.distance_model", {2}); num(b, "audio.mixrate", {48000});
        num(b, "physics_settings.gravity", {0, 0, -9.81}); num(b, "physics_settings.flag", {1});
        num(b, "unit.scale_length", {1}); num(b, "unit.system", {1}); num(b, "unit.length_unit", {0}); num(b, "unit.time_unit", {0});
        text(b, "view_settings.view_transform", "Standard"); text(b, "view_settings.look", "None"); num(b, "view_settings.gamma", {1}); // the colours as they are
        text(b, "display_settings.display_device", "sRGB"); text(b, "sequencer_colorspace_settings.name", "sRGB");
        num(b, "cursor.rotation_quaternion", {1}); num(b, "cursor.rotation_axis", {0, 1}); num(b, "cursor.rotation_mode", {1});
        num(b, "display.light_direction", {0.57735, 0.57735, 0.57735}); num(b, "display.shadow_shift", {0.1}); num(b, "display.matcap_ssao_distance", {0.2}); num(b, "display.matcap_ssao_attenuation", {1}); num(b, "display.matcap_ssao_samples", {16});
        num(b, "display.viewport_aa", {8}); num(b, "display.render_aa", {8});
        num(b, "display.shading.type", {3}); num(b, "display.shading.prev_type", {3}); num(b, "display.shading.flag", {256}); num(b, "display.shading.shadow_intensity", {0.5}); num(b, "display.shading.xray_alpha", {0.5}); num(b, "display.shading.xray_alpha_wire", {0.5});
        num(b, "display.shading.single_color", {0.8, 0.8, 0.8}); num(b, "display.shading.studiolight_intensity", {1}); num(b, "display.shading.cavity_valley_factor", {1}); num(b, "display.shading.cavity_ridge_factor", {1});
        num(b, "display.shading.curvature_ridge_factor", {1}); num(b, "display.shading.curvature_valley_factor", {1}); num(b, "display.shading.background_color", {0.05, 0.05, 0.05});
        num(b, "display.shading.light", {2}); num(b, "display.shading.color_type", {0});
        text(b, "display.shading.studio_light", "Default"); text(b, "display.shading.lookdev_light", "Default"); text(b, "display.shading.matcap", "basic_1.exr");
        num(b, "eevee.gi_diffuse_bounces", {3}); num(b, "eevee.gi_cubemap_resolution", {512}); num(b, "eevee.gi_visibility_resolution", {32}); num(b, "eevee.gi_irradiance_smoothing", {0.1}); num(b, "eevee.gi_filter_quality", {3});
        num(b, "eevee.taa_samples", {16}); num(b, "eevee.taa_render_samples", {64}); num(b, "eevee.sss_samples", {7}); num(b, "eevee.sss_jitter_threshold", {0.3}); num(b, "eevee.ssr_quality", {0.25}); num(b, "eevee.ssr_max_roughness", {0.5});
        num(b, "eevee.ssr_thickness", {0.2}); num(b, "eevee.ssr_border_fade", {0.075}); num(b, "eevee.ssr_firefly_fac", {10}); num(b, "eevee.volumetric_start", {0.1}); num(b, "eevee.volumetric_end", {100}); num(b, "eevee.volumetric_tile_size", {8});
        num(b, "eevee.volumetric_samples", {64}); num(b, "eevee.volumetric_sample_distribution", {0.8}); num(b, "eevee.volumetric_shadow_samples", {16}); num(b, "eevee.gtao_distance", {0.2}); num(b, "eevee.gtao_factor", {1}); num(b, "eevee.gtao_quality", {0.25});
        num(b, "eevee.bokeh_max_size", {100}); num(b, "eevee.bokeh_threshold", {1}); num(b, "eevee.bloom_color", {1, 1, 1}); num(b, "eevee.bloom_threshold", {0.8}); num(b, "eevee.bloom_knee", {0.5}); num(b, "eevee.bloom_intensity", {0.05});
        num(b, "eevee.bloom_radius", {6.5}); num(b, "eevee.motion_blur_max", {32}); num(b, "eevee.motion_blur_steps", {1}); num(b, "eevee.motion_blur_shutter", {0.5}); num(b, "eevee.motion_blur_depth_scale", {100}); num(b, "eevee.shadow_cube_size", {512});
        num(b, "eevee.shadow_cascade_size", {1024}); num(b, "eevee.light_threshold", {0.01}); num(b, "eevee.overscan", {3});
        Block& t = add("DATA", "ToolSettings");
        pointer(b, "toolsettings", t.at);
        num(t, "vgroup_weight", {1}); num(t, "doublimit", {0.001}); num(t, "selectmode", {1}); num(t, "uvcalc_flag", {1}); num(t, "uv_selectmode", {1}); num(t, "uvcalc_margin", {0.001}); num(t, "autoik_chainlen", {1}); num(t, "proportional_size", {1});
        num(t, "select_thresh", {0.01}); num(t, "autokey_mode", {2}); num(t, "transform_pivot_point", {3}); num(t, "snap_mode", {16}); num(t, "snap_uv_mode", {16}); num(t, "weightuser", {0}); num(t, "object_flag", {1});
        Block& l = add("DATA", "ViewLayer");
        list(b, "view_layers", {&l});
        text(l, "name", "ViewLayer"); num(l, "flag", {3}); num(l, "layflag", {0x7FFF}); num(l, "passflag", {3}); num(l, "pass_alpha_threshold", {0.5});
        Block& m = add("DATA", "Collection");
        pointer(b, "master_collection", m.at);
        text(m, "id.name", "GRScene Collection"); num(m, "id.flag", {1024}); num(m, "flag", {8});
        Block& child = add("DATA", "CollectionChild");
        pointer(child, "collection", group); list(m, "children", {&child});
    }
    void object(const std::string& name, const char* code, int type, uint64_t at, uint64_t data, uint64_t parent, const std::vector<int>& slots)
    {
        const uint64_t mats = slots.empty() ? 0 : fresh(), bits = slots.empty() ? 0 : fresh();
        Block& b = id(code, "Object", name, at);
        num(b, "type", {double(type)}); pointer(b, "data", data); pointer(b, "parent", parent);
        for (const char* one : {"size", "dscale"}) num(b, one, {1, 1, 1});
        for (const char* turn : {"quat", "dquat"}) num(b, turn, {1});
        for (const char* axis : {"rotAxis", "drotAxis"}) num(b, axis, {0, 1});
        for (const char* m : {"obmat", "parentinv", "constinv"}) num(b, m, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1});
        num(b, "col", {1, 1, 1, 1}); num(b, "empty_drawsize", {1}); num(b, "dt", {5}); num(b, "rotmode", {1}); num(b, "trackflag", {1}); num(b, "upflag", {2}); num(b, "lay", {1}); num(b, "dupfacesca", {1}); num(b, "ima_ofs", {-0.5, -0.5});
        if (slots.empty()) return;
        num(b, "totcol", {double(slots.size())}); num(b, "actcol", {1}); pointer(b, "mat", mats); pointer(b, "matbits", bits);
        blocks.push_back({"DATA", 0, 1, mats, std::string(slots.size() * 8, '\0')});
        blocks.push_back({"DATA", 0, 1, bits, std::string(slots.size(), '\0')});
    }

    // ---------------------------------------------------------------- bones
    // Blender's bones point along their own y. The game's do not point anywhere, so every bone gets a new way to stand: towards what hangs on it.
    struct Turn { float m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; }; // m[k]: where axis k goes
    static Turn times(const Turn& a, const Turn& b) { Turn r; for (int k = 0; k < 3; ++k) for (int i = 0; i < 3; ++i) r.m[k][i] = a.m[0][i] * b.m[k][0] + a.m[1][i] * b.m[k][1] + a.m[2][i] * b.m[k][2]; return r; }
    static Turn back(const Turn& a) { Turn r; for (int k = 0; k < 3; ++k) for (int i = 0; i < 3; ++i) r.m[k][i] = a.m[i][k]; return r; }
    static Vector3 along(const Turn& a, Vector3 v) { return {a.m[0][0] * v.x + a.m[1][0] * v.y + a.m[2][0] * v.z, a.m[0][1] * v.x + a.m[1][1] * v.y + a.m[2][1] * v.z, a.m[0][2] * v.x + a.m[1][2] * v.y + a.m[2][2] * v.z}; }
    static Turn towards(Vector3 d) // how Blender itself stands a bone without roll
    {
        Turn r;
        const float x = d.x, y = d.y, z = d.z, side = x * x + z * z;
        float near = 1 + y;
        if (near > 6.1e-3f || side > 2.5e-4f * 2.5e-4f) {
            if (near <= 6.1e-3f) near = side * 0.5f + side * side * 0.125f;
            r.m[0][1] = -x; r.m[1][0] = x; r.m[1][1] = y; r.m[1][2] = z; r.m[2][1] = -z;
            r.m[0][0] = 1 - x * x / near; r.m[2][2] = 1 - z * z / near; r.m[2][0] = r.m[0][2] = -x * z / near;
        } else { r.m[0][0] = r.m[1][1] = -1; }
        return r;
    }
    static Turn turnOf(Quat q)
    {
        const float x = q.x, y = q.y, z = q.z, w = q.w;
        return {{{1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)}, {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)}, {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)}}};
    }
    static Quat quatOf(const Turn& t)
    {
        const auto& m = t.m;
        const float w = 1 + m[0][0] + m[1][1] + m[2][2], x = 1 + m[0][0] - m[1][1] - m[2][2], y = 1 - m[0][0] + m[1][1] - m[2][2], z = 1 - m[0][0] - m[1][1] + m[2][2], most = std::max({w, x, y, z}), s = 0.5f / std::sqrt(most);
        if (most == w) return {(m[1][2] - m[2][1]) * s, (m[2][0] - m[0][2]) * s, (m[0][1] - m[1][0]) * s, w * s};
        if (most == x) return {x * s, (m[0][1] + m[1][0]) * s, (m[2][0] + m[0][2]) * s, (m[1][2] - m[2][1]) * s};
        if (most == y) return {(m[0][1] + m[1][0]) * s, y * s, (m[1][2] + m[2][1]) * s, (m[2][0] - m[0][2]) * s};
        return {(m[2][0] + m[0][2]) * s, (m[1][2] + m[2][1]) * s, z * s, (m[0][1] - m[1][0]) * s};
    }
    struct Stick { std::string name; Turn stand, own; Vector3 head{}, tail{}; float length = 0; }; // stand: in the scene; own: seen from the game's bone
    std::vector<Stick> sticks;
    void pose(const Scene& s, Block& object)
    {
        Block& p = add("DATA", "bPose");
        pointer(object, "pose", p.at); num(p, "flag", {1}); // to be worked out anew
        std::vector<Block*> all;
        for (const Joint& j : s.joints) {
            Block& c = add("DATA", "bPoseChannel");
            text(c, "name", once("pose ", j.name));
            num(c, "size", {1, 1, 1}); num(c, "quat", {1}); num(c, "rotAxis", {0, 1}); num(c, "custom_scale", {1}); num(c, "ikrotweight", {0}); num(c, "limitmin", {-180, -180, -180}); num(c, "limitmax", {180, 180, 180});
            for (const char* one : {"scaleIn", "scale_in_y", "scaleOut", "scale_out_y"}) num(c, one, {1});
            for (const char* m : {"chan_mat", "pose_mat", "constinv"}) num(c, m, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1});
            all.push_back(&c);
        }
        for (size_t i = 0; i < all.size(); ++i) if (s.joints[i].parent >= 0) pointer(*all[i], "parent", all[size_t(s.joints[i].parent)]->at);
        list(p, "chanbase", all);
    }
    void armature(const Scene& s, uint64_t at)
    {
        const size_t n = s.joints.size();
        const Turn up{{{1, 0, 0}, {0, 0, 1}, {0, -1, 0}}}; // y up -> z up
        sticks.assign(n, {});
        for (size_t i = 0; i < n; ++i) sticks[i].head = standing(s.joints[i].at.m[3]);
        for (size_t i = 0; i < n; ++i) {
            const int parent = s.joints[i].parent;
            Vector3 to{};
            int hung = 0;
            for (size_t k = 0; k < n; ++k) if (s.joints[k].parent == int(i) && Vector3Distance(sticks[k].head, sticks[i].head) > 0.004f) { to = Vector3Add(to, sticks[k].head); ++hung; }
            Vector3 d = hung ? Vector3Subtract(Vector3Scale(to, 1.0f / float(hung)), sticks[i].head) : Vector3{};
            if (Vector3Length(d) < 0.004f) d = parent >= 0 ? Vector3Scale(Vector3Subtract(sticks[size_t(parent)].tail, sticks[size_t(parent)].head), 0.5f) : Vector3{0, 0, 0.1f};
            if (Vector3Length(d) < 0.01f) d = Vector3Scale(Vector3Normalize(d), 0.01f);
            Stick& b = sticks[i];
            b.name = once("bone ", s.joints[i].name); b.length = Vector3Length(d); b.tail = Vector3Add(b.head, d); b.stand = towards(Vector3Scale(d, 1 / b.length));
            Turn game;
            for (int k = 0; k < 3; ++k) { const Vector3 v = Vector3Normalize({s.joints[i].at.m[k][0], s.joints[i].at.m[k][1], s.joints[i].at.m[k][2]}); game.m[k][0] = v.x; game.m[k][1] = v.y; game.m[k][2] = v.z; }
            b.own = times(back(times(up, game)), b.stand);
        }
        Block& a = id("AR", "bArmature", s.name, at);
        num(a, "drawtype", {1}); num(a, "deformflag", {1}); num(a, "layer", {1}); num(a, "layer_used", {1}); num(a, "axes_position", {0});
        std::vector<Block*> made;
        for (size_t i = 0; i < n; ++i) made.push_back(&add("DATA", "Bone"));
        for (size_t i = 0; i < n; ++i) {
            Block& b = *made[i];
            const Stick& k = sticks[i];
            const int parent = s.joints[i].parent;
            text(b, "name", k.name);
            Turn seen = k.stand;
            Vector3 head = k.head, tail = k.tail;
            if (parent >= 0) {
                const Stick& p = sticks[size_t(parent)];
                const Turn from = back(p.stand);
                pointer(b, "parent", made[size_t(parent)]->at);
                seen = times(from, k.stand); head = along(from, Vector3Subtract(k.head, p.tail)); tail = along(from, Vector3Subtract(k.tail, p.tail));
            }
            const Turn roll = times(back(towards({seen.m[1][0], seen.m[1][1], seen.m[1][2]})), seen);
            num(b, "roll", {std::atan2(roll.m[2][0], roll.m[2][2])}); num(b, "head", {head.x, head.y, head.z}); num(b, "tail", {tail.x, tail.y, tail.z});
            num(b, "bone_mat", {seen.m[0][0], seen.m[0][1], seen.m[0][2], seen.m[1][0], seen.m[1][1], seen.m[1][2], seen.m[2][0], seen.m[2][1], seen.m[2][2]});
            num(b, "arm_head", {k.head.x, k.head.y, k.head.z}); num(b, "arm_tail", {k.tail.x, k.tail.y, k.tail.z}); num(b, "length", {k.length});
            num(b, "arm_mat", {k.stand.m[0][0], k.stand.m[0][1], k.stand.m[0][2], 0, k.stand.m[1][0], k.stand.m[1][1], k.stand.m[1][2], 0, k.stand.m[2][0], k.stand.m[2][1], k.stand.m[2][2], 0, k.head.x, k.head.y, k.head.z, 1});
            num(b, "dist", {0.25}); num(b, "weight", {1}); num(b, "xwidth", {0.1}); num(b, "zwidth", {0.1}); num(b, "rad_head", {0.05}); num(b, "rad_tail", {0.05}); num(b, "layer", {1}); num(b, "segments", {1});
            for (const char* one : {"scaleIn", "scale_in_y", "scaleOut", "scale_out_y", "ease1", "ease2"}) num(b, one, {1});
            num(b, "size", {1, 1, 1});
        }
        const auto hang = [&](Block& on, const char* where, int parent) { std::vector<Block*> all; for (size_t i = 0; i < n; ++i) if (s.joints[i].parent == parent) all.push_back(made[i]); list(on, where, all); };
        hang(a, "bonebase", -1);
        for (size_t i = 0; i < n; ++i) hang(*made[i], "childbase", int(i));
    }

    // ---------------------------------------------------------------- shapes
    // A picture can stop at its edge in one direction and repeat in the other. In Blender both directions do the same: where one of them must repeat,
    // the other's places are kept half a dot inside, which looks no different.
    struct Rim { bool stops = false, trimU = false, trimV = false; };
    std::vector<Rim> rims;
    void edgesOf(const Scene& s)
    {
        std::vector<std::array<float, 2>> out(s.pictures.size(), {0, 0});
        for (const Mesh& m : s.meshes) for (const Part& p : m.parts) { auto& o = out[size_t(s.looks[size_t(p.look)].picture)]; for (const Corner& c : p.corners) for (size_t k = 0; k < 2; ++k) o[k] = std::max({o[k], -c.uv[k], c.uv[k] - 1}); }
        rims.assign(s.pictures.size(), {});
        for (size_t i = 0; i < rims.size(); ++i) {
            const Picture& p = s.pictures[i];
            if (p.clampU || p.clampV) rims[i].stops = (p.clampU || out[i][0] <= 0.002f) && (p.clampV || out[i][1] <= 0.002f);
            if (!rims[i].stops) { rims[i].trimU = p.clampU; rims[i].trimV = p.clampV; }
        }
    }
    struct Vert { float co[3]; int16_t no[3]; int8_t flag = 0, bweight = 0; };
    struct Edge { int32_t a, b; int8_t crease = 0, bweight = 0; int16_t flag = 0; };
    struct Face { int32_t first, count; int16_t look; int8_t flag, pad = 0; };
    struct Loop { int32_t v, e; };
    struct Uv { float u, v; int32_t flag = 0; };
    struct Weights { uint64_t at; int32_t count, flag = 0; };
    struct Weight { int32_t group; float share; };
    static_assert(sizeof(Vert) == 20 && sizeof(Edge) == 12 && sizeof(Face) == 12 && sizeof(Loop) == 8 && sizeof(Uv) == 12 && sizeof(Weights) == 16);
    void layers(Block& mesh, const char* where, const std::vector<std::tuple<int, std::string, uint64_t>>& all)
    {
        const std::string path = where;
        num(mesh, path + ".totlayer", {double(all.size())}); num(mesh, path + ".maxlayer", {double(all.size())});
        for (int k = 0; k < 51; ++k) { const int32_t none = -1; std::memcpy(spot(mesh, path + ".typemap").first + k * 4, &none, 4); }
        if (all.empty()) return;
        std::string bytes;
        for (size_t i = 0; i < all.size(); ++i) {
            Block one{"", int(kindOf("CustomDataLayer")), 1, 0, std::string(book().kinds[kindOf("CustomDataLayer")].bytes, '\0')};
            num(one, "type", {double(std::get<0>(all[i]))}); text(one, "name", std::get<1>(all[i])); pointer(one, "data", std::get<2>(all[i]));
            const int32_t place = int32_t(i);
            std::memcpy(spot(mesh, path + ".typemap").first + std::get<0>(all[i]) * 4, &place, 4);
            bytes += one.bytes;
        }
        const uint64_t at = fresh();
        pointer(mesh, path + ".layers", at);
        blocks.push_back({"DATA", int(kindOf("CustomDataLayer")), int(all.size()), at, std::move(bytes)});
    }
    // The game's own directions for the light. Blender keeps them as two small numbers a corner, seen from the direction it works out itself
    // for all the faces that go round a point without an edge that shows between them. Every three loops are one face.
    static std::vector<std::array<int16_t, 2>> shading(const std::vector<Vert>& verts, const std::vector<Edge>& edges, const std::vector<Loop>& loops, const std::vector<Vector3>& wanted)
    {
        constexpr float kAlmost = 1 - 1e-4f, kRound = 6.283185307f;
        const auto place = [&](int32_t v) { return Vector3{verts[size_t(v)].co[0], verts[size_t(v)].co[1], verts[size_t(v)].co[2]}; };
        const auto before = [](size_t l) { return l % 3 ? l - 1 : l + 2; };
        const auto arc = [](float c) { return std::acos(std::clamp(c, -1.0f, 1.0f)); };
        const auto small = [](float f) { return int16_t(std::clamp(int(f >= 0 ? f * 32767 + 0.5f : f * 32767 - 0.5f), -32767, 32767)); };
        std::vector<std::array<int64_t, 2>> on(edges.size(), {-1, -1});
        std::vector<char> ends(edges.size(), 0);
        for (size_t l = 0; l < loops.size(); ++l) { auto& o = on[size_t(loops[l].e)]; if (o[0] < 0) o[0] = int64_t(l); else if (o[1] < 0) o[1] = int64_t(l); else ends[size_t(loops[l].e)] = 1; }
        for (size_t e = 0; e < edges.size(); ++e) if ((edges[e].flag & 512) || on[e][1] < 0 || loops[size_t(on[e][0])].v == loops[size_t(on[e][1])].v) ends[e] = 1;
        std::vector<std::array<int16_t, 2>> out(loops.size(), {0, 0});
        std::vector<char> done(loops.size(), 0);
        std::vector<size_t> fan;
        std::vector<Vector3> spokes;
        for (int pass = 0; pass < 2; ++pass) for (size_t first = 0; first < loops.size(); ++first) { // those with a beginning; then the full circles
            if (done[first] || (pass == 0 && !ends[size_t(loops[first].e)])) continue;
            const int32_t v = loops[first].v;
            const Vector3 middle = place(v);
            const auto spoke = [&](int32_t e) { const Edge& k = edges[size_t(e)]; return Vector3Normalize(Vector3Subtract(place(k.a == v ? k.b : k.a), middle)); };
            fan.clear(); spokes.assign(1, spoke(loops[first].e));
            Vector3 up{}, last = spokes[0], mean{};
            for (size_t l = first;;) {
                fan.push_back(l); done[l] = 1;
                const size_t f = l - l % 3, b = before(l);
                const Vector3 now = spoke(loops[b].e), a = place(loops[f].v), face = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(place(loops[f + 1].v), a), Vector3Subtract(place(loops[f + 2].v), a)));
                up = Vector3Add(up, Vector3Scale(face, arc(Vector3DotProduct(now, last)))); mean = Vector3Add(mean, wanted[l]); last = now;
                if (loops[b].e != loops[first].e) spokes.push_back(now);
                if (ends[size_t(loops[b].e)] || loops[b].e == loops[first].e) break;
                const auto& o = on[size_t(loops[b].e)];
                const size_t next = size_t(o[0] == int64_t(b) ? o[1] : o[0]); // the face behind it: there the edge begins at this point
                if (done[next]) break;
                l = next;
            }
            up = Vector3Normalize(up); mean = Vector3Normalize(mean);
            const float a = Vector3DotProduct(spokes[0], up), z = Vector3DotProduct(last, up);
            if (Vector3Length(up) < 0.5f || Vector3Length(mean) < 0.5f || std::fabs(a) >= kAlmost || std::fabs(z) >= kAlmost || Vector3Distance(up, mean) < 1e-4f) continue;
            float alpha = 0;
            if (fan.size() == 1) alpha = (arc(a) + arc(z)) / 2;
            else { for (const Vector3& k : spokes) alpha += arc(Vector3DotProduct(k, up)); alpha /= float(spokes.size()); }
            const Vector3 ref = Vector3Normalize(Vector3Subtract(spokes[0], Vector3Scale(up, a))), side = Vector3Normalize(Vector3CrossProduct(up, ref)), other = Vector3Normalize(Vector3Subtract(last, Vector3Scale(up, z)));
            float beta = kRound;
            if (Vector3DotProduct(ref, other) < kAlmost) { beta = arc(Vector3DotProduct(ref, other)); if (Vector3DotProduct(side, other) < 0) beta = kRound - beta; }
            const float lean = Vector3DotProduct(up, mean), tilt = arc(lean);
            std::array<int16_t, 2> two{small(tilt > alpha ? -(kRound - tilt) / (kRound - alpha) : tilt / alpha), 0};
            const Vector3 flat = Vector3Normalize(Vector3Subtract(mean, Vector3Scale(up, lean)));
            if (Vector3DotProduct(ref, flat) < kAlmost) { float round = arc(Vector3DotProduct(ref, flat)); if (Vector3DotProduct(side, flat) < 0) round = kRound - round; two[1] = small(round > beta ? -(kRound - round) / (kRound - beta) : round / beta); }
            for (const size_t l : fan) out[l] = two;
        }
        return out;
    }
    void mesh(const Scene& s, const Mesh& m, uint64_t objectAt, uint64_t at, uint64_t rig, const std::vector<uint64_t>& materials)
    {
        const bool bones = rig != 0;
        std::vector<int> slots, slotOf(s.looks.size(), -1);
        for (const Part& p : m.parts) if (slotOf[size_t(p.look)] < 0) { slotOf[size_t(p.look)] = int(slots.size()); slots.push_back(p.look); }
        object(m.name, "OB", 1, objectAt, at, rig, slots);
        Block& o = *std::find_if(blocks.rbegin(), blocks.rend(), [&](const Block& b) { return b.at == objectAt; });
        if (bones) {
            Block& a = add("DATA", "ArmatureModifierData");
            num(a, "modifier.type", {8}); num(a, "modifier.mode", {7}); num(a, "modifier.ui_expand_flag", {1}); text(a, "modifier.name", "Armature"); num(a, "deformflag", {1}); pointer(a, "object", rig);
            const uint64_t ends[2] = {a.at, a.at};
            std::memcpy(spot(o, "modifiers").first, ends, 16);
            std::vector<Block*> groups;
            for (const Stick& b : sticks) { Block& g = add("DATA", "bDeformGroup"); text(g, "name", b.name); groups.push_back(&g); }
            list(o, "defbase", groups); num(o, "actdef", {1});
        }
        Points pts = points(m, bones, false);
        std::vector<Vert> verts;
        std::vector<Vector3> mean(pts.at.size());
        std::set<std::array<int32_t, 3>> there; // no two faces may have the same three points: the second one gets its own
        std::vector<Edge> edges;
        std::vector<Face> faces;
        std::vector<Loop> loops;
        std::vector<Uv> uvs;
        std::vector<uint8_t> colours;
        std::vector<Vector3> wanted; // where the light should think every corner looks
        std::vector<std::array<Vector3, 2>> shine; // of every edge, from the first face on it
        std::map<std::pair<int32_t, int32_t>, int32_t> seen;
        const auto normalOf = [](const Corner& c) { return Vector3{c.normal[0], -c.normal[2], c.normal[1]}; };
        size_t first = 0;
        for (const Part& p : m.parts) {
            for (size_t i = 0; i + 2 < p.index.size(); i += 3) {
                int32_t v[3] = {int32_t(pts.of[first + p.index[i]]), int32_t(pts.of[first + p.index[i + 1]]), int32_t(pts.of[first + p.index[i + 2]])};
                if (v[0] == v[1] || v[1] == v[2] || v[2] == v[0]) continue;
                std::array<int32_t, 3> three{v[0], v[1], v[2]};
                std::sort(three.begin(), three.end());
                if (!there.insert(three).second) for (int32_t& x : v) { const Corner own = pts.at[size_t(x)]; x = int32_t(pts.at.size()); pts.at.push_back(own); mean.push_back({}); }
                faces.push_back({int32_t(loops.size()), 3, int16_t(slotOf[size_t(p.look)]), int8_t(m.normals ? 1 : 0)});
                for (int k = 0; k < 3; ++k) {
                    const Corner &a = p.corners[p.index[i + size_t(k)]], &b = p.corners[p.index[i + size_t((k + 1) % 3)]];
                    const int32_t x = v[k], y = v[(k + 1) % 3];
                    const Vector3 na = normalOf(a), nb = normalOf(b);
                    mean[size_t(x)] = Vector3Add(mean[size_t(x)], na);
                    const auto [e, fresh] = seen.try_emplace({std::min(x, y), std::max(x, y)}, int32_t(edges.size()));
                    if (fresh) { edges.push_back({x, y, 0, 0, 2 | 32}); shine.push_back(x < y ? std::array<Vector3, 2>{na, nb} : std::array<Vector3, 2>{nb, na}); }
                    else if (m.normals) {
                        const auto& other = shine[size_t(e->second)];
                        if (Vector3DotProduct(other[0], x < y ? na : nb) < 0.9998f || Vector3DotProduct(other[1], x < y ? nb : na) < 0.9998f) edges[size_t(e->second)].flag |= 512; // an edge that shows
                    }
                    loops.push_back({x, e->second});
                    if (m.normals) wanted.push_back(na);
                    const Rim& rim = rims[size_t(s.looks[size_t(p.look)].picture)];
                    const Picture& pic = s.pictures[size_t(s.looks[size_t(p.look)].picture)];
                    const auto inside = [](float f, bool trim, int dots) { return trim ? std::clamp(f, 0.5f / float(dots), 1 - 0.5f / float(dots)) : f; };
                    uvs.push_back({inside(a.uv[0], rim.trimU, pic.w), 1 - inside(a.uv[1], rim.trimV, pic.h)});
                    if (m.colours) for (const float c : a.colour) colours.push_back(uint8_t(std::lround(std::clamp(c, 0.0f, 1.0f) * 255)));
                }
            }
            first += p.corners.size();
        }
        for (size_t i = 0; i < pts.at.size(); ++i) {
            const Vector3 p = standing(pts.at[i].at), n = Vector3Scale(Vector3Normalize(mean[i]), 32767);
            verts.push_back({{p.x, p.y, p.z}, {int16_t(n.x), int16_t(n.y), int16_t(n.z)}});
        }
        const std::vector<std::array<int16_t, 2>> bent = m.normals ? shading(verts, edges, loops, wanted) : std::vector<std::array<int16_t, 2>>{};
        Block& b = id("ME", "Mesh", m.name, at);
        num(b, "totvert", {double(verts.size())}); num(b, "totedge", {double(edges.size())}); num(b, "totpoly", {double(faces.size())}); num(b, "totloop", {double(loops.size())}); num(b, "act_face", {-1});
        num(b, "size", {1, 1, 1}); num(b, "texflag", {1}); num(b, "smoothresh", {3.14159265}); num(b, "flag", {m.normals ? 32.0 : 0.0}); num(b, "totcol", {double(slots.size())}); num(b, "remesh_voxel_size", {0.1});
        std::string mats;
        for (const int k : slots) mats.append(reinterpret_cast<const char*>(&materials[size_t(k)]), 8);
        pointer(b, "mat", raw(mats));
        const uint64_t v = many("MVert", verts), e = many("MEdge", edges), f = many("MPoly", faces), l = many("MLoop", loops), u = many("MLoopUV", uvs);
        pointer(b, "mvert", v); pointer(b, "medge", e); pointer(b, "mpoly", f); pointer(b, "mloop", l); pointer(b, "mloopuv", u);
        std::vector<std::tuple<int, std::string, uint64_t>> onPoints{{0, "", v}}, onCorners{{16, "UVMap", u}, {26, "", l}};
        if (m.colours) {
            blocks.push_back({"DATA", int(kindOf("MLoopCol")), int(loops.size()), fresh(), std::string(colours.begin(), colours.end())});
            pointer(b, "mloopcol", blocks.back().at); onCorners.insert(onCorners.begin() + 1, {17, "Col", blocks.back().at});
        }
        if (m.normals) onCorners.push_back({41, "", many("vec2s", bent)});
        if (bones) {
            const uint64_t all = fresh();
            std::vector<Weights> of;
            pointer(b, "dvert", all); onPoints.insert(onPoints.end(), {2, "", all});
            std::vector<std::pair<uint64_t, std::string>> each;
            for (const Corner& c : pts.at) {
                std::string w;
                const int n = bonesOf(c);
                for (int k = 0; k < n; ++k) { const Weight one{c.bone[k], n == 1 ? 1.0f : c.weight[k]}; w.append(reinterpret_cast<const char*>(&one), 8); }
                each.push_back({fresh(), std::move(w)}); of.push_back({each.back().first, n});
            }
            blocks.push_back({"DATA", int(kindOf("MDeformVert")), int(of.size()), all, std::string(reinterpret_cast<const char*>(of.data()), of.size() * sizeof(Weights))});
            for (auto& [place, w] : each) { const int n = int(w.size() / 8); blocks.push_back({"DATA", int(kindOf("MDeformWeight")), n, place, std::move(w)}); }
        }
        layers(b, "vdata", onPoints); layers(b, "edata", {{3, "", e}}); layers(b, "pdata", {{25, "", f}}); layers(b, "ldata", onCorners); layers(b, "fdata", {});
    }

    // ---------------------------------------------------------------- materials
    struct Socket { const char* name; int type; std::vector<float> value; const char* kind = nullptr; const char* id = nullptr; }; // type: 0 number, 1 direction, 2 colour, 3 shader
    struct Node { Block* b; std::vector<Block*> in, out; std::vector<const char*> ins, outs; };
    std::deque<Node> nodes;
    std::vector<Block*> links;
    Node& node(const char* idname, const char* name, int type, float x, float y, float wide, const std::vector<Socket>& in, const std::vector<Socket>& out)
    {
        Block& b = add("DATA", "bNode");
        text(b, "idname", idname); text(b, "name", name); num(b, "type", {double(type)}); num(b, "flag", {2 | 65536}); num(b, "locx", {x}); num(b, "locy", {y}); num(b, "width", {wide}); num(b, "miniwidth", {42}); num(b, "height", {100}); num(b, "color", {0.608, 0.608, 0.608});
        nodes.push_back({&b, {}, {}, {}, {}});
        Node& n = nodes.back();
        for (int side = 0; side < 2; ++side) for (const Socket& s : side ? out : in) {
            Block& k = add("DATA", "bNodeSocket");
            const char* id = s.id ? s.id : s.name;
            static const char* const kinds[4] = {"NodeSocketFloat", "NodeSocketVector", "NodeSocketColor", "NodeSocketShader"};
            text(k, "identifier", id); text(k, "name", s.name); num(k, "type", {double(s.type)}); num(k, "in_out", {side ? 2.0 : 1.0}); num(k, "limit", {side ? 4095.0 : 1.0}); text(k, "idname", s.kind ? s.kind : kinds[s.type]);
            const auto at = [&](size_t i) { return i < s.value.size() ? double(s.value[i]) : 0.0; };
            if (s.type == 0) { Block& v = add("DATA", "bNodeSocketValueFloat"); num(v, "value", {at(0)}); num(v, "min", {s.value.size() > 1 ? at(1) : -10000.0}); num(v, "max", {s.value.size() > 2 ? at(2) : 10000.0}); if (s.kind) num(v, "subtype", {15}); pointer(k, "default_value", v.at); }
            if (s.type == 1) { Block& v = add("DATA", "bNodeSocketValueVector"); num(v, "value", {at(0), at(1), at(2)}); num(v, "min", {-10000}); num(v, "max", {10000}); pointer(k, "default_value", v.at); }
            if (s.type == 2) { Block& v = add("DATA", "bNodeSocketValueRGBA"); num(v, "value", {at(0), at(1), at(2), 1}); pointer(k, "default_value", v.at); }
            (side ? n.out : n.in).push_back(&k); (side ? n.outs : n.ins).push_back(id);
        }
        list(b, "inputs", n.in); list(b, "outputs", n.out);
        return n;
    }
    void link(Node& a, std::string_view from, Node& b, std::string_view to)
    {
        const auto find = [](const std::vector<const char*>& names, std::string_view w) { return size_t(std::find_if(names.begin(), names.end(), [&](const char* n) { return w == n; }) - names.begin()); };
        Block& l = add("DATA", "bNodeLink");
        Block &x = *a.out[find(a.outs, from)], &y = *b.in[find(b.ins, to)];
        pointer(l, "fromnode", a.b->at); pointer(l, "tonode", b.b->at); pointer(l, "fromsock", x.at); pointer(l, "tosock", y.at); num(l, "flag", {2});
        num(x, "flag", {4}); num(y, "flag", {4});
        links.push_back(&l);
    }
    void material(const Scene& s, const Look& l, uint64_t at, const std::vector<uint64_t>& images, bool colours)
    {
        Block& m = id("MA", "Material", pictureName(s, size_t(l.picture)) + (l.kind == 2 ? "_clear" : ""), at);
        for (const char* c : {"r", "g", "b"}) num(m, c, {0.8});
        for (const char* c : {"a", "specr", "specg", "specb", "alpha", "use_nodes", "pr_type"}) num(m, c, {1});
        num(m, "spec", {0.5}); num(m, "roughness", {0.4}); num(m, "alpha_threshold", {0.5}); num(m, "line_col", {0, 0, 0, 1});
        num(m, "blend_method", {l.kind == 0 ? 0.0 : l.kind == 1 ? 3.0 : 5.0}); num(m, "blend_shadow", {l.kind == 0 ? 1.0 : 2.0});
        Block& t = add("DATA", "bNodeTree");
        pointer(m, "nodetree", t.at);
        text(t, "id.name", "NTShader Nodetree"); num(t, "id.flag", {1024}); num(t, "id.us", {1}); text(t, "idname", "ShaderNodeTree");
        nodes.clear(); links.clear();
        const char* const share = "NodeSocketFloatFactor";
        Node& end = node("ShaderNodeOutputMaterial", "Material Output", 124, 300, 300, 140, {{"Surface", 3, {}}, {"Volume", 3, {}}, {"Displacement", 1, {}}}, {});
        Node& body = node("ShaderNodeBsdfPrincipled", "Principled BSDF", 193, 10, 300, 240,
            {{"Base Color", 2, {0.8f, 0.8f, 0.8f}}, {"Subsurface", 0, {0, 0, 1}, share}, {"Subsurface Radius", 1, {1, 0.2f, 0.1f}}, {"Subsurface Color", 2, {0.8f, 0.8f, 0.8f}}, {"Metallic", 0, {0, 0, 1}, share}, {"Specular", 0, {0, 0, 1}, share},
                {"Specular Tint", 0, {0, 0, 1}, share}, {"Roughness", 0, {1, 0, 1}, share}, {"Anisotropic", 0, {0, 0, 1}, share}, {"Anisotropic Rotation", 0, {0, 0, 1}, share}, {"Sheen", 0, {0, 0, 1}, share}, {"Sheen Tint", 0, {0.5f, 0, 1}, share},
                {"Clearcoat", 0, {0, 0, 1}, share}, {"Clearcoat Roughness", 0, {0.03f, 0, 1}, share}, {"IOR", 0, {1.45f, 0, 1000}}, {"Transmission", 0, {0, 0, 1}, share}, {"Transmission Roughness", 0, {0, 0, 1}, share}, {"Emission", 2, {0, 0, 0}},
                {"Emission Strength", 0, {1, 0, 1000000}}, {"Alpha", 0, {l.alpha, 0, 1}, share}, {"Normal", 1, {}}, {"Clearcoat Normal", 1, {}}, {"Tangent", 1, {}}},
            {{"BSDF", 3, {}}});
        num(*body.b, "custom1", {2}); num(*body.b, "custom2", {3});
        Node& tex = node("ShaderNodeTexImage", "Image Texture", 143, colours ? -640.0f : -320.0f, 300, 240, {{"Vector", 1, {}}}, {{"Color", 2, {}}, {"Alpha", 0, {}}});
        pointer(*tex.b, "id", images[size_t(l.picture)]);
        Block& how = add("DATA", "NodeTexImage");
        pointer(*tex.b, "storage", how.at);
        num(how, "base.tex_mapping.size", {1, 1, 1}); num(how, "base.tex_mapping.flag", {4}); num(how, "base.tex_mapping.mat", {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}); num(how, "base.tex_mapping.projx", {1}); num(how, "base.tex_mapping.projy", {2}); num(how, "base.tex_mapping.projz", {3}); num(how, "base.tex_mapping.max", {1, 1, 1});
        num(how, "base.color_mapping.bright", {1}); num(how, "base.color_mapping.contrast", {1}); num(how, "base.color_mapping.saturation", {1}); num(how, "base.color_mapping.blend_color", {0.8, 0.8, 0.8});
        num(how, "iuser.frames", {1}); num(how, "iuser.sfra", {1}); num(how, "extension", {rims[size_t(l.picture)].stops ? 1.0 : 0.0});
        link(body, "BSDF", end, "Surface");
        if (colours) {
            Node& corner = node("ShaderNodeVertexColor", "Color Attribute", 706, -580, 0, 180, {}, {{"Color", 2, {}}, {"Alpha", 0, {}}});
            Block& which = add("DATA", "NodeShaderVertexColor");
            text(which, "layer_name", "Col"); pointer(*corner.b, "storage", which.at);
            Node& mix = node("ShaderNodeMixRGB", "Mix", 103, -260, 300, 180, {{"Fac", 0, {1, 0, 1}, share}, {"Color1", 2, {}}, {"Color2", 2, {}}}, {{"Color", 2, {}}});
            num(*mix.b, "custom1", {2}); // times
            link(tex, "Color", mix, "Color1"); link(corner, "Color", mix, "Color2"); link(mix, "Color", body, "Base Color");
            if (l.kind) {
                Node& both = node("ShaderNodeMath", "Math", 115, -260, 80, 180, {{"Value", 0, {0.5f}}, {"Value", 0, {0.5f}, nullptr, "Value_001"}, {"Value", 0, {0.5f}, nullptr, "Value_002"}}, {{"Value", 0, {}}});
                num(*both.b, "custom1", {2});
                link(tex, "Alpha", both, "Value"); link(corner, "Alpha", both, "Value_001"); link(both, "Value", body, "Alpha");
            }
        } else {
            link(tex, "Color", body, "Base Color");
            if (l.kind && l.alpha >= 1) link(tex, "Alpha", body, "Alpha");
            else if (l.kind) {
                Node& both = node("ShaderNodeMath", "Math", 115, -40, -60, 140, {{"Value", 0, {0.5f}}, {"Value", 0, {l.alpha}, nullptr, "Value_001"}, {"Value", 0, {0.5f}, nullptr, "Value_002"}}, {{"Value", 0, {}}});
                num(*both.b, "custom1", {2}); num(*both.b, "locx", {-150}); num(*tex.b, "locx", {-420});
                link(tex, "Alpha", both, "Value"); link(both, "Value", body, "Alpha");
            }
        }
        num(*end.b, "flag", {2 | 64 | 65536}); // the output in use
        std::vector<Block*> all;
        for (Node& n : nodes) all.push_back(n.b);
        list(t, "nodes", all); list(t, "links", links);
    }
    void image(const Scene& s, size_t i, uint64_t at)
    {
        const Picture& p = s.pictures[i];
        const std::string name = pictureName(s, i) + ".png";
        std::string png = picture(p, "png");
        Block& b = id("IM", "Image", name, at);
        text(b, "name", "//" + name); num(b, "source", {1}); num(b, "gen_x", {double(p.w)}); num(b, "gen_y", {double(p.h)}); num(b, "gen_type", {1}); num(b, "gen_depth", {24}); num(b, "gen_color", {0, 0, 0, 1}); num(b, "aspx", {1}); num(b, "aspy", {1});
        text(b, "colorspace_settings.name", "sRGB");
        Block& tile = add("DATA", "ImageTile");
        num(b, "alpha_mode", {2}); num(tile, "tile_number", {1001}); list(b, "tiles", {&tile});
        Block& held = add("DATA", "ImagePackedFile");
        Block& file = add("DATA", "PackedFile");
        text(held, "filepath", "//" + name); pointer(held, "packedfile", file.at); list(b, "packedfiles", {&held});
        num(file, "size", {double(png.size())});
        pointer(file, "data", raw(std::move(png)));
    }

    // ---------------------------------------------------------------- moves
    struct Bezier { float vec[3][3]; float alfa = 0, weight = 0, radius = 0; int8_t ipo = 1; uint8_t h1 = 2, h2 = 2, f1 = 0, f2 = 0, f3 = 0; int8_t hide = 0, easing = 0; float back = 0, amplitude = 0, period = 0; int8_t automatic = 0, pad[3] = {}; };
    static_assert(sizeof(Bezier) == 72);
    void action(const Scene& s, const Clip& c, uint64_t at, const Moving& used, bool keep)
    {
        const size_t n = s.joints.size();
        Block& a = id("AC", "bAction", c.name, at);
        if (keep) num(a, "id.flag", {512}); // stays in the file though nobody plays it
        num(a, "idroot", {0x424F});
        std::vector<Block*> curves, groups;
        std::vector<float> v[10];
        for (size_t b = 0; b < n; ++b) {
            const Stick& k = sticks[b];
            const Joint& j = s.joints[b];
            const Turn rest = turnOf(take::quatOf(j.rest)), out = times(back(k.own), back(rest));
            for (auto& x : v) x.clear();
            Quat last{0, 0, 0, 0};
            for (uint32_t f = 0; f < c.frames; ++f) {
                const Key& key = c.keys[f * n + b];
                Quat q = quatOf(times(times(out, turnOf(take::quatOf(key))), k.own));
                if (q.x * last.x + q.y * last.y + q.z * last.z + q.w * last.w < 0) q = {-q.x, -q.y, -q.z, -q.w};
                last = q;
                const Vector3 move = along(out, {key[3] - j.rest[3], key[4] - j.rest[4], key[5] - j.rest[5]});
                const float all[10] = {q.w, q.x, q.y, q.z, move.x, move.y, move.z, key[6], key[6], key[6]};
                for (int i = 0; i < 10; ++i) v[i].push_back(all[i]);
            }
            static const struct { const char* path; int first, count; float loose; } sets[3] = {{"rotation_quaternion", 0, 4, 0.00012f}, {"location", 4, 3, 0.00005f}, {"scale", 7, 3, 0.0005f}};
            if (!used[b][0] && !used[b][1] && !used[b][2]) continue;
            Block& g = add("DATA", "bActionGroup");
            text(g, "name", k.name); groups.push_back(&g);
            const size_t before = curves.size();
            for (int set = 0; set < 3; ++set) {
                if (!used[b][size_t(set)]) continue;
                for (int i = 0; i < sets[set].count; ++i) {
                    const std::vector<Bezier> keys = fewer(v[sets[set].first + i], sets[set].loose);
                    Block& f = add("DATA", "FCurve");
                    pointer(f, "bezt", many("BezTriple", keys)); num(f, "totvert", {double(keys.size())}); num(f, "array_index", {double(i)}); num(f, "flag", {1}); num(f, "prev_norm_factor", {1}); num(f, "color_mode", {set == 0 ? 3.0 : 1.0});
                    pointer(f, "rna_path", raw("pose.bones[\"" + k.name + "\"]." + sets[set].path + std::string(1, '\0')));
                    pointer(f, "grp", g.at); num(f, "auto_smoothing", {1});
                    curves.push_back(&f);
                }
            }
            const uint64_t ends[2] = {curves[before]->at, curves.back()->at};
            std::memcpy(spot(g, "channels").first, ends, 16);
        }
        list(a, "curves", curves); list(a, "groups", groups);
    }
    // Only the keys that are needed: in between, a straight line is never further off than `loose`.
    static std::vector<Bezier> fewer(const std::vector<float>& v, float loose)
    {
        std::vector<Bezier> out;
        const auto key = [&](size_t i) { Bezier b{}; for (int k = 0; k < 3; ++k) { b.vec[k][0] = float(i + 1) + float(k - 1) / 3; b.vec[k][1] = v[i]; b.vec[k][2] = 0; } out.push_back(b); };
        if (v.empty()) return out;
        key(0);
        for (size_t from = 0; from + 1 < v.size();) {
            double low = -1e30, high = 1e30; // the slopes that pass everything so far
            size_t to = from + 1, good = to;
            for (; to < v.size(); ++to) {
                const double far = double(to - from), slope = (double(v[to]) - v[from]) / far;
                if (slope >= low && slope <= high) good = to;
                low = std::max(low, (double(v[to]) - loose - v[from]) / far); high = std::min(high, (double(v[to]) + loose - v[from]) / far);
                if (low > high) break;
            }
            if (good + 1 == v.size() && good > from + 1 && out.size() == 1 && std::fabs(v[good] - v[from]) < 1e-6f) break; // it never moves
            key(good); from = good;
        }
        return out;
    }
};
inline std::string blend(const Scene& s) { return Blend().write(s); }
} // namespace take
