// DW3 Asset Viewer: the stages of Dynasty Warriors 3 and Xtreme Legends to fly through, and every other model and picture of the two games by category,
// people with all their moves, all of it in 3D, and all of it to be taken out in the usual formats. A program of its own: no game code, nothing of the
// game inside. Everything is read from the person's own discs while one looks at it (game.h, choose.inc). stage.h reads and draws the stages, library.h
// everything else, extract.h and the writers make the files. raylib, OpenGL 3.3. Tests: see tests.inc.
#include "rigwriters.h"
#include "blendwriter.h"
#include "outside.h"

#include <chrono>
#include <cstdio>
#include <future>
#include <memory>
#include <sstream>
#include <thread>

namespace {
constexpr Color kGold{236, 214, 160, 255}, kPale{205, 198, 186, 255}, kDim{150, 144, 134, 255}, kLine{214, 170, 84, 255}, kPanel{0, 0, 0, 150};
constexpr int kThumbW = 320, kThumbH = 240;

struct Orbit { float yaw = 0.42f, pitch = 0.14f, distance = 10; Vector3 target{}; };

struct App {
    enum Page { Start, Stages, List, Asset, Flying, Choose };
    Game game;
    Shaders shaders;
    ModelShader modelShader;
    Font font{};
    std::array<Texture2D, kStages> thumbs{};
    Library library;
    bool haveLibrary = false;
    Page page = Start;
    int pickedStart = 0, pickedStage = 0;
    std::string message;
    bool help = true, quit = false;
    double time = 0;
    std::vector<Rectangle> covered, coveredNow; // where buttons and lists are: a drag that begins there does not turn the view
    bool grabbed = false;

