// The viewer's tests, with a hidden window (see the top of viewer.cpp). Part of viewer.cpp.
// Tests, with a hidden window. The discs: those named in discs.txt in the folder DW3_VIEWER_KEEP.
// --shot <file> <stage 1..23, or 3/2 for its third version> <x,y,z,pitch,yaw in the game's units | start | top, several with /> [width height] [fog | help];
// --speed <stage>; --stages: reads every stage in every version; --page <file.png> <start | stages | choose | category | ?words>; --sheets <folder> [category];
// --asset <file.png> <number or name> [move] [frame] [yaw] [pitch] [zoom] [keys]; --try <folder>; --moves <folder> <groups> [yaw] [pitch] [from] [to];
// --extract <folder> <number, name or stage:1..23> <formats, as glb,fbx> [this | all | none] [move] [frame]: files as the X key makes them; --panel <file.png> <the same>;
// --everything <folder> <format> <category | stages | start> [moves] [stop]: as "Extract all" does it, or stopped with Esc after a second; --first <folder> <disc> [more discs, wrong ones too]
void testSize(const std::vector<std::string>& args, int& width, int& height)
{
    if (args[0] == "--shot" && args.size() >= 6) { width = std::atoi(args[4].c_str()); height = std::atoi(args[5].c_str()); }
}

