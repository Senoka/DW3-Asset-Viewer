    // ---------------------------------------------------------------- extracting what is shown, or everything on a page (inside App)
    struct Format {
        const char *key, *name, *about;
        bool model, stage, picture;
        int moves;    // 0: as it stands now; 1: with bones and one move; 2: with bones and any number of moves
        bool folder;  // several files: they get a folder of their own
        bool blends;  // can say for every corner how solid it is
    };
    static const std::vector<Format>& allFormats()
    {
        static const std::vector<Format> all{
            {"png", "PNG", "Only the pictures. Keeps what is see-through; opens everywhere", false, false, true, 0, true, false},
            {"tga", "TGA", "Only the pictures, for older game tools", false, false, true, 0, true, false},
            {"dds", "DDS", "Only the pictures, for game and texture mods", false, false, true, 0, true, false},
            {"tif", "TIFF", "Only the pictures, for printing and photo programs", false, false, true, 0, true, false},
            {"bmp", "BMP", "Only the pictures, for very old programs. Nothing see-through", false, false, true, 0, true, false},
            {"jpg", "JPG", "Only the pictures, small, for sharing. Nothing see-through", false, false, true, 0, true, false},
            {"tm2", "TM2", "The picture as it is on the disc, for PlayStation 2 tools", false, false, true, 0, false, false},
            {"glb", "GLB", "Blender, Godot, Unreal, web pages. Everything in one file", true, true, true, 2, false, true},
            {"gltf", "GLTF", "The same with its pictures beside it, to change them", true, true, false, 2, true, true},
            {"fbx", "FBX", "Unity, Unreal, Maya, 3ds Max, Roblox and most game tools", true, true, true, 2, false, true},
            {"blend", "BLEND", "Blender's own file, for version 2.93 and newer", true, true, true, 2, false, true},
            {"dae", "DAE", "Older programs, and sites that collect game models", true, true, false, 1, true, false},
            {"usdz", "USDZ", "iPhone, iPad and Mac; film programs", true, true, false, 1, false, false},
            {"smd", "SMD", "Garry's Mod, Source Filmmaker, Half-Life", true, false, false, 2, true, false},
            {"obj", "OBJ", "Opens almost everywhere. Standing still, as shown now", true, true, true, 0, true, false},
            {"ply", "PLY", "MeshLab and scanning programs. Colours in its corners", true, true, false, 0, false, false},
            {"stl", "STL", "3D printers. The shape only, as shown now", true, true, false, 0, false, false},
            {"3mf", "3MF", "Newer 3D printers. The shape with its pictures", true, true, false, 0, false, false},
            {"dxf", "DXF", "Drawing programs such as AutoCAD. The shape only", true, true, false, 0, false, false},
            {"png", "PNG", "Only the pictures. Keeps what is see-through; opens everywhere", true, true, false, 0, true, false},
            {"tga", "TGA", "Only the pictures, for older game tools", true, true, false, 0, true, false}};
        return all;
    }
    static bool onlyPictures(const std::string& key) { return key == "png" || key == "tga" || key == "dds" || key == "bmp" || key == "jpg" || key == "tif" || key == "tm2"; }
    struct Job {
        std::string format, name, problem, raw; // raw: a file of the game as it is
        take::Scene scene;
        std::vector<take::Picture> pictures;
        const Game* game = nullptr;
        int stage = -1, layout = 0;         // a stage to be put together first
        std::shared_ptr<StageData> shown;   // or one that is there already
        fs::path folder, made;
        bool several = false, blends = false;
        uintmax_t bytes = 0;
        std::atomic<bool> stop{false}, done{false};
    };
    struct Item { int thing = -1, stage = -1; fs::path folder; };
    struct Run { std::vector<Item> items; size_t next = 0; int saved = 0, failed = 0; double bytes = 0; Format format{}; fs::path folder; bool stopped = false; }; // everything on a page
    bool extracting = false;
    int pickedFormat = 0;
    take::Moves takeMoves = take::Moves::This;
    fs::path outFolder;
    std::unique_ptr<Job> job;
    std::thread jobThread;
    std::unique_ptr<Run> run;
    Figure helper; // for things that are not on the screen

    enum What { OneModel, OnePicture, OneStage, ManyThings };
    What subject() const { return page == Flying ? OneStage : page == Asset ? (figure.info().flat() ? OnePicture : OneModel) : ManyThings; }
    bool manyPeople() const { return page == List && std::any_of(listed.begin(), listed.end(), [&](int k) { return !library.things[size_t(k)].styles.empty(); }); }
    bool allFlat() const { return page == List && std::all_of(listed.begin(), listed.end(), [&](int k) { return library.things[size_t(k)].flat(); }); }
    std::vector<Format> formats() const
    {
        std::vector<Format> out;
        const What w = subject();
        const bool pictures = w == OnePicture || (w == ManyThings && allFlat());
        for (const Format& f : allFormats()) {
            if (pictures ? !f.picture : w == OneStage || page == Stages ? !f.stage : !f.model) continue;
            if (std::string(f.key) == "tm2" && w == OnePicture && rawPicture(figure.info()).empty()) continue;
            out.push_back(f);
        }
        return out;
    }
    bool saving() const { return (job && !job->done) || run; }
    void finish() { if (jobThread.joinable()) jobThread.join(); }
    void openExtract() { extracting = true; pickedFormat = 0; if (!saving()) { finish(); job.reset(); ended.clear(); } if (outFolder.empty()) outFolder = extractFolder(); }
    void endExtract() { if (job) job->stop = true; finish(); job.reset(); run.reset(); helper.close(); extracting = false; }
    std::string ended; // what a finished run has to say

    // The bytes of a picture's own file on the disc.
    std::string rawPicture(const Thing& t) const
    {
        try {
            const ModelInfo& m = library.models[size_t(t.model)];
            const std::vector<uint32_t>& all = const_cast<Library&>(library).picturesIn(m.a);
            const File f = game.file(m.a);
            const Data d(*f);
            const size_t at = all.at(size_t(m.b));
            if (d.u32(at) != kTim2) return {};
            const size_t end = std::min(tim2(d, at).end, d.n);
            std::string out(reinterpret_cast<const char*>(d.span(at, end - at)), end - at);
            out[6] = 1; out[7] = 0; // (one picture)
            return out;
        } catch (const std::exception&) { return {}; }
    }
    // Gathers a thing; the file itself is written beside, so that the window goes on.
    void gather(Job& j, Figure& f, const Format& format)
    {
        const Thing& t = f.info();
        j.name = take::fileName(t.name);
        if (std::string(format.key) == "tm2") { j.raw = rawPicture(t); if (j.raw.empty()) j.problem = "This picture has no file of that kind."; return; }
        if (onlyPictures(format.key)) {
            j.pictures = take::pictures(f);
            j.several &= j.pictures.size() > 1;
            if (t.flat() && f.colour > 0) j.name += " (colours " + std::to_string(f.colour + 1) + ")";
            return;
        }
        const take::Moves m = format.moves == 1 && takeMoves == take::Moves::All ? take::Moves::This : takeMoves;
        const bool any = f.move >= 0;
        if (format.moves && any && m == take::Moves::All) j.name += " - all moves";
        else if (any && (!format.moves || m == take::Moves::This)) j.name += " - " + take::fileName(take::moveNames(f, kGroups)[size_t(f.move)]);
        j.scene = format.moves ? take::rigged(f, m, kGroups, std::string(format.key) != "smd") : take::posed(f);
    }
    void begin(const Format& f, const fs::path& folder)
    {
        finish();
        job = std::make_unique<Job>();
        job->format = f.key; job->folder = folder; job->several = f.folder; job->blends = f.blends; job->game = &game;
    }
    void send()
    {
        jobThread = std::thread([j = job.get()] {
            try { if (j->problem.empty()) write(*j); }
            catch (const std::bad_alloc&) { j->problem = "There is not enough free memory."; }
            catch (const Fault& e) { j->problem = e.what(); }
            catch (const std::exception&) { j->problem = "The files could not be written."; }
            j->done = true;
        });
    }
    void extract(const Format& f)
    {
        if (saving()) return;
        if (outFolder.empty()) outFolder = extractFolder();
        ended.clear();
        if (subject() == ManyThings) { beginRun(f); return; }
        begin(f, outFolder);
        if (subject() == OneStage) { job->name = library.stageName(current) + (layout ? std::string(" (") + take::fileName(kLayouts[layout]) + ")" : ""); job->shown = stage.data; }
        else gather(*job, figure, f);
        send();
    }
    // Everything on a page: a list, all stages, or (on the first page) the whole game, each category in its own folder.
    void beginRun(const Format& f)
    {
        run = std::make_unique<Run>();
        run->format = f;
        const std::string upper = std::string(" ") + f.name;
        const auto category = [&](int c) { return take::named(take::fileName(library.categories[size_t(c)].name)); };
        std::string name;
        if (page == Stages) { name = "Stages"; for (int i = 0; i < kStages; ++i) run->items.push_back({-1, i, {}}); }
        else if (page == List) {
            name = listCategory >= 0 ? library.categories[size_t(listCategory)].name : search.empty() ? "Everything" : "Search " + search;
            for (const int k : listed) run->items.push_back({k, -1, {}});
        } else {
            name = "Dynasty Warriors 3";
            if (f.stage) for (int i = 0; i < kStages; ++i) run->items.push_back({-1, i, "Stages"});
            for (int c = 0; c < int(library.categories.size()); ++c) for (size_t i = 0; i < library.things.size(); ++i) if (library.things[i].category == c) run->items.push_back({int(i), -1, category(c)});
        }
        std::error_code none;
        for (int i = 1; i < 10000; ++i) { run->folder = outFolder / take::named(take::fileName(name + upper + (i > 1 ? " " + std::to_string(i) : ""))); if (!fs::exists(run->folder, none)) break; }
    }
    void goOn()
    {
        if (!run || (job && !job->done)) return;
        if (job) { finish(); if (job->problem.empty()) { ++run->saved; run->bytes += double(job->bytes); } else ++run->failed; job.reset(); }
        if (run->stopped || run->next >= run->items.size()) {
            helper.close();
            ended = std::string(run->stopped ? "Stopped: " : "Saved: ") + std::to_string(run->saved) + (run->saved == 1 ? " thing" : " things") + (run->failed ? ", " + std::to_string(run->failed) + " could not be saved" : "") + TextFormat(" (%.0f MB) in ", run->bytes / 1e6) + shownFolder(run->folder);
            lastFolder = run->folder;
            run.reset();
            return;
        }
        const Item& i = run->items[run->next++];
        begin(run->format, i.folder.empty() ? run->folder : run->folder / i.folder);
        if (i.stage >= 0) { job->name = library.stageName(i.stage); job->stage = i.stage; }
        else if (!helper.open(library, i.thing)) job->problem = "This one could not be opened.";
        else {
            const Thing& t = helper.info();
            helper.pose(0);
            Format f = run->format;
            const std::string key = f.key;
            if (t.flat() && !onlyPictures(key)) { f.moves = 0; }
            gather(*job, helper, f);
        }
        send();
    }
    fs::path lastFolder;
    static void write(Job& j)
    {
        std::error_code none;
        const bool pictures = onlyPictures(j.format);
        if (j.stage >= 0) j.shown = std::make_shared<StageData>(StageMaker(*j.game, j.stage, j.layout).build());
        if (j.shown) { if (pictures) j.pictures = take::pictures(*j.shown); else take::stage(*j.shown, j.name, j.scene, j.blends); }
        fs::create_directories(j.folder, none);
        // Nothing is ever written over: the second one gets a number.
        const std::string upper = [&] { std::string s = j.format; for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c))); return s; }();
        for (int i = 1; i < 100000; ++i) {
            const std::string number = i > 1 ? " " + std::to_string(i) : "";
            j.made = j.folder / take::named(j.several ? j.name + " " + upper + number : j.name + number + "." + j.format);
            if (!fs::exists(j.made, none)) break;
        }
        if (j.several && !fs::create_directory(j.made, none)) { j.problem = "The folder could not be made."; return; }
        const std::string name = take::plain(j.name);
        bool ok = false;
        if (j.format == "tm2") ok = take::put(j.made, j.raw);
        else if (pictures) {
            ok = !j.pictures.empty();
            for (const take::Picture& p : j.pictures) ok &= !p.dots.empty() && take::put(j.several ? j.made / take::named(name + "_" + take::plain("p" + p.name).substr(1) + "." + j.format) : j.made, take::picture(p, j.format));
        } else if (j.format == "glb") ok = take::put(j.made, take::Glb().write(j.scene));
        else if (j.format == "gltf") ok = take::Glb().write(j.scene, j.made, name);
        else if (j.format == "fbx") ok = take::put(j.made, take::Fbx().write(j.scene));
        else if (j.format == "usdz") ok = take::put(j.made, take::usdz(j.scene));
        else if (j.format == "stl") ok = take::put(j.made, take::stl(j.scene));
        else if (j.format == "3mf") ok = take::put(j.made, take::threeMf(j.scene));
        else if (j.format == "dxf") ok = take::put(j.made, take::dxf(j.scene));
        else if (j.format == "ply") ok = take::put(j.made, take::ply(j.scene));
        else if (j.format == "obj") ok = take::obj(j.scene, j.made, name);
        else if (j.format == "dae") ok = take::dae(j.scene, j.made, name);
        else if (j.format == "smd") ok = take::smd(j.scene, j.made, name);
        else if (j.format == "blend") ok = take::put(j.made, take::blend(j.scene));
        if (!ok) {
            if (j.problem.empty()) j.problem = "The file could not be written. Is there room, and may this folder be written to?";
            if (!j.several) fs::remove(j.made, none); // (nothing half written stays)
            return;
        }
        if (!j.several) j.bytes = fs::file_size(j.made, none);
        else for (const auto& e : fs::recursive_directory_iterator(j.made, none)) if (e.is_regular_file(none)) j.bytes += e.file_size(none);
    }

    std::string extractName() const
    {
        switch (subject()) {
        case OneStage: return library.stageName(current);
        case ManyThings: return page == Stages ? "all stages" : page == Start ? "everything" : (listCategory >= 0 ? library.categories[size_t(listCategory)].name : search.empty() ? "everything" : "\"" + search + "\"") + " (" + std::to_string(listed.size()) + ")";
        default: return figure.info().name;
        }
    }
    // The panel over the page. The thing behind it stands still: that is what will be saved.
    void extractPanel()
    {
        goOn();
        const std::vector<Format> all = formats();
        const float w = float(GetScreenWidth()), h = float(GetScreenHeight()), pw = std::min(w * 0.94f, h * 1.30f), edge = h * 0.024f;
        const bool person = subject() == OneModel ? figure.moves.size() > 1 : manyPeople() || page == Start;
        const float row = std::min(h * 0.047f, (h * 0.96f - edge * 2 - h * 0.095f - (person ? h * 0.058f : 0.0f) - h * 0.118f) / float(all.size())), size = std::min(h * 0.0245f, row * 0.62f), less = h * 0.0235f;
        const float ph = edge * 2 + h * 0.095f + row * float(all.size()) + (person ? h * 0.058f : 0.0f) + h * 0.118f;
        const Rectangle box{(w - pw) / 2, (h - ph) / 2, pw, ph};
        DrawRectangleRec({0, 0, w, h}, Color{0, 0, 0, 110});
        DrawRectangleRec({box.x - 2, box.y - 2, pw + 4, ph + 4}, Color{120, 98, 58, 255});
        DrawRectangleRec(box, Color{24, 21, 20, 250});
        const float left = box.x + edge, wideAll = pw - edge * 2;
        float y = box.y + edge * 0.8f;
        middle("Extract: " + extractName(), left, y, wideAll, h * 0.040f, kGold);
        middle(subject() == ManyThings ? "Choose what kind of files all of these should become" : "Choose what kind of file it should become", left, y + h * 0.048f, wideAll, less * 0.94f, kDim);
        y += h * 0.084f;
        const auto button = [&](const std::string& label, float& x, bool on) { // a small button; true when clicked
            const Rectangle r{x, y, wide(label, less) + less * 1.1f, less * 1.65f};
            const bool hot = over(r);
            DrawRectangleRec(r, on ? Color{104, 80, 40, 255} : hot ? Color{70, 64, 56, 255} : Color{42, 38, 35, 255});
            text(label, r.x + less * 0.55f, r.y + less * 0.32f, less, on || hot ? Color{255, 240, 205, 255} : kPale);
            x += r.width + less * 0.4f;
            return hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
        };
        int act = -1;
        pickedFormat = std::clamp(pickedFormat, 0, int(all.size()) - 1);
        walk(pickedFormat, int(all.size()), 1);
        for (size_t i = 0; i < all.size(); ++i) {
            const Rectangle r{left, y + float(i) * row, wideAll, row - 3};
            if (over(r)) { if (mouseMoved()) pickedFormat = int(i); if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) act = int(i); }
            const bool on = int(i) == pickedFormat;
            DrawRectangleRec(r, on ? Color{88, 68, 36, 255} : Color{34, 31, 29, 255});
            text(all[i].name, r.x + size * 0.6f, r.y + (r.height - size) / 2, size, on ? Color{255, 240, 205, 255} : kGold);
            const float from = r.x + size * 4.4f, room = r.x + r.width - from - size * 0.5f;
            std::string about = all[i].about;
            if (all[i].moves == 1 && person) about += ". One move";
            const float s = std::min(size, size * room / std::max(1.0f, wide(about, size)));
            text(about, from, r.y + (r.height - s) / 2, s, on ? Color{235, 230, 220, 255} : kPale);
        }
        y += row * float(all.size()) + h * 0.010f;
        if (chosen()) act = pickedFormat;
        if (person) {
            float x = left;
            text("Moves:", x, y + less * 0.32f, less, kDim); x += wide("Moves:", less) + less * 0.7f;
            const bool many = subject() == ManyThings;
            if (button(many ? "standing" : "this one", x, takeMoves == take::Moves::This)) takeMoves = take::Moves::This;
            if (button(many ? "all" : "all " + std::to_string(figure.moves.size()), x, takeMoves == take::Moves::All)) takeMoves = take::Moves::All;
            if (button("none (arms out)", x, takeMoves == take::Moves::None)) takeMoves = take::Moves::None;
            if (IsKeyPressed(KEY_M)) takeMoves = takeMoves == take::Moves::This ? take::Moves::All : takeMoves == take::Moves::All ? take::Moves::None : take::Moves::This;
            text("(M)", x + less * 0.2f, y + less * 0.32f, less, kDim);
            y += h * 0.058f;
        }
        {
            float x = left;
            if (button("Another folder (F)", x, false) || IsKeyPressed(KEY_F)) if (mayAsk && !saving()) if (const fs::path p = chooseFolder(GetWindowHandle(), outFolder); !p.empty()) outFolder = p;
            if (button("Open the folder (O)", x, false) || IsKeyPressed(KEY_O)) {
                std::error_code none;
                if (mayAsk) { fs::create_directories(outFolder, none); showInExplorer(!ended.empty() ? lastFolder : job && job->done && job->problem.empty() ? job->made : outFolder); }
            }
            if (button(run ? "Stop (Esc)" : "Close (Esc)", x, false)) act = -2;
            y += h * 0.050f;
        }
        std::string line = "Files go to: " + shownFolder(outFolder);
        Color color = kDim;
        if (run) {
            const Item& i = run->items[std::min(run->next ? run->next - 1 : 0, run->items.size() - 1)];
            line = "Saving " + std::to_string(run->next) + " of " + std::to_string(run->items.size()) + ":  " + (i.stage >= 0 ? library.stageName(i.stage) : library.things[size_t(i.thing)].name);
            color = kGold;
            DrawRectangleRec({left, y + less * 1.25f, wideAll, 4}, Color{50, 44, 38, 255});
            DrawRectangleRec({left, y + less * 1.25f, wideAll * float(run->next) / float(run->items.size()), 4}, kLine);
        }
        else if (saving()) { line = "Saving" + std::string(size_t(std::fmod(time * 2.5, 4.0)), '.'); color = kGold; }
        else if (!ended.empty()) { line = ended; color = Color{170, 220, 150, 255}; }
        else if (job && !job->problem.empty()) { line = job->problem; color = Color{255, 140, 120, 255}; }
        else if (job) {
            const double mb = double(job->bytes) / 1e6;
            line = "Saved in " + shownFolder(outFolder) + ":  " + shownName(job->made) + "  (" + (mb < 0.1 ? TextFormat("%.0f KB", std::max(1.0, mb * 1000)) : TextFormat("%.1f MB", mb)) + ")";
            color = Color{170, 220, 150, 255};
        }
        const float s = std::max(less * 0.55f, std::min(less, less * wideAll / std::max(1.0f, wide(line, less))));
        text(line, left, y, s, color);
        if (leave() || IsKeyPressed(KEY_BACKSPACE) || (IsKeyPressed(KEY_X) && !run) || act == -2) { if (run) { run->stopped = true; if (job) job->stop = true; } else extracting = false; return; }
        if (act >= 0) extract(all[size_t(act)]);
    }