    // ---- small helpers
    void text(const std::string& t, float x, float y, float size, Color color) const { DrawTextEx(font, t.c_str(), {std::round(x), std::round(y)}, std::round(size), 0, color); }
    float wide(const std::string& t, float size) const { return MeasureTextEx(font, t.c_str(), std::round(size), 0).x; }
    void middle(const std::string& t, float x, float y, float space, float size, Color color) const
    {
        if (const float needed = wide(t, size); needed > space) { const float s = std::max(size * space / needed, size * 0.6f); y += (size - s) / 2; size = s; }
        std::string shown = t;
        while (shown.size() > 4 && wide(shown, size) > space) { shown.resize(shown.size() - 3); shown += ".."; }
        text(shown, x + (space - wide(shown, size)) / 2, y, size, color);
    }
    static bool pressed(int key, int pad = -1) { return IsKeyPressed(key) || IsKeyPressedRepeat(key) || (pad >= 0 && IsGamepadAvailable(0) && IsGamepadButtonPressed(0, pad)); }
    static bool leave() { return IsKeyPressed(KEY_ESCAPE) || (IsGamepadAvailable(0) && (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT) || IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT))); }
    static float stick(int axis) { const float v = IsGamepadAvailable(0) ? GetGamepadAxisMovement(0, axis) : 0.0f; return std::fabs(v) < 0.18f ? 0.0f : (v - std::copysign(0.18f, v)) / 0.82f; }
    static void back() { DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), Color{26, 22, 20, 255}, Color{8, 8, 12, 255}); }
    static bool over(Rectangle r) { return CheckCollisionPointRec(GetMousePosition(), r); }
    bool onControls() const { for (const Rectangle& r : covered) if (over(r)) return true; return false; }
    static bool mouseMoved() { const Vector2 m = GetMouseDelta(); return m.x != 0 || m.y != 0; }

    void start()
    {
        shaders.load(); modelShader.load();
        for (const char* path : {"C:/Windows/Fonts/georgia.ttf", "C:/Windows/Fonts/segoeui.ttf"})
            if (FileExists(path)) { font = LoadFontEx(path, 64, nullptr, 0); break; }
        if (!font.texture.id) font = GetFontDefault();
        GenTextureMipmaps(&font.texture);
        SetTextureFilter(font.texture, TEXTURE_FILTER_TRILINEAR);
        discs = keptDiscs();
        const std::array<const Disc::Kind*, 2> kinds{&Disc::kXtreme, &Disc::kFirst};
        for (size_t i = 0; i < 2; ++i) if (std::string problem; !discs[i].empty() && !(i ? game.first : game.xtreme).open(discs[i], *kinds[i], problem)) {
            trouble = problem + "  (" + shownName(discs[i]) + ")";
            discs[i].clear(); // (asked for anew; the choice of before stays written down until then)
        }
        openFiles();
        if (!haveLibrary) page = Choose;
        pickedDisc = haveLibrary ? 2 : 0;
    }
    void leaveStage() { unload(stage); if (page == Flying) page = Stages; }
    void closeFiles()
    {
        endExtract();
        if (making.valid()) making.wait();
        making = {}; makingStage = -1;
        figure.close(); dropPictures();
        for (auto& [k, t] : small) UnloadTexture(t);
        small.clear();
        for (Texture2D& t : thumbs) { if (t.id) UnloadTexture(t); t = {}; }
        thumbTried = {};
        library = Library{}; haveLibrary = false;
    }
    void openFiles()
    {
        closeFiles();
        if (!game.xtreme.ready()) return;
        try { library.build(game); haveLibrary = true; }
        catch (const std::exception&) { trouble = "This copy of the game could not be read."; game.xtreme.close(); }
    }
    void close() { leaveStage(); closeFiles(); if (canvas.id) UnloadRenderTexture(canvas); }

    // ---------------------------------------------------------------- small pictures, made while one looks at the page
    std::map<int, Texture2D> small;
    RenderTexture2D canvas{};
    std::future<std::shared_ptr<StageData>> making; // the stage whose small picture comes next, read beside
    int makingStage = -1;
    std::array<bool, kStages> thumbTried{};

    std::shared_ptr<StageData> makeStage(int which, int how) const
    {
        try { return std::make_shared<StageData>(StageMaker(game, which, how).build()); }
        catch (const std::exception&) { return nullptr; }
    }
    // The stages' small pictures, one after the other; `most`: how many of them the page needs.
    void fillStages(int most, bool all = false)
    {
        do {
            if (making.valid()) {
                if (!all && making.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
                const std::shared_ptr<StageData> d = making.get();
                Stage s;
                if (d && load(s, d)) {
                    smallCanvas();
                    BeginTextureMode(canvas);
                    ClearBackground(BLACK);
                    drawStage(s, shaders, startView(*d), {false, 1.25f, 36.0f}, 0.0, kThumbW * 4, kThumbH * 4);
                    EndTextureMode();
                    thumbs[size_t(makingStage)] = smaller();
                }
                unload(s);
            }
            makingStage = -1;
            for (int i = 0; i < most && makingStage < 0; ++i) if (!thumbTried[size_t(i)]) makingStage = i;
            if (makingStage < 0) return;
            thumbTried[size_t(makingStage)] = true;
            making = std::async(std::launch::async, [this, i = makingStage] { return makeStage(i, 0); });
        } while (all);
    }

    static Vector3 away(const Orbit& o) { return {std::sin(o.yaw) * std::cos(o.pitch), std::sin(o.pitch), std::cos(o.yaw) * std::cos(o.pitch)}; }
    static constexpr float kLens = 30.0f;
    // The distance from which a box just fits into the picture.
    static Orbit fit(const Box& b, float yaw, float pitch, float aspect, float space)
    {
        Orbit o; o.yaw = yaw; o.pitch = pitch;
        if (b.empty()) return o;
        o.target = Vector3Scale(Vector3Add(b.min, b.max), 0.5f);
        const Vector3 f = away(o), r = Vector3Normalize(Vector3CrossProduct({0, 1, 0}, f)), u = Vector3CrossProduct(f, r);
        const float ty = std::tan(kLens * DEG2RAD / 2), tx = ty * aspect;
        float d = 0.05f;
        for (int i = 0; i < 8; ++i) {
            const Vector3 p = Vector3Subtract({i & 1 ? b.max.x : b.min.x, i & 2 ? b.max.y : b.min.y, i & 4 ? b.max.z : b.min.z}, o.target);
            const float z = Vector3DotProduct(p, f);
            d = std::max({d, std::fabs(Vector3DotProduct(p, r)) / tx + z, std::fabs(Vector3DotProduct(p, u)) / ty + z});
        }
        o.distance = d * space;
        return o;
    }
    // The side a thing is best looked at from: walls and flags from their broad side.
    Orbit best(Figure& f, float aspect, bool tile) const
    {
        const Box b = f.box(false);
        if (f.info().flat()) return fit(b, 0, 0, aspect, tile ? 1.03f : 1.25f);
        const float w = b.max.x - b.min.x, h = b.max.y - b.min.y, d = b.max.z - b.min.z;
        if (f.people()) return fit(b, tile ? 0.35f : 0.42f, 0.06f, aspect, 1.16f);
        const float yaw = (d > w * 1.8f ? PI / 2 : 0.0f) + (std::max(w, d) > 4 * std::min(w, d) ? 0.3f : 0.6f);
        return fit(b, f.info().upright() ? (d > w ? PI / 2 : 0.0f) + 0.2f : yaw, f.info().upright() ? 0.0f : h > 2.5f * std::max(w, d) ? 0.08f : 0.3f, aspect, 1.08f);
    }
    // Draws the figure; `shift` moves it to the side (share of half the picture), `roll` leans the camera.
    void drawFigure(Figure& f, const Orbit& o, float shape, float shift, float bright, float roll, bool floor, double at)
    {
        const Vector3 way = away(o), eye = Vector3Add(o.target, Vector3Scale(way, o.distance));
        const Vector3 up = Vector3RotateByAxisAngle({0, 1, 0}, way, roll);
        Matrix projection = MatrixPerspective(kLens * DEG2RAD, shape, std::max(o.distance * 0.02, 0.005), std::max(o.distance * 40.0, 100.0));
        projection.m8 += shift;
        const Matrix from = MatrixLookAt(eye, o.target, up), all = MatrixMultiply(from, projection);
        // The light comes along with the eye, from above its left shoulder.
        const Vector3 right = Vector3Normalize(Vector3CrossProduct(up, way)), over = Vector3CrossProduct(way, right);
        f.draw(modelShader, all, Vector3Normalize(Vector3Add(Vector3Scale(way, 0.75f), Vector3Add(Vector3Scale(over, 0.55f), Vector3Scale(right, -0.4f)))), at, bright);
        if (!floor) return;
        const Box b = f.box(false);
        const float span = std::max({b.max.x - b.min.x, b.max.z - b.min.z, 1.0f}), step = std::pow(10.0f, std::ceil(std::log10(span * 0.15f))), y = f.people() || f.rides() ? 0.0f : b.min.y;
        const float cx = std::round(o.target.x / step) * step, cz = std::round(o.target.z / step) * step;
        rlDrawRenderBatchActive();
        rlMatrixMode(RL_PROJECTION); rlPushMatrix(); rlLoadIdentity(); rlMultMatrixf(MatrixToFloat(projection));
        rlMatrixMode(RL_MODELVIEW); rlLoadIdentity(); rlMultMatrixf(MatrixToFloat(from)); // (as BeginMode3D does it)
        rlEnableDepthTest(); rlDisableDepthMask();
        for (int i = -12; i <= 12; ++i) {
            const float s = float(i) * step, e = 12 * step;
            for (int k = -12; k < 12; ++k) { // fades out towards its edge
                const auto fade = [&](float a, float c) { return Fade(Color{180, 170, 150, 255}, 0.34f * std::max(0.0f, 1.0f - std::hypot(a, c) / e)); };
                const float a = float(k) * step, c = a + step;
                rlBegin(RL_LINES);
                for (const auto& [px, pz] : {std::pair{s, a}, {s, c}, {a, s}, {c, s}}) { const Color q = fade(px, pz); rlColor4ub(q.r, q.g, q.b, q.a); rlVertex3f(cx + px, y, cz + pz); }
                rlEnd();
            }
        }
        rlDrawRenderBatchActive();
        rlEnableDepthMask(); rlDisableDepthTest();
        rlMatrixMode(RL_PROJECTION); rlPopMatrix();
        rlMatrixMode(RL_MODELVIEW); rlLoadIdentity();
    }
    static void chequers(Rectangle r, float step)
    {
        DrawRectangleRec(r, Color{58, 56, 60, 255});
        for (int y = 0; float(y) * step < r.height; ++y) for (int x = y & 1; float(x) * step < r.width; x += 2)
            DrawRectangleRec({r.x + float(x) * step, r.y + float(y) * step, std::min(step, r.width - float(x) * step), std::min(step, r.height - float(y) * step)}, Color{74, 72, 78, 255});
    }
    void smallCanvas() { if (!canvas.id) canvas = LoadRenderTexture(kThumbW * 4, kThumbH * 4); }
    // What was drawn on the canvas, four times as large, as a small picture: smooth edges on every card.
    Texture2D smaller()
    {
        const int w = kThumbW * 4, h = kThumbH * 4;
        GenTextureMipmaps(&canvas.texture);
        static RenderTexture2D little{};
        if (!little.id) little = LoadRenderTexture(kThumbW, kThumbH);
        SetTextureFilter(canvas.texture, TEXTURE_FILTER_TRILINEAR);
        BeginTextureMode(little);
        rlDisableColorBlend();
        DrawTexturePro(canvas.texture, {0, 0, float(w), float(h)}, {0, 0, float(kThumbW), float(kThumbH)}, {}, 0, WHITE); // (upside down twice: upright)
        rlDrawRenderBatchActive(); rlEnableColorBlend();
        EndTextureMode();
        void* dots = rlReadTexturePixels(little.texture.id, kThumbW, kThumbH, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        for (int i = 0; i < kThumbW * kThumbH; ++i) static_cast<uint8_t*>(dots)[i * 4 + 3] = 255;
        Texture2D out = LoadTextureFromImage(Image{dots, kThumbW, kThumbH, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8});
        RL_FREE(dots);
        GenTextureMipmaps(&out);
        SetTextureFilter(out, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(out, TEXTURE_WRAP_CLAMP);
        return out;
    }
    void makeSmall(int which)
    {
        const int w = kThumbW * 4, h = kThumbH * 4;
        smallCanvas();
        Figure f;
        const Thing& t = library.things[size_t(which)];
        const bool ok = f.open(library, which);
        if (ok) f.pose(0);
        BeginTextureMode(canvas);
        ClearBackground(Color{38, 35, 34, 255});
        DrawRectangleGradientV(0, 0, w, h, Color{58, 54, 52, 255}, Color{22, 20, 22, 255});
        if (ok) {
            Orbit o = best(f, float(kThumbW) / kThumbH, true);
            if (t.upright()) { // weapons lie across the picture
                const Box b = f.box(false);
                const float tall = b.max.y - b.min.y, broad = std::max(b.max.x - b.min.x, b.max.z - b.min.z);
                o.distance = (tall * 0.42f + broad * 0.35f) / std::tan(kLens * DEG2RAD / 2) * 0.98f;
            }
            drawFigure(f, o, float(kThumbW) / kThumbH, 0, t.flat() ? 1.0f : 1.15f, t.upright() ? 0.93f : 0.0f, false, 0);
        }
        EndTextureMode();
        small[which] = smaller();
        f.close();
    }
    // Makes the ones a page shows, a few at a time so that the page stays quick.
    void fill(const std::vector<int>& wanted, bool all = false)
    {
        if (small.size() > 500) { // far more than a page: forget the ones not on it
            for (auto i = small.begin(); i != small.end();)
                if (std::find(wanted.begin(), wanted.end(), i->first) == wanted.end()) { UnloadTexture(i->second); i = small.erase(i); } else ++i;
        }
        const double begin = GetTime();
        for (const int k : wanted) {
            if (small.count(k)) continue;
            makeSmall(k);
            if (!all && GetTime() - begin > 0.010) return;
        }
    }

    // ---------------------------------------------------------------- pages of tiles
    struct Grid { float left, top, tw, th, gap; int columns; Rectangle at(int i, float scroll = 0) const { return {left + float(i % columns) * (tw + gap), top + float(i / columns) * (th + gap) - scroll, tw, th}; } };
    static Grid grid(int count, int columns, float shape, float from, float to)
    {
        const float w = float(GetScreenWidth()), h = float(GetScreenHeight()), gap = w * 0.014f;
        const int rows = (count + columns - 1) / columns;
        const float th = std::min((h * (to - from) - float(rows - 1) * gap) / float(rows), (w * 0.94f - float(columns - 1) * gap) / float(columns) * shape), tw = th / shape;
        return {(w - float(columns) * tw - float(columns - 1) * gap) / 2, h * from + (h * (to - from) - float(rows) * th - float(rows - 1) * gap) / 2, tw, th, gap, columns};
    }
    void tile(Rectangle r, const Texture2D* t, const std::string& name, const std::string& more, bool on) const
    {
        const float label = r.height * 0.18f;
        DrawRectangleRec({r.x - 3, r.y - 3, r.width + 6, r.height + 6}, on ? kLine : Color{60, 54, 48, 255});
        DrawRectangleRec(r, Color{20, 18, 18, 255});
        if (t && t->id) DrawTexturePro(*t, {0, 0, float(t->width), float(t->height)}, {r.x, r.y, r.width, r.height - label}, {}, 0, on ? WHITE : Color{215, 215, 215, 255});
        const float size = label * 0.58f;
        const std::string all = more.empty() ? name : name + "  " + more;
        middle(all, r.x + r.width * 0.03f, r.y + r.height - label + (label - size) / 2, r.width * 0.94f, size, on ? Color{255, 236, 190, 255} : kPale);
    }
    void title(const std::string& head, const std::string& line, bool bad = false) const
    {
        const float w = float(GetScreenWidth()), h = float(GetScreenHeight()), big = h * 0.052f, less = h * 0.024f;
        text(head, (w - wide(head, big)) / 2, h * 0.026f, big, kGold);
        text(line, (w - wide(line, less)) / 2, h * 0.090f, less, bad ? Color{255, 140, 120, 255} : kDim);
    }
    // Moves the chosen tile with the arrow keys or the pad.
    static bool walk(int& picked, int count, int columns)
    {
        const int before = picked;
        if (pressed(KEY_RIGHT, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) picked = (picked + 1) % count;
        if (pressed(KEY_LEFT, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) picked = (picked + count - 1) % count;
        if (pressed(KEY_DOWN, GAMEPAD_BUTTON_LEFT_FACE_DOWN)) picked = picked + columns < count ? picked + columns : picked / columns == (count - 1) / columns ? picked % columns : count - 1;
        if (pressed(KEY_UP, GAMEPAD_BUTTON_LEFT_FACE_UP)) picked = picked >= columns ? picked - columns : std::min(count - 1, (count - 1) / columns * columns + picked);
        return picked != before;
    }
    static bool chosen() { return IsKeyPressed(KEY_ENTER) || (IsGamepadAvailable(0) && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN)); }

#include "choose.inc"

    int startCount() const { return 1 + int(library.categories.size()); }
    void enter(int i) { pickedStart = i; if (i == 0) page = Stages; else openList(i - 1); }
    Grid startGrid() const { return grid(20, 5, 0.80f, 0.13f, 0.975f); }
    static constexpr const char* kExtractAll = "Extract all (F3)";
    bool wantsExtract() const { return IsKeyPressed(KEY_F3) || cornerClicked(1, kExtractAll) || (IsGamepadAvailable(0) && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_LEFT)); }
    void startPage()
    {
        const int count = startCount();
        const Grid g = startGrid();
        if (!extracting) {
            for (int i = 0; i < count; ++i) if (over(g.at(i))) { if (mouseMoved()) pickedStart = i; if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) { enter(i); return; } }
            walk(pickedStart, count, g.columns);
            if (chosen()) { enter(pickedStart); return; }
            if (leave()) { quit = true; return; }
            if (cornerClicked(0, kMyCopy) || IsKeyPressed(KEY_F2)) { page = Choose; message.clear(); return; }
            if (droppedDisc()) return;
            if (typing()) { listCategory = -1; pickedItem = 0; scroll = 0; refresh(); page = List; return; }
        }
        back();
        title("Dynasty Warriors 3", !message.empty() ? message : "Pick a category, or type a name to search everything", !message.empty());
        std::vector<int> covers;
        for (const Category& c : library.categories) covers.push_back(c.cover);
        fill(covers); fillStages(1);
        for (int i = 0; i < count; ++i) {
            const Texture2D* t = i == 0 ? &thumbs[0] : small.count(covers[size_t(i - 1)]) ? &small[covers[size_t(i - 1)]] : nullptr;
            tile(g.at(i), t, i == 0 ? "Stages" : library.categories[size_t(i - 1)].name, "(" + std::to_string(i ? library.categories[size_t(i - 1)].count : kStages) + ")", i == pickedStart);
        }
        drawCorner(0, kMyCopy); drawCorner(1, kExtractAll);
        if (extracting) extractPanel(); else if (wantsExtract()) openExtract();
    }
    static Grid stageGrid() { return grid(kStages, 6, 0.80f, 0.13f, 0.975f); }
    void stagesPage()
    {
        const Grid g = stageGrid();
        if (!extracting) {
            if (leave() || IsKeyPressed(KEY_BACKSPACE)) { page = Start; message.clear(); return; }
            for (int i = 0; i < kStages; ++i) if (over(g.at(i))) { if (mouseMoved()) pickedStage = i; if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) { fly(i); return; } }
            walk(pickedStage, kStages, g.columns);
            if (chosen()) { fly(pickedStage); return; }
        }
        back();
        title("Stages", message.empty() ? "Pick a stage to fly through   (Esc: back)" : message, !message.empty());
        fillStages(kStages);
        for (int i = 0; i < kStages; ++i) tile(g.at(i), &thumbs[size_t(i)], library.stageName(i), "", i == pickedStage);
        drawCorner(1, kExtractAll);
        if (extracting) extractPanel(); else if (wantsExtract()) openExtract();
    }

    // ---- everything of a category, or everything found
    int listCategory = 0, pickedItem = 0;
    std::string search;
    std::vector<int> listed;
    float scroll = 0, scrollTo = 0;
    bool barHeld = false;

    bool typing()
    {
        bool changed = false;
        for (int c = GetCharPressed(); c; c = GetCharPressed()) if (c > 32 || (c == 32 && !search.empty())) if (c < 127 && search.size() < 40) { search += char(c); changed = true; }
        if (!search.empty() && (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE))) { search.pop_back(); changed = true; }
        return changed;
    }
    void refresh()
    {
        const auto low = [](std::string s) { for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c))); return s; };
        std::vector<std::string> words;
        std::istringstream in(low(search));
        for (std::string w; in >> w;) words.push_back(w);
        listed.clear();
        for (int round = 0; round < 3 && listed.empty(); ++round) { // by name, else by what is said about it, else by category
            for (size_t i = 0; i < library.things.size(); ++i) {
                const Thing& t = library.things[i];
                if (listCategory >= 0 && t.category != listCategory) continue;
                const std::string all = low(t.name + (round > 0 ? " " + t.about : "") + (round > 1 ? " " + library.categories[size_t(t.category)].name : ""));
                if (std::all_of(words.begin(), words.end(), [&](const std::string& w) { return all.find(w) != std::string::npos; })) listed.push_back(int(i));
            }
        }
        pickedItem = std::clamp(pickedItem, 0, std::max(0, int(listed.size()) - 1));
    }
    void openList(int category) { listCategory = category; search.clear(); pickedItem = 0; scroll = scrollTo = 0; refresh(); page = List; }
    static Grid listGrid()
    {
        const float w = float(GetScreenWidth()), h = float(GetScreenHeight()), gap = w * 0.012f;
        const int columns = std::max(3, int(w * 0.94f / (h * 0.27f + gap)));
        const float tw = (w * 0.94f - float(columns - 1) * gap) / float(columns);
        return {w * 0.03f - 6, h * 0.135f, tw, tw * 0.75f / 0.82f, gap, columns};
    }
    void listPage()
    {
        const float w = float(GetScreenWidth()), h = float(GetScreenHeight());
        const Grid g = listGrid();
        const int count = int(listed.size());
        const float shown = h - g.top - h * 0.01f, tall = float((count + g.columns - 1) / g.columns) * (g.th + g.gap), most = std::max(0.0f, tall - shown);
        if (!extracting && (leave() || (search.empty() && IsKeyPressed(KEY_BACKSPACE)))) { search.clear(); message.clear(); page = Start; return; }
        if (!extracting && typing()) { pickedItem = 0; scrollTo = 0; if (search.empty() && listCategory < 0) { page = Start; return; } refresh(); return; }
        const Rectangle bar{w - w * 0.018f, g.top, w * 0.010f, shown - 4}, knob{bar.x, bar.y + (most > 0 ? scroll / most * (bar.height - std::max(30.0f, bar.height * shown / tall)) : 0), bar.width, std::max(30.0f, bar.height * std::min(1.0f, shown / std::max(tall, 1.0f)))};
        if (!extracting && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && most > 0 && over({bar.x - 8, bar.y, bar.width + 16, bar.height})) barHeld = true;
        if (barHeld) { scrollTo = scroll = std::clamp((GetMousePosition().y - bar.y - knob.height / 2) / std::max(bar.height - knob.height, 1.0f), 0.0f, 1.0f) * most; }
        for (int i = 0; i < count && !barHeld && !extracting; ++i) {
            const Rectangle r = g.at(i, scroll);
            if (GetMousePosition().y < g.top - 3 || !over(r)) continue;
            if (mouseMoved()) pickedItem = i;
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) { pickedItem = i; show(i); return; }
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) barHeld = false;
        if (count && !extracting) {
            bool moved = walk(pickedItem, count, g.columns);
            const int leap = std::max(1, int(shown / (g.th + g.gap))) * g.columns;
            if (pressed(KEY_PAGE_DOWN, GAMEPAD_BUTTON_RIGHT_TRIGGER_1)) { pickedItem = std::min(count - 1, pickedItem + leap); moved = true; }
            if (pressed(KEY_PAGE_UP, GAMEPAD_BUTTON_LEFT_TRIGGER_1)) { pickedItem = std::max(0, pickedItem - leap); moved = true; }
            if (pressed(KEY_HOME)) { pickedItem = 0; moved = true; }
            if (pressed(KEY_END)) { pickedItem = count - 1; moved = true; }
            if (moved) { const float y = float(pickedItem / g.columns) * (g.th + g.gap); scrollTo = std::clamp(scrollTo, y + g.th + g.gap * 1.5f - shown, y); }
            if (chosen()) { show(pickedItem); return; }
        }
        scrollTo = std::clamp(scrollTo - (extracting ? 0.0f : GetMouseWheelMove()) * (g.th + g.gap) * 0.6f, 0.0f, most);
        scroll += (scrollTo - scroll) * std::min(1.0f, GetFrameTime() * 18); if (std::fabs(scroll - scrollTo) < 0.5f) scroll = scrollTo;
        back();
        std::vector<int> wanted;
        for (int i = 0; i < count; ++i) { const Rectangle r = g.at(i, scroll); if (r.y < h && r.y + r.height > g.top) wanted.push_back(listed[size_t(i)]); }
        fill(wanted);
        BeginScissorMode(0, int(g.top) - 4, int(w), int(h));
        for (int i = 0; i < count; ++i) {
            const Rectangle r = g.at(i, scroll);
            if (r.y > h || r.y + r.height < g.top) continue;
            const int k = listed[size_t(i)];
            tile(r, small.count(k) ? &small[k] : nullptr, library.things[size_t(k)].name, "", i == pickedItem);
        }
        if (most > 0) { DrawRectangleRec(bar, Color{40, 36, 34, 255}); DrawRectangleRec(knob, barHeld ? kLine : Color{120, 104, 76, 255}); }
        EndScissorMode();
        const std::string number = std::to_string(count) + (search.empty() ? "   (type to search, Esc: back)" : count == 1 ? " found   (Esc: back)" : " found   (Esc: back)");
        title(listCategory < 0 ? "Everything" : library.categories[size_t(listCategory)].name, !message.empty() ? message : search.empty() ? number : "\"" + search + "\":  " + number, !message.empty());
        if (!count) return;
        drawCorner(1, kExtractAll);
        if (extracting) extractPanel(); else if (wantsExtract()) openExtract();
    }

    // ---------------------------------------------------------------- one thing
    Figure figure;
    Orbit orbit;
    float light = 1.0f, pace = 1.0f, moveScroll = 0, moveScrollTo = 0;
    bool playing = true, turning = false, ground = true, showPictures = false, riding = false;
    std::vector<Texture2D> plain; // the model's pictures, as they are

    void dropPictures() { for (const auto& t : plain) UnloadTexture(t); plain.clear(); }
    float panel() const { return figure.moves.size() > 1 ? std::max(210.0f, float(GetScreenHeight()) * 0.30f) : 0.0f; }
    float aspect() const { return float(GetScreenWidth()) / float(std::max(1, GetScreenHeight())); }
    void reset()
    {
        if (figure.thing < 0) return;
        const float free = 1 - panel() / float(GetScreenWidth());
        orbit = best(figure, aspect() * free, false); orbit.distance *= 1.10f;
        riding = figure.rides();
    }
    void show(int i)
    {
        dropPictures();
        pickedItem = i;
        if (!figure.open(library, listed[size_t(i)])) { figure.close(); message = "This one could not be opened."; page = List; return; }
        message.clear();
        showPictures = false; moveScroll = moveScrollTo = 0; playing = true;
        figure.pose(0);
        reset();
        page = Asset;
    }
    void setMove(int m)
    {
        figure.setMove(m); figure.pose(0); playing = true;
        if (figure.rides() != riding) { const Orbit old = orbit; reset(); orbit.yaw = old.yaw; orbit.pitch = old.pitch; }
        // keep the chosen row in sight
        const float row = rowHeight(), y = rowOf(figure.move) * row, tall = float(GetScreenHeight()) - 20 - row * 1.6f;
        moveScrollTo = std::clamp(moveScrollTo, y - tall + row * 3, std::max(0.0f, y - row * 2));
    }
    static float rowHeight() { return std::max(20.0f, float(GetScreenHeight()) * 0.028f); }
    bool headings() const { for (const Move* m : figure.moves) if (m->group != figure.moves[0]->group) return true; return false; }
    float rowOf(int move) const // rows above a move, headings and all
    {
        float n = 0; int group = -1;
        const bool heads = headings();
        for (int i = 0; i <= move && size_t(i) < figure.moves.size(); ++i) { if (heads && figure.moves[size_t(i)]->group != group) { group = figure.moves[size_t(i)]->group; n += 1.25f; } n += 1; }
        return n - 1;
    }
    void moveList()
    {
        const float w = float(GetScreenWidth()), h = float(GetScreenHeight()), pw = panel(), row = rowHeight(), size = row * 0.78f;
        if (pw <= 0) return;
        const Rectangle box{w - pw, 0, pw, h};
        coveredNow.push_back(box);
        const float top = row * 1.6f, shown = h - top - 6, tall = (rowOf(int(figure.moves.size()) - 1) + 1) * row, most = std::max(0.0f, tall - shown);
        if (over(box)) moveScrollTo -= GetMouseWheelMove() * row * 3;
        moveScrollTo = std::clamp(moveScrollTo, 0.0f, most);
        moveScroll += (moveScrollTo - moveScroll) * std::min(1.0f, GetFrameTime() * 18);
        DrawRectangleRec(box, Color{0, 0, 0, 120});
        text("Moves (" + std::to_string(figure.moves.size()) + ")", box.x + 12, row * 0.35f, row * 0.95f, kGold);
        BeginScissorMode(int(box.x), int(top), int(pw), int(shown));
        const bool heads = headings();
        int group = -1, click = -1;
        float y = top - moveScroll;
        for (size_t i = 0; i < figure.moves.size(); ++i) {
            const Move& m = *figure.moves[i];
            if (heads && m.group != group) { group = m.group; if (y > top - row * 2 && y < h) text(kGroups[std::min<int>(group, kLastGroup)], box.x + 12, y + row * 0.35f, size, Color{214, 170, 84, 255}); y += row * 1.25f; }
            const Rectangle r{box.x + 6, y, pw - 12 - (most > 0 ? 10 : 0), row};
            if (y > top - row && y < h) {
                const bool hot = over(r) && GetMousePosition().y > top;
                if (int(i) == figure.move) DrawRectangleRec(r, Color{120, 92, 44, 200}); else if (hot) DrawRectangleRec(r, Color{80, 72, 60, 160});
                text(m.name, r.x + 14, y + (row - size) / 2, size, int(i) == figure.move ? Color{255, 240, 205, 255} : kPale);
                if (hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) click = int(i);
            }
            y += row;
        }
        if (most > 0) { const float k = std::max(30.0f, shown * shown / tall); DrawRectangleRec({w - 9, top + moveScroll / most * (shown - k), 5, k}, Color{120, 104, 76, 255}); }
        EndScissorMode();
        if (click >= 0) setMove(click);
    }
    // A button with its key. The row starts anew when it is full.
    bool button(const std::string& key, const std::string& label, float& x, float& y, bool on = false)
    {
        const float size = std::max(14.0f, float(GetScreenHeight()) * 0.022f), tall = size * 1.6f, gap = size * 0.4f, kw = wide(key, size), lw = wide(label, size), all = kw + lw + gap * 3;
        if (x + all > float(GetScreenWidth()) - panel() - gap && x > gap * 2) { x = gap * 1.5f; y -= tall + gap * 0.7f; }
        const Rectangle r{x, y - tall, all, tall};
        const bool hot = over(r);
        coveredNow.push_back(r);
        DrawRectangleRec(r, on ? Color{104, 80, 40, 220} : hot ? Color{70, 64, 56, 230} : Color{0, 0, 0, 150});
        text(key, x + gap, r.y + (tall - size) / 2, size, kGold); text(label, x + gap * 2 + kw, r.y + (tall - size) / 2, size, Color{235, 230, 220, 255});
        x += all + gap * 0.7f;
        return hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    }
    void step(int by) { if (!listed.empty()) { const int n = int(listed.size()); show(((pickedItem + by) % n + n) % n); } }
    void assetPage(float dt)
    {
        const Thing& t = figure.info();
        const float w = float(GetScreenWidth()), h = float(GetScreenHeight());
        const bool flat = t.flat(), moves = figure.moves.size() > 1;
        if (extracting) { // everything stands still
            back();
            { Orbit o = orbit; if (moves) { o.target.x += figure.root.x; o.target.z += figure.root.z; } drawFigure(figure, o, aspect(), panel() / w, light, 0, ground, time); }
            extractPanel();
            return;
        }
        if (leave() || IsKeyPressed(KEY_BACKSPACE)) { if (showPictures) { showPictures = false; return; } page = List; scrollToPicked(); figure.close(); dropPictures(); return; }
        if (pressed(KEY_RIGHT, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) { step(1); return; }
        if (pressed(KEY_LEFT, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) { step(-1); return; }
        if (moves && pressed(KEY_DOWN, GAMEPAD_BUTTON_LEFT_FACE_DOWN)) setMove(figure.move + 1);
        if (moves && pressed(KEY_UP, GAMEPAD_BUTTON_LEFT_FACE_UP)) setMove(figure.move - 1);
        const auto hit = [](int key, int pad = -1) { return IsKeyPressed(key) || (pad >= 0 && IsGamepadAvailable(0) && IsGamepadButtonPressed(0, pad)); };
        enum { Colour = 1, Weapon = 2, Pause = 4, Slow = 8, Turn = 16, Pictures = 32, Ground = 64, Bright = 128, Reset = 256, Next = 512, Previous = 1024, Sharp = 2048, Back = 4096, Extract = 8192 };
        int act = (hit(KEY_C, GAMEPAD_BUTTON_RIGHT_FACE_LEFT) ? Colour : 0) | (hit(KEY_V, GAMEPAD_BUTTON_RIGHT_FACE_UP) ? Weapon : 0) | (hit(KEY_SPACE, GAMEPAD_BUTTON_RIGHT_FACE_DOWN) ? Pause : 0) | (hit(KEY_S) ? Slow : 0) |
                  (hit(KEY_T) ? Turn : 0) | (hit(KEY_P) ? Pictures : 0) | (hit(KEY_G) ? Ground : 0) | (hit(KEY_B) ? Bright : 0) | (hit(KEY_R, GAMEPAD_BUTTON_RIGHT_THUMB) ? Reset : 0) | (hit(KEY_F) ? Sharp : 0) | (hit(KEY_X, GAMEPAD_BUTTON_MIDDLE_LEFT) ? Extract : 0);
        if (IsKeyPressed(KEY_H)) help = !help;

        // ---- mouse
        const Vector2 mouse = GetMouseDelta();
        const bool left = IsMouseButtonDown(MOUSE_BUTTON_LEFT), other = IsMouseButtonDown(MOUSE_BUTTON_RIGHT) || IsMouseButtonDown(MOUSE_BUTTON_MIDDLE);
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) || IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE)) grabbed = !onControls();
        const float wheel = onControls() ? 0.0f : GetMouseWheelMove();
        if (!showPictures) {
            if (grabbed && left && !other) { orbit.yaw -= mouse.x / h * 5.0f; orbit.pitch += mouse.y / h * 4.0f; }
            if (grabbed && other) {
                const Vector3 way = away(orbit), right = Vector3Normalize(Vector3CrossProduct({0, 1, 0}, way)), up = Vector3CrossProduct(way, right);
                const float s = 2 * orbit.distance * std::tan(kLens * DEG2RAD / 2) / h;
                orbit.target = Vector3Add(orbit.target, Vector3Add(Vector3Scale(right, -mouse.x * s), Vector3Scale(up, mouse.y * s)));
            }
            orbit.yaw += stick(GAMEPAD_AXIS_LEFT_X) * 2.4f * dt; orbit.pitch += -stick(GAMEPAD_AXIS_LEFT_Y) * 1.6f * dt;
            orbit.target.y -= stick(GAMEPAD_AXIS_RIGHT_Y) * orbit.distance * 0.4f * dt;
            const float pad = IsGamepadAvailable(0) ? (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_2) ? 1.0f : 0.0f) - (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_TRIGGER_2) ? 1.0f : 0.0f) : 0.0f;
            orbit.distance = std::clamp(orbit.distance * std::pow(0.88f, wheel) * std::exp(-pad * dt * 1.5f), 0.1f, 3000.0f);
            if (turning) orbit.yaw += dt * 0.5f;
            orbit.pitch = std::clamp(orbit.pitch, -1.55f, 1.55f); orbit.yaw = std::remainder(orbit.yaw, 2 * PI);
        }

        // ---- the thing
        back();
        if (moves && playing) figure.advance(dt * double(pace));
        if (moves) figure.pose(float(figure.frame));
        Orbit o = orbit;
        if (moves) { o.target.x += figure.root.x; o.target.z += figure.root.z; } // the camera walks along
        if (!showPictures) drawFigure(figure, o, aspect(), panel() / w, light, 0, ground, time);
        else ownPictures();

        // ---- names, buttons, moves
        coveredNow.clear();
        const float size = std::max(15.0f, h * 0.024f), edge = h * 0.022f;
        std::string line = library.categories[size_t(t.category)].name + "   " + std::to_string(pickedItem + 1) + " of " + std::to_string(listed.size());
        if (!t.about.empty()) line += "   |   " + t.about;
        if (flat && !figure.body.parts.empty()) { const PictureInfo& p = library.pictures[size_t(figure.body.parts[0].picture)]; line += "   |   " + std::to_string(p.width) + " x " + std::to_string(p.height); }
        text(t.name, edge, edge * 0.7f, size * 1.7f, kGold);
        text(line, edge, edge * 0.7f + size * 1.85f, size, kPale);
        if (help) {
            float x = size * 0.6f, y = h - size * 0.5f;
            const auto key = [&](const char* k, const std::string& label, int what, bool on = false) { if (button(k, label, x, y, on)) act |= what; };
            const int colours = figure.colourCount();
            key("Esc", "back", Back); key("Left", "previous", Previous); key("Right", "next", Next); key("X", "extract / convert", Extract);
            if (colours > 1) key("C", (flat ? "colours " : "colour ") + std::to_string(figure.colour + 1) + " of " + std::to_string(colours), Colour);
            {
                if (moves && !t.styles.empty() && (figure.right.vao || figure.left.vao || !figure.armed)) key("V", figure.armed ? "weapon" + (": " + t.styles[size_t(figure.style)].name) : "weapon: hidden", Weapon);
                if (moves) { key("Space", playing ? "pause" : "play", Pause, !playing); key("S", pace == 1.0f ? "slow motion" : pace == 0.5f ? "speed 1/2" : "speed 1/8", Slow, pace != 1.0f); }
                key("T", "turn round", Turn, turning); if (!flat) key("P", "its pictures", Pictures, showPictures); key("G", "ground", Ground, ground);
                key("B", light == 1.0f ? "brightness" : TextFormat("brightness %.1fx", double(light)), Bright, light != 1.0f);
                if (flat) key("F", figure.body.sharp ? "sharp dots" : "smooth", Sharp, figure.body.sharp);
            }
            key("R", "reset view", Reset);
            const std::string mouseHelp = "Drag: turn    Right drag: move    Wheel: nearer / farther    H: hide all this";
            const Rectangle hint{size * 0.6f, y - size * 3.2f, wide(mouseHelp, size * 0.9f), size * 1.2f};
            text(mouseHelp, hint.x, hint.y, size * 0.9f, kDim);
            moveList();
        }
        covered = coveredNow;

        if (act & Back) { if (showPictures) showPictures = false; else { page = List; scrollToPicked(); figure.close(); dropPictures(); return; } }
        if (act & Next) { step(1); return; }
        if (act & Previous) { step(-1); return; }
        if (act & Colour) { figure.setColour(figure.colour + 1); if (showPictures) loadPlain(); }
        if (act & Weapon && moves && !t.styles.empty()) { // every weapon of his kind, then none
            if (!figure.armed) { figure.armed = true; figure.setStyle(0); } else if (figure.style + 1 < int(t.styles.size())) figure.setStyle(figure.style + 1); else figure.armed = false;
            figure.pose(float(figure.frame));
        }
        if (act & Pause) playing = !playing;
        if (act & Slow) pace = pace == 1.0f ? 0.5f : pace == 0.5f ? 0.125f : 1.0f;
        if (act & Turn) turning = !turning;
        if (act & Pictures && !flat) { showPictures = !showPictures; if (showPictures) loadPlain(); }
        if (act & Ground) ground = !ground;
        if (act & Bright) light = light < 1.4f ? 1.5f : light < 1.9f ? 2.0f : light < 2.9f ? 3.0f : 1.0f;
        if (act & Reset) reset();
        if (act & Sharp && flat) { figure.body.sharp = !figure.body.sharp; figure.setColour(figure.colour); }
        if (act & Extract) openExtract();
    }
    void scrollToPicked()
    {
        const Grid g = listGrid();
        const float shown = float(GetScreenHeight()) * 0.99f - g.top, y = float(pickedItem / g.columns) * (g.th + g.gap);
        scroll = scrollTo = std::max(0.0f, std::clamp(scrollTo, y + g.th + g.gap * 1.5f - shown, std::max(y, y + g.th + g.gap * 1.5f - shown)));
    }
    // The pictures painted on a model, side by side.
    void loadPlain()
    {
        for (const auto& t : plain) UnloadTexture(t);
        plain.clear();
        std::vector<std::array<int, 2>> done;
        const auto add = [&](const GameModel& m) {
            for (const auto& k : m.textureOf) {
                if (std::find(done.begin(), done.end(), k) != done.end()) continue;
                done.push_back(k); plain.push_back(library.texture(k[0], k[1], false)); SetTextureFilter(plain.back(), TEXTURE_FILTER_BILINEAR);
            }
        };
        add(figure.body);
        if (figure.armed) { if (figure.right.vao) add(figure.right); if (figure.left.vao) add(figure.left); }
    }
    void ownPictures()
    {
        const float w = float(GetScreenWidth()) - panel(), h = float(GetScreenHeight()), top = h * 0.13f, tall = h * 0.68f;
        const int n = int(plain.size());
        if (!n) return;
        int columns = 1;
        float cell = 0;
        for (int c = 1; c <= n; ++c) { const float s = std::min(w * 0.96f / float(c), tall / float((n + c - 1) / c)); if (s > cell) { cell = s; columns = c; } }
        const float left = (w - cell * float(columns)) / 2;
        for (int i = 0; i < n; ++i) {
            const Texture2D& t = plain[size_t(i)];
            const float s = (cell - 8) / float(std::max(t.width, t.height)), tw = float(t.width) * s, th = float(t.height) * s;
            const Rectangle r{left + float(i % columns) * cell + (cell - tw) / 2, top + float(i / columns) * cell + (cell - th) / 2, tw, th};
            chequers(r, 12);
            DrawTexturePro(t, {0, 0, float(t.width), float(t.height)}, r, {}, 0, WHITE);
        }
    }

