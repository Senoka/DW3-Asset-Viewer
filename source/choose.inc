    // ---------------------------------------------------------------- choosing one's own copies of the games (inside App)
    bool mayAsk = true; // (no test opens a window that waits for somebody)
    std::string trouble;
    int pickedDisc = 0;
    std::vector<fs::path> discs = std::vector<fs::path>(2); // Xtreme Legends, Dynasty Warriors 3

    // Text in several lines, each in the middle. Returns where it ends.
    float paragraph(const std::string& t, float y, float size, float space, Color color) const
    {
        std::istringstream in(t);
        std::string line, word;
        const auto out = [&] { text(line, (float(GetScreenWidth()) - wide(line, size)) / 2, y, size, color); y += size * 1.35f; line.clear(); };
        while (in >> word) {
            if (!line.empty() && wide(line + " " + word, size) > space) out();
            line += (line.empty() ? "" : " ") + word;
        }
        if (!line.empty()) out();
        return y;
    }
    void bigButton(Rectangle r, const std::string& label, bool on, bool can = true) const
    {
        DrawRectangleRec({r.x - 3, r.y - 3, r.width + 6, r.height + 6}, on ? kLine : Color{60, 54, 48, 255});
        DrawRectangleRec(r, on ? Color{58, 46, 30, 255} : Color{30, 27, 26, 255});
        middle(label, r.x + r.width * 0.04f, r.y + r.height * 0.27f, r.width * 0.92f, r.height * 0.46f, !can ? Color{96, 90, 82, 255} : on ? Color{255, 236, 190, 255} : kPale);
    }
    // The small buttons on the first page.
    Rectangle cornerButton(int n, const std::string& label) const
    {
        const float h = float(GetScreenHeight()), size = h * 0.022f, w = wide(label, size) + size * 1.4f;
        return {n ? h * 0.02f : float(GetScreenWidth()) - w - h * 0.02f, h * 0.03f, w, size * 1.8f};
    }
    static constexpr const char *kMyCopy = "My copy of the game (F2)", *kExtract = "Extract (X)";
    bool cornerClicked(int n, const char* label) const { return over(cornerButton(n, label)) && IsMouseButtonReleased(MOUSE_BUTTON_LEFT); }
    void drawCorner(int n, const char* label) const
    {
        const Rectangle r = cornerButton(n, label);
        const bool on = over(r);
        DrawRectangleRec(r, on ? Color{58, 46, 30, 255} : Color{24, 21, 20, 255});
        DrawRectangleLinesEx(r, 1, on ? kLine : Color{110, 94, 66, 255});
        text(label, r.x + r.height * 0.39f, r.y + r.height * 0.22f, r.height / 1.8f, on ? kGold : kPale);
    }

    // Opens a disc: the one it was chosen for, or, when it is the other one, that. False, and why in `trouble`, when it is neither.
    bool useDisc(const fs::path& path, int meant)
    {
        const std::array<const Disc::Kind*, 2> kinds{&Disc::kXtreme, &Disc::kFirst};
        std::string first;
        for (int round = 0; round < 2; ++round) {
            const int which = round ? 1 - meant : meant;
            Disc test;
            std::string problem;
            if (!test.open(path, *kinds[size_t(which)], problem)) { if (!round) first = problem; continue; }
            test.close();
            leaveStage();
            closeFiles();
            Disc& to = which ? game.first : game.xtreme;
            game.forget();
            if (!to.open(path, *kinds[size_t(which)], problem)) { trouble = problem; openFiles(); return false; }
            discs[size_t(which)] = path;
            keepDiscs(discs);
            openFiles();
            trouble.clear();
            if (which == 1 && !game.xtreme.ready()) trouble = "That is Dynasty Warriors 3. The viewer also needs Xtreme Legends: nearly everything is on that disc.";
            pickedDisc = game.xtreme.ready() ? 2 : 0;
            return true;
        }
        trouble = first;
        return false;
    }
    bool droppedDisc()
    {
        if (!IsFileDropped()) return false;
        const FilePathList files = LoadDroppedFiles();
        std::vector<std::string> names;
        for (unsigned i = 0; i < files.count; ++i) names.push_back(files.paths[i]);
        UnloadDroppedFiles(files);
        for (const std::string& n : names) useDisc(fs::path(std::u8string(n.begin(), n.end())), 0);
        page = Choose;
        return !names.empty();
    }
    static std::string shownName(const fs::path& p) { const std::u8string n = p.filename().u8string(); return {n.begin(), n.end()}; }
    void choosePage()
    {
        const float w = float(GetScreenWidth()), h = float(GetScreenHeight()), size = h * 0.026f, less = h * 0.022f;
        const bool ready = game.xtreme.ready();
        back();
        title("Dynasty Warriors 3: Asset Viewer", "Every model, stage and picture of the game, to look at and to take out");
        float y = h * 0.155f;
        if (!trouble.empty()) y = paragraph(trouble, y, size, w * 0.8f, Color{255, 140, 120, 255});
        else y = paragraph(ready ? "The viewer reads these discs:" : "Nothing of the game is inside this program. Please choose your own copy of it:", y, size, w * 0.8f, kPale);
        const float bw = std::min(w * 0.62f, h * 0.9f), bh = h * 0.085f, left = (w - bw) / 2;
        const std::array<std::string, 2> names{"Dynasty Warriors 3: Xtreme Legends   (PlayStation 2, American, SLUS-20617)", "Dynasty Warriors 3   (PlayStation 2, American, SLUS-20277)"};
        const std::array<std::string, 2> notes{"Needed: nearly everything is on this disc, that of the first game too", "If you like: adds the title and menu pictures that only this disc has"};
        std::array<Rectangle, 3> buttons;
        y = std::max(y + size * 0.6f, h * 0.24f);
        for (size_t i = 0; i < 2; ++i) {
            const bool have = i ? game.first.ready() : ready;
            text(names[i], left, y, size, kGold); y += size * 1.35f;
            text(have ? "In use:  " + shownName(discs[i]) : notes[i], left, y, less, have ? Color{170, 220, 150, 255} : kDim); y += less * 1.75f;
            buttons[i] = {left, y, bw, bh};
            bigButton(buttons[i], have ? "Choose another copy" : "Choose your copy", pickedDisc == int(i));
            y += bh + size * 1.5f;
        }
        buttons[2] = {left, y, bw, bh};
        bigButton(buttons[2], "Show everything", pickedDisc == 2, ready);
        y += bh + size * 1.2f;
        y = paragraph("A disc image (.iso or .chd), or the disc in a drive: choose SYSTEM.CNF on it. Files can also be dropped onto this window.", y, less, w * 0.76f, kDim);
        paragraph("Your copies are only read, never changed, and nothing is sent anywhere.", y, less, w * 0.76f, kDim);
        if (droppedDisc()) return;
        if (leave()) { if (ready) { page = Start; trouble.clear(); } else quit = true; return; }
        if (pressed(KEY_DOWN, GAMEPAD_BUTTON_LEFT_FACE_DOWN)) pickedDisc = (pickedDisc + 1) % (ready ? 3 : 2);
        if (pressed(KEY_UP, GAMEPAD_BUTTON_LEFT_FACE_UP)) pickedDisc = (pickedDisc + (ready ? 2 : 1)) % (ready ? 3 : 2);
        int act = chosen() ? pickedDisc : -1;
        for (int i = 0; i < (ready ? 3 : 2); ++i) if (over(buttons[size_t(i)])) { if (mouseMoved()) pickedDisc = i; if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) act = i; }
        if (act == 2) { page = Start; trouble.clear(); return; }
        if (act >= 0 && mayAsk) if (const fs::path p = chooseDisc(GetWindowHandle(), act ? L"Choose your copy of Dynasty Warriors 3 (USA, PlayStation 2)" : L"Choose your copy of Dynasty Warriors 3: Xtreme Legends (USA, PlayStation 2)"); !p.empty()) useDisc(p, act);
    }