int runTest(App& app, const std::vector<std::string>& args)
{
    const std::string& what = args[0];
    const auto arg = [&](size_t i, const char* other) { return args.size() > i ? args[i] : std::string(other); };
    int result = 0;
    app.mayAsk = false; // (no test opens a window that waits for somebody)
    if (what == "--shot" && args.size() >= 4) {
        app.look = {args.size() > 6 && args[6] == "fog", 1.0f, 45.0f};
        if (!app.fly(std::atoi(args[2].c_str()) - 1, args[2].find('/') == std::string::npos ? 0 : std::atoi(args[2].c_str() + args[2].find('/') + 1))) return 2;
        EndDrawing();
        std::istringstream views(args[3]);
        int n = 0;
        for (std::string one; !result && std::getline(views, one, '/');) { // several views: a/b/c -> file-0.png, file-1.png ...
            app.view = one == "start" ? startView(*app.stage.data) : one == "top" ? topView(*app.stage.data) : viewFrom(one);
            BeginDrawing(); ClearBackground(BLACK);
            drawStage(app.stage, app.shaders, app.view, app.look, 0.0, GetRenderWidth(), GetRenderHeight());
            if (args.back() == "help") app.overlay();
            if (!save(args[1] + "-" + std::to_string(n++) + ".png")) result = 3;
            EndDrawing();
        }
    } else if (what == "--speed" && args.size() >= 2) { // milliseconds a picture, at 1920 x 1080 and from above
        SetWindowSize(1920, 1080);
        const double loading = GetTime();
        if (!app.fly(std::atoi(args[1].c_str()) - 1)) return 2;
        EndDrawing();
        const double loaded = GetTime() - loading;
        double begin = 0;
        for (int i = 0; i < 330; ++i) {
            if (i == 30) begin = GetTime();
            app.view.yaw += 0.01f;
            BeginDrawing(); ClearBackground(BLACK);
            drawStage(app.stage, app.shaders, app.view, app.look, i / 60.0, GetRenderWidth(), GetRenderHeight());
            if (i % 30 == 29) { unsigned char* wait = rlReadScreenPixels(1, 1); RL_FREE(wait); } // (the card has really drawn them)
            EndDrawing();
        }
        std::printf("stage %s: loaded in %.2f s, %.2f ms a picture at %dx%d\n", args[1].c_str(), loaded, (GetTime() - begin) * 1000 / 300, GetRenderWidth(), GetRenderHeight());
    } else if (what == "--stages") {
        for (int i = 0; i < kStages; ++i) for (int k = 0; k < int(std::size(kLayouts)); ++k) {
            std::printf("%2d %-34s %d ", i + 1, app.library.stageName(i).c_str(), k);
            const double begin = GetTime();
            const auto d = app.makeStage(i, k);
            if (!d) { std::printf("NOT READ\n"); result = 1; continue; }
            std::printf("%.2f s, %zu corners, %zu batches, %zu pictures, sky %zu, %d things, %d left out, ground %.0f..%.0f, %.0f..%.0f, %.0f..%.0f\n", GetTime() - begin, d->corners.size(), d->batches.size(), d->pictures.size(), d->sky.size(), d->things, d->left,
                double(d->low[0]), double(d->high[0]), double(d->low[1]), double(d->high[1]), double(d->low[2]), double(d->high[2]));
        }
    } else if (what == "--page" && args.size() >= 3) {
        if (args[2] == "stages") app.page = App::Stages;
        else if (args[2] == "choose") app.page = App::Choose;
        else if (args[2] != "start") {
            if (args[2][0] == '?') { app.openList(-1); app.search = args[2].substr(1); app.refresh(); }
            else for (size_t i = 0; i < app.library.categories.size(); ++i) if (app.library.categories[i].key == args[2]) app.openList(int(i));
        }
        if (args[2] == "stages") app.fillStages(kStages, true);
        for (int i = 0; i < 80; ++i) app.frame();
        BeginDrawing();
        if (app.page == App::Start) app.startPage(); else if (app.page == App::Choose) app.choosePage(); else if (app.page == App::Stages) app.stagesPage(); else app.listPage();
        if (!save(args[1])) result = 3;
        EndDrawing();
    } else if (what == "--sheets" && args.size() >= 2) { // every small picture there is, with its number and name
        const double begin = GetTime();
        int made = 0;
        for (size_t c = 0; c < app.library.categories.size(); ++c) {
            if (args.size() > 2 && app.library.categories[c].key != args[2]) continue;
            app.openList(int(c));
            const int columns = 8, w = 200, h = 172, n = int(app.listed.size());
            for (int first = 0, part = 0; first < n; first += columns * 7, ++part) {
                const int many = std::min(n - first, columns * 7);
                Image sheet = GenImageColor(columns * w, (many + columns - 1) / columns * h, BLACK);
                for (int i = 0; i < many; ++i) {
                    const int k = app.listed[size_t(first + i)];
                    if (!app.small.count(k)) { app.makeSmall(k); ++made; }
                    Image one = LoadImageFromTexture(app.small[k]);
                    const float x = float(i % columns * w), y = float(i / columns * h);
                    ImageDraw(&sheet, one, {0, 0, float(one.width), float(one.height)}, {x + 2, y + 2, float(w - 4), float(h - 24)}, WHITE);
                    UnloadImage(one);
                    ImageDrawTextEx(&sheet, app.font, (std::to_string(i + first) + " " + app.library.things[size_t(k)].name).c_str(), {x + 3, y + float(h - 20)}, 15, 0, WHITE);
                }
                ExportImage(sheet, (args[1] + "/" + app.library.categories[c].key + "-" + std::to_string(part) + ".png").c_str());
                UnloadImage(sheet);
            }
            app.fill({}, true);
        }
        std::printf("%d small pictures in %.1f s\n", made, GetTime() - begin);
    } else if (what == "--asset" && args.size() >= 3) {
        app.openList(-1);
        int which = args[2].find_first_not_of("0123456789") == std::string::npos ? std::atoi(args[2].c_str()) : -1;
        for (size_t i = 0; which < 0 && i < app.library.things.size(); ++i) if (app.library.things[i].name == args[2]) which = int(i);
        if (which < 0 || size_t(which) >= app.library.things.size()) return 2;
        app.show(which);
        for (const char k : arg(8, "")) { // what the keys would do
            if (k == 'c') app.figure.setColour(app.figure.colour + 1);
            if (k == 'v') app.figure.setStyle(app.figure.style + 1);
            if (k == 'n') app.figure.armed = false;
            if (k == 'p') { app.showPictures = true; app.loadPlain(); }
            if (k == 'h') app.help = false;
            if (k == 'g') app.ground = false;
        }
        const std::string move = arg(3, "-");
        for (size_t i = 0; i < app.figure.moves.size(); ++i)
            if (move == app.figure.moves[i]->name || (move[0] == '#' && std::atoi(move.c_str() + 1) == int(i))) { app.setMove(int(i)); break; }
        app.playing = false;
        app.figure.frame = std::atof(arg(4, "0").c_str());
        if (!app.figure.moves.empty()) app.figure.pose(float(app.figure.frame));
        if (args.size() > 5 && args[5] != "-") app.orbit.yaw = float(std::atof(args[5].c_str()));
        if (args.size() > 6 && args[6] != "-") app.orbit.pitch = float(std::atof(args[6].c_str()));
        if (args.size() > 7) app.orbit.distance /= float(std::atof(args[7].c_str()));
        for (int i = 0; i < 2; ++i) {
            BeginDrawing(); app.assetPage(0);
            if (i && !save(args[1])) result = 3;
            EndDrawing();
        }
        std::printf("%d %s, %zu moves\n", which, app.library.things[size_t(which)].name.c_str(), app.figure.moves.size());
        for (size_t i = 0; args.back() == "list" && i < app.figure.moves.size(); ++i) std::printf("#%zu %02X %s (%s)\n", i, app.figure.moves[i]->number, app.figure.moves[i]->name.c_str(), kGroups[app.figure.moves[i]->group]);
    } else if (what == "--try" && args.size() >= 2) { // the real program with pretended keys and mouse; says where it is
        enum { KeyUp = 1, KeyDown = 2, ButtonUp = 5, ButtonDown = 6, MouseAt = 7, Wheel = 8 };
        const auto run = [&](int frames) { for (int i = 0; i < frames && !app.quit; ++i) app.frame(); };
        const auto event = [&](unsigned type, int a, int b = 0) { PlayAutomationEvent(AutomationEvent{0, type, {a, b, 0, 0}}); };
        const auto key = [&](int k, int frames = 2) { event(KeyDown, k); run(frames); event(KeyUp, k); run(8); };
        const auto click = [&](float x, float y) { event(MouseAt, int(x), int(y)); run(3); event(ButtonDown, MOUSE_BUTTON_LEFT); run(3); event(ButtonUp, MOUSE_BUTTON_LEFT); run(5); };
        const auto drag = [&](int button, int dx, int dy) {
            event(MouseAt, 500, 400); run(3); event(ButtonDown, button); run(2);
            for (int i = 1; i <= 20; ++i) { event(MouseAt, 500 + dx * i / 20, 400 + dy * i / 20); run(1); }
            event(ButtonUp, button); run(3);
        };
        const auto say = [&](const char* did) {
            static const char* pages[] = {"start page", "stages", "list", "asset", "flying", "choose"};
            std::printf("%-34s %-10s ", did, pages[app.page]);
            if (app.page == App::Flying) std::printf("stage %d  x %.1f  up %.1f  z %.1f  pitch %.2f  yaw %.2f", app.current + 1, double(app.view.eye.x), double(app.view.eye.y), double(app.view.eye.z), double(app.view.pitch), double(app.view.yaw));
            if (app.page == App::List) std::printf("category %d, %zu listed, picked %d, scroll %.0f, search \"%s\"", app.listCategory, app.listed.size(), app.pickedItem, double(app.scroll), app.search.c_str());
            if (app.page == App::Asset) std::printf("%s | move %s frame %.1f %s | colour %d/%d style %d %s | yaw %.2f pitch %.2f distance %.2f target %.2f %.2f", app.figure.info().name.c_str(),
                app.figure.move >= 0 ? app.figure.moves[size_t(app.figure.move)]->name.c_str() : "-", app.figure.frame, app.playing ? "" : "paused", app.figure.colour + 1, app.figure.colourCount(), app.figure.style,
                app.figure.armed ? "armed" : "unarmed", double(app.orbit.yaw), double(app.orbit.pitch), double(app.orbit.distance), double(app.orbit.target.x), double(app.orbit.target.y));
            std::printf("\n");
        };
        const auto shot = [&](const char* name) { if (!save(args[1] + "/" + name)) result = 3; };
        run(5); say("start page");
        key(KEY_ENTER); say("Enter: stages"); key(KEY_RIGHT); key(KEY_ENTER); say("right, Enter: Hu Lao");
        key(KEY_W, 60); say("W for a second"); drag(MOUSE_BUTTON_LEFT, 200, -100); say("mouse dragged right and up"); key(KEY_T); say("T"); key(KEY_FIVE); say("5"); key(KEY_ESCAPE); say("Esc");
        const Rectangle last = App::stageGrid().at(7);
        click(last.x + 40, last.y + 40); say("click on the last stage"); key(KEY_ESCAPE); key(KEY_ESCAPE); say("Esc, Esc");
        const Rectangle officers = app.startGrid().at(1);
        click(officers.x + 40, officers.y + 40); say("click on Officers"); run(30); shot("try-officers.png");
        const Rectangle third = App::listGrid().at(2);
        click(third.x + 40, third.y + 40); say("click on the third"); run(20); say("a moment later"); shot("try-asset.png");
        key(KEY_DOWN); key(KEY_DOWN); say("down, down"); key(KEY_SPACE); const double stood = app.figure.frame; run(10); say(app.figure.frame == stood ? "Space (stands still)" : "Space (DOES NOT STAND STILL)");
        key(KEY_SPACE); drag(MOUSE_BUTTON_LEFT, 200, 60); say("drag"); drag(MOUSE_BUTTON_RIGHT, 100, 50); say("right drag"); event(Wheel, 0, 3); run(3); say("wheel"); key(KEY_R); say("R");
        key(KEY_V); say("V"); key(KEY_V); key(KEY_P); run(3); shot("try-pictures.png"); key(KEY_ESCAPE); say("P, Esc"); key(KEY_RIGHT); say("right"); key(KEY_LEFT); key(KEY_LEFT); say("left, left");
        click(float(GetScreenWidth()) - 120, 300); say("click in the list of moves"); event(MouseAt, GetScreenWidth() - 120, 300); event(Wheel, 0, -5); run(20); shot("try-moves.png"); say("wheel over the list");
        key(KEY_ESCAPE); say("Esc"); key(KEY_ESCAPE); say("Esc");
        app.openList(2); run(5); key(KEY_ENTER); say("a soldier"); key(KEY_C); say("C"); key(KEY_V); say("V"); key(KEY_V); key(KEY_V); say("V, V"); key(KEY_V); say("V"); key(KEY_ESCAPE);
        app.openList(7); run(5); event(Wheel, 0, -10); run(40); say("walls, wheel"); key(KEY_END); run(40); say("End"); key(KEY_ENTER); say("Enter"); key(KEY_ESCAPE); run(5); say("Esc"); shot("try-walls.png"); key(KEY_ESCAPE);
        app.search = "tree"; app.listCategory = -1; app.refresh(); app.page = App::List; run(30); say("looking for a tree"); shot("try-search.png"); key(KEY_BACKSPACE); say("Backspace"); key(KEY_ESCAPE); say("Esc");
        app.openList(13); run(5); key(KEY_ENTER); say("a picture"); drag(MOUSE_BUTTON_LEFT, 50, 20); event(Wheel, 0, 2); run(3); say("drag, wheel"); shot("try-picture.png"); key(KEY_ESCAPE); key(KEY_ESCAPE); say("Esc, Esc");
        key(KEY_ESCAPE);
        std::printf("closed: %s\n", app.quit ? "yes" : "no");
        app.quit = false;
        // Every single thing opened once, with every move.
        app.openList(-1);
        size_t moves = 0, bad = 0;
        const double begin = GetTime();
        for (int i = 0; i < int(app.listed.size()); ++i) {
            app.show(i);
            if (app.page != App::Asset) { std::printf("NOT OPENED: %d\n", i); ++bad; continue; }
            for (size_t m = 0; m < app.figure.moves.size(); ++m) {
                app.figure.setMove(int(m)); ++moves;
                for (const float at : {0.0f, 0.5f, 1.0f}) {
                    app.figure.pose(float(moveFrames(app.figure.motion)) * at);
                    const Box b = app.figure.body.box;
                    if (!(b.max.y - b.min.y > 0.02f && b.max.y - b.min.y < 8 && std::fabs(b.max.x) < 60 && std::fabs(b.max.z) < 60)) { std::printf("odd shape: %s, %s at %.1f: %.2f high\n", app.figure.info().name.c_str(), app.figure.moves[m]->name.c_str(), double(at), double(b.max.y - b.min.y)); ++bad; }
                }
            }
        }
        std::printf("%zu things opened, %zu moves played, %zu odd, %.0f s\n", app.listed.size(), moves, bad, GetTime() - begin);
    } else if ((what == "--extract" || what == "--panel") && args.size() >= 3) {
        std::error_code none;
        if (args[2].rfind("stage:", 0) == 0) { if (!app.fly(std::atoi(args[2].c_str() + 6) - 1)) return 2; EndDrawing(); }
        else {
            app.openList(-1);
            int which = args[2].find_first_not_of("0123456789") == std::string::npos ? std::atoi(args[2].c_str()) : -1;
            for (size_t i = 0; which < 0 && i < app.library.things.size(); ++i) if (app.library.things[i].name == args[2]) which = int(i);
            if (which < 0 || size_t(which) >= app.library.things.size()) return 2;
            app.show(which);
            const std::string move = arg(5, "-");
            for (size_t i = 0; i < app.figure.moves.size(); ++i) if (move == app.figure.moves[i]->name || (move[0] == '#' && std::atoi(move.c_str() + 1) == int(i))) { app.setMove(int(i)); break; }
            app.figure.frame = std::atof(arg(6, "0").c_str()); app.playing = false;
            if (!app.figure.moves.empty()) app.figure.pose(float(app.figure.frame));
        }
        const std::string moves = arg(4, "this");
        app.takeMoves = moves == "all" ? take::Moves::All : moves == "none" ? take::Moves::None : take::Moves::This;
        app.outFolder = what == "--extract" ? fs::path(args[1]) : fs::temp_directory_path(none) / "dw3 viewer panel test";
        app.openExtract();
        std::istringstream list(arg(3, ""));
        for (std::string one; std::getline(list, one, ',');) for (const App::Format& f : app.formats()) if (one == f.key) {
            const double begin = GetTime();
            app.extract(f);
            const double gathered = GetTime() - begin;
            while (app.saving()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
            std::printf("%s: %s, %.2f MB, %.2f s (%.2f of it holding the window)\n", app.job->made.filename().string().c_str(), app.job->problem.empty() ? "saved" : app.job->problem.c_str(), double(app.job->bytes) / 1e6, GetTime() - begin, gathered);
            if (!app.job->problem.empty()) result = 4;
        }
        if (what == "--panel") for (int i = 0; i < 2; ++i) { BeginDrawing(); ClearBackground(BLACK); if (app.page == App::Flying) app.flying(0); else app.assetPage(0); if (i && !save(args[1])) result = 3; EndDrawing(); }
    } else if (what == "--moves" && args.size() >= 3) { // a sheet for every person: his moves of some groups (their numbers, as "45"), each at five moments
        const float yaw = float(std::atof(arg(3, "1.2").c_str())), pitch = float(std::atof(arg(4, "0.12").c_str()));
        const int from = std::atoi(arg(5, "0").c_str()), to = std::atoi(arg(6, "9999").c_str()), w = 200, h = 160;
        RenderTexture2D cell = LoadRenderTexture(w * 2, h * 2);
        app.openList(-1);
        for (int i = from; i < std::min(to, int(app.listed.size())); ++i) {
            if (app.library.things[size_t(i)].styles.empty()) continue;
            Figure& f = app.figure;
            if (!f.open(app.library, i)) continue;
            std::vector<int> wanted;
            for (size_t m = 0; m < f.moves.size(); ++m) if (f.moves[m]->group < 10 && args[2].find(char('0' + f.moves[m]->group)) != std::string::npos) wanted.push_back(int(m));
            if (wanted.empty()) continue;
            Image sheet = GenImageColor(w * 10, (int(wanted.size()) + 1) / 2 * h, BLACK);
            for (size_t n = 0; n < wanted.size(); ++n) for (int k = 0; k < 5; ++k) {
                f.setMove(wanted[n]);
                f.pose(float(moveFrames(f.motion) - 1) * float(k) / 4);
                Orbit o; o.yaw = yaw; o.pitch = pitch; o.distance = f.rides() ? 7.5f : 5.2f; o.target = {f.root.x, f.rides() ? 1.4f : 1.0f, f.root.z};
                BeginTextureMode(cell); ClearBackground(Color{52, 48, 46, 255});
                app.drawFigure(f, o, float(w) / h, 0, 1.3f, 0, true, 0);
                EndTextureMode();
                Image one = LoadImageFromTexture(cell.texture);
                ImageFlipVertical(&one);
                const float x = float(int(n % 2) * 5 * w + k * w), y = float(int(n / 2) * h);
                ImageDraw(&sheet, one, {0, 0, float(one.width), float(one.height)}, {x + 1, y + 1, float(w - 2), float(h - 2)}, WHITE);
                UnloadImage(one);
                if (!k) ImageDrawTextEx(&sheet, app.font, f.moves[size_t(wanted[n])]->name.c_str(), {x + 4, y + 2}, 17, 0, WHITE);
            }
            ExportImage(sheet, (args[1] + "/" + std::to_string(i) + ".png").c_str());
            UnloadImage(sheet);
        }
        UnloadRenderTexture(cell);
    } else if (what == "--bones" && args.size() >= 2) { // where every person's bones are in every move, to be compared with another reader
        std::ofstream out(args[1]);
        app.openList(-1);
        for (int i = 0; i < int(app.listed.size()); ++i) {
            if (app.library.things[size_t(i)].styles.empty()) continue;
            Figure& f = app.figure;
            f.open(app.library, i);
            for (size_t m = 0; m < f.moves.size(); ++m) {
                f.setMove(int(m));
                for (const float part : {0.0f, 0.37f, 0.93f}) {
                    const float at = float(int(float(moveFrames(f.motion)) * part)) + (part > 0.5f ? 0.5f : 0.0f);
                    f.pose(at);
                    out << i << '|' << f.info().name << '|' << int(f.moves[m]->number) << '|' << int(f.moves[m]->group) << '|' << f.moves[m]->mount << '|' << at;
                    for (const size_t b : {size_t(0), size_t(5), size_t(15), size_t(33), f.at.size() - 1}) out << '|' << f.at[b].m[3][0] << ' ' << f.at[b].m[3][1] << ' ' << f.at[b].m[3][2] << ' ' << f.at[b].m[0][0] << ' ' << f.at[b].m[1][2];
                    out << '\n';
                }
            }
        }
    } else if (what == "--everything" && args.size() >= 4) {
        app.takeMoves = arg(4, "this") == "all" ? take::Moves::All : arg(4, "this") == "none" ? take::Moves::None : take::Moves::This;
        app.outFolder = fs::path(args[1]);
        if (args[3] == "stages") app.page = App::Stages; else if (args[3] == "start") app.page = App::Start;
        else if (args[3][0] == '?') { app.openList(-1); app.search = args[3].substr(1); app.refresh(); }
        else for (size_t i = 0; i < app.library.categories.size(); ++i) if (app.library.categories[i].key == args[3]) app.openList(int(i));
        app.openExtract();
        for (const App::Format& f : app.formats()) if (args[2] == f.key) { app.extract(f); break; }
        const double begin = GetTime();
        if (args.back() == "stop") { // the real page, and Esc after a second
            while (app.saving() && GetTime() - begin < 1) app.frame();
            if (!save(args[1] + "/running.png")) result = 3;
            PlayAutomationEvent(AutomationEvent{0, 2, {KEY_ESCAPE, 0, 0, 0}}); app.frame(); PlayAutomationEvent(AutomationEvent{0, 1, {KEY_ESCAPE, 0, 0, 0}});
            while (app.saving() && GetTime() - begin < 20) app.frame();
            app.frame(); if (!save(args[1] + "/stopped.png")) result = 3;
        }
        while (app.saving()) { app.goOn(); std::this_thread::sleep_for(std::chrono::microseconds(300)); if (app.job && app.job->done && !app.job->problem.empty()) std::printf("%s: %s\n", app.job->name.c_str(), app.job->problem.c_str()); }
        std::printf("%s  (%.1f s)\n", app.ended.c_str(), GetTime() - begin);
    } else if (what == "--first" && args.size() >= 3) { // the first start, with an empty folder in DW3_VIEWER_KEEP
        const auto run = [&](int frames) { for (int i = 0; i < frames && !app.quit; ++i) app.frame(); };
        const auto shot = [&](const char* name) { if (!save(args[1] + "/" + name)) result = 3; };
        const auto say = [&](const std::string& did) { std::printf("%-44s page %d, library %s, discs %d %d, quit %d  %s\n", did.c_str(), int(app.page), app.haveLibrary ? "open" : "none", app.game.xtreme.ready(), app.game.first.ready(), app.quit, app.trouble.c_str()); };
        run(5); say("first start"); shot("first-1.png");
        for (size_t i = 2; i < args.size(); ++i) { app.page = App::Choose; app.useDisc(fs::path(args[i]), 0); run(5); say(fs::path(args[i]).filename().string()); shot(("first-" + std::to_string(i) + ".png").c_str()); }
        if (app.haveLibrary) { app.page = App::Start; run(60); say("start page"); shot("first-start.png"); }
    } else result = 64;
    return result;
}