#include "extract.inc"

    // ---------------------------------------------------------------- in a stage
    Stage stage;
    int current = 0, layout = 0;
    View view;
    Look look;
    float flySpeed = 1.0f;

    bool fly(int which, int how = 0)
    {
        BeginDrawing(); back(); // (a stage takes a moment)
        const float big = float(GetScreenHeight()) * 0.052f;
        text(library.stageName(which), (float(GetScreenWidth()) - wide(library.stageName(which), big)) / 2, float(GetScreenHeight()) * 0.46f, big, kGold);
        EndDrawing();
        BeginDrawing(); ClearBackground(BLACK);
        const bool same = page == Flying && which == current;
        if (!load(stage, makeStage(which, how))) { unload(stage); message = "That stage could not be read from the disc."; page = Stages; return false; }
        message.clear();
        if (!same) view = startView(*stage.data);
        if (which != current || layouts.empty()) {
            layouts.clear();
            std::vector<std::vector<File>> before;
            for (int i = 0; i < int(std::size(kLayouts)); ++i) {
                std::vector<File> now;
                try { now = StageFiles(game, which, i).own(game); } catch (const std::exception&) { continue; }
                if (std::any_of(before.begin(), before.end(), [&](const std::vector<File>& b) { return std::equal(b.begin(), b.end(), now.begin(), now.end(), [](const File& x, const File& y) { return x == y || *x == *y; }); })) continue;
                before.push_back(std::move(now)); layouts.push_back(i);
            }
        }
        current = pickedStage = which; layout = how; page = Flying;
        return true;
    }
    std::vector<int> layouts; // the versions of this stage that differ: another light, another sky, things in other places
    void flying(float dt)
    {
        const bool pad = IsGamepadAvailable(0);
        const auto key = [](int k) { return IsKeyDown(k) ? 1.0f : 0.0f; };
        const auto held = [&](int b) { return pad && IsGamepadButtonDown(0, b) ? 1.0f : 0.0f; };
        if (extracting) { drawStage(stage, shaders, view, look, time, GetRenderWidth(), GetRenderHeight()); extractPanel(); return; }
        if (IsKeyPressed(KEY_X) || (pad && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_LEFT))) { openExtract(); view.speed = {}; }
        if (leave() || IsKeyPressed(KEY_BACKSPACE)) { leaveStage(); return; }
        if (IsKeyPressed(KEY_H)) help = !help;
        if (IsKeyPressed(KEY_F)) look.fog = !look.fog;
        if (IsKeyPressed(KEY_B)) look.light = look.light < 1.4f ? 1.5f : look.light < 1.9f ? 2.0f : look.light < 2.9f ? 3.0f : 1.0f;
        if (IsKeyPressed(KEY_R)) { view = startView(*stage.data); flySpeed = 1.0f; }
        if (IsKeyPressed(KEY_T)) view = topView(*stage.data);
        if (pressed(KEY_PAGE_DOWN)) { fly((current + 1) % kStages); return; }
        if (pressed(KEY_PAGE_UP)) { fly((current + kStages - 1) % kStages); return; }
        if (IsKeyPressed(KEY_L)) if (const std::vector<int>& all = layouts; all.size() > 1) {
            const auto i = std::find(all.begin(), all.end(), layout);
            fly(current, i == all.end() || i + 1 == all.end() ? all[0] : *(i + 1));
            return;
        }

        const Vector2 mouse = GetMouseDelta();
        const float perDot = 1.0f / float(std::max(GetScreenHeight(), 1));
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) { view.yaw += mouse.x * perDot * 2.2f; view.pitch -= mouse.y * perDot * 2.2f; }
        view.yaw += (stick(GAMEPAD_AXIS_RIGHT_X) * 1.9f + (key(KEY_RIGHT) - key(KEY_LEFT)) * 1.2f) * dt;
        view.pitch += (-stick(GAMEPAD_AXIS_RIGHT_Y) * 1.6f + (key(KEY_UP) - key(KEY_DOWN)) * 1.0f) * dt;
        view.pitch = std::clamp(view.pitch, -1.5607f, 1.5607f);
        view.yaw = std::remainder(view.yaw, 2 * PI);
        if (const float wheel = GetMouseWheelMove(); wheel != 0) flySpeed = std::clamp(flySpeed * std::pow(1.25f, wheel), 0.1f, 8.0f);

        const float x = key(KEY_D) - key(KEY_A) + stick(GAMEPAD_AXIS_LEFT_X), z = key(KEY_W) - key(KEY_S) - stick(GAMEPAD_AXIS_LEFT_Y);
        const float y = key(KEY_E) + key(KEY_SPACE) - key(KEY_Q) + held(GAMEPAD_BUTTON_RIGHT_TRIGGER_1) - held(GAMEPAD_BUTTON_LEFT_TRIGGER_1);
        const bool fast = IsKeyDown(KEY_LEFT_SHIFT) || held(GAMEPAD_BUTTON_RIGHT_TRIGGER_2) > 0, slow = IsKeyDown(KEY_LEFT_CONTROL) || held(GAMEPAD_BUTTON_LEFT_TRIGGER_2) > 0;
        // Higher up everything is farther away, so it goes faster by itself.
        const float speed = flySpeed * (18.0f + std::fabs(view.eye.y) * 0.35f) * (fast ? 4.0f : slow ? 0.25f : 1.0f);
        Vector3 want = Vector3Add(Vector3Scale(view.right(), x), Vector3Add(Vector3Scale(view.forward(), z), Vector3{0, y, 0}));
        if (const float length = Vector3Length(want); length > 1) want = Vector3Scale(want, 1 / length);
        view.speed = Vector3Lerp(view.speed, Vector3Scale(want, speed), 1 - std::exp(-dt * 10));
        view.eye = Vector3Add(view.eye, Vector3Scale(view.speed, dt));
        const StageData& d = *stage.data;
        const float far = sizeOf(d);
        view.eye.x = std::clamp(view.eye.x, d.low[0] - far, d.high[0] + far); view.eye.z = std::clamp(view.eye.z, d.low[2] - far, d.high[2] + far); view.eye.y = std::clamp(view.eye.y, d.low[1] - 60.0f, d.high[1] + far * 2);
        drawStage(stage, shaders, view, look, time, GetRenderWidth(), GetRenderHeight());
        overlay();
    }
    void overlay() const
    {
        const float h = float(GetScreenHeight()), size = std::max(15.0f, h * 0.024f), line = size * 1.36f, left = h * 0.022f;
        if (!help) return;
        std::vector<std::array<std::string, 2>> rows{{"W A S D", "fly"}, {"Hold mouse button", "look around"}, {"E / Q", "up / down"}, {"Shift / Ctrl", "fast / slow"},
            {"Mouse wheel", "flying speed"}, {"R / T", "start view / from above"},
            {"B", look.light == 1.0f ? "brightness (as in the game)" : TextFormat("brightness (%.1fx)", double(look.light))}, {"F", look.fog ? "fog (on)" : "fog (off)"},
            {"Page Up / Down", "another stage"}, {"X", "extract / convert"}, {"F11", "full screen"}, {"Esc", "back to the stages"}, {"H", "hide this"}};
        if (IsGamepadAvailable(0))
            rows.insert(rows.end(), {{"", ""}, {"Left / right stick", "fly / look"}, {"R1 / L1", "up / down"}, {"R2 / L2", "fast / slow"}, {"Circle or Start", "back to the stages"}});
        if (layouts.size() > 1) rows.insert(rows.begin() + 8, {"L", kLayouts[layout]});
        float first = 0, second = 0;
        for (const auto& r : rows) { first = std::max(first, wide(r[0], size)); second = std::max(second, wide(r[1], size)); }
        const float head = size * 1.5f, width = std::max(first + size + second, wide(library.stageName(current), head));
        DrawRectangleRec({left - 10, left - 10, width + 24, head * 1.35f + line * float(rows.size()) + 18}, kPanel);
        text(library.stageName(current), left, left, head, Color{255, 228, 160, 255});
        for (size_t i = 0; i < rows.size(); ++i) {
            const float y = left + head * 1.35f + line * float(i);
            text(rows[i][0], left, y, size, Color{255, 255, 255, 235}); text(rows[i][1], left + first + size, y, size, Color{205, 210, 218, 235});
        }
    }

    void frame()
    {
        const float dt = std::min(GetFrameTime(), 0.1f);
        time += dt;
        if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();
        BeginDrawing();
        ClearBackground(BLACK); // (the depth too: else the last frame's figure hides this one's)
        const Page before = page;
        const auto draw = [&] {
            switch (page) {
            case Start: startPage(); break;
            case Stages: stagesPage(); break;
            case List: listPage(); break;
            case Asset: assetPage(dt); break;
            case Flying: flying(dt); break;
            case Choose: choosePage(); break;
            }
        };
        draw();
        if (page != before) back(); // from one page to the other
        EndDrawing();
    }
};

View viewFrom(const std::string& numbers)
{
    float n[5]{};
    std::istringstream in(numbers);
    for (float& value : n) { std::string t; if (std::getline(in, t, ',')) value = float(std::atof(t.c_str())); }
    View v;
    v.eye = {n[0] / 100, -n[1] / 100, -n[2] / 100}; v.pitch = std::clamp(n[3], -1.5607f, 1.5607f); v.yaw = n[4];
    return v;
}
bool save(const std::string& file)
{
    rlDrawRenderBatchActive();
    Image image{rlReadScreenPixels(GetRenderWidth(), GetRenderHeight()), GetRenderWidth(), GetRenderHeight(), 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    const bool ok = ExportImage(image, file.c_str());
    UnloadImage(image);
    return ok;
}
#include "tests.inc"
} // namespace

int main(int argc, char** argv)
{
    const std::vector<std::string> args(argv + 1, argv + argc);
    const bool test = !args.empty() && args[0].rfind("--", 0) == 0;
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags((test ? FLAG_WINDOW_HIDDEN : FLAG_WINDOW_RESIZABLE) | (test ? 0 : FLAG_VSYNC_HINT) | FLAG_MSAA_4X_HINT);
    int width = 1280, height = 800;
    if (test) testSize(args, width, height);
    InitWindow(width, height, "Dynasty Warriors 3 - Asset Viewer");
    if (!IsWindowReady()) { if (!test) tell(L"The viewer cannot draw on this PC: it needs a graphics driver with OpenGL 3.3.\nInstalling the newest driver from the maker of the graphics card usually helps."); return 1; }
    SetExitKey(KEY_NULL);
    if (!test) {
        SetWindowMinSize(800, 500);
        const int monitor = GetCurrentMonitor(), w = GetMonitorWidth(monitor) * 3 / 4, h = GetMonitorHeight(monitor) * 3 / 4;
        if (w > 800 && h > 500) { SetWindowSize(w, h); SetWindowPosition((GetMonitorWidth(monitor) - w) / 2, (GetMonitorHeight(monitor) - h) / 2); }
    }
    int result = 0;
    {
        App app;
        app.start();
        if (test) result = runTest(app, args);
        else while (!WindowShouldClose() && !app.quit) app.frame();
        app.close();
    }
    CloseWindow();
    return result;
}
