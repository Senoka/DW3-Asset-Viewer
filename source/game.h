// The person's own copy of the game: its disc image (.iso or .chd) or the disc in a drive. Read only, piece by piece as things are looked at; nothing is
// copied. Where things are is asked of the game's own program on the disc, so no table of the game has to be in here, only the places of its tables.
#pragma once
#include "formats.h"
#include "ps2/image.hpp"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <list>
#include <mutex>
#include <unordered_map>

namespace fs = std::filesystem;
using File = std::shared_ptr<const Bytes>;

// One disc: only its program and its big archive are of interest.
class Disc {
public:
    struct Kind { const char *program, *archive, *name, *number; uint32_t table, files, before; }; // table: of the archive's files, in memory; before: the program's bytes ahead of its memory
    static constexpr Kind kXtreme{"SLUS_206.17", "LINKDAT2.BNS", "Dynasty Warriors 3: Xtreme Legends", "SLUS-20617", 0x290CF0, 3015, 0x800};
    static constexpr Kind kFirst{"SLUS_202.77", "LINKDATA.BNS", "Dynasty Warriors 3", "SLUS-20277", 0x2FF850, 2123, 0x80};

    // False, and why in `problem`, when it cannot be used.
    bool open(const fs::path& path, const Kind& k, std::string& problem)
    {
        close();
        kind = &k;
        std::error_code none;
        const std::string wrong = std::string("This is not ") + k.name + " (PlayStation 2, American version, " + k.number + ").", cut = "This copy is cut off or damaged: a part of the disc is missing.";
        uint64_t size = 0;
        fs::path folder = fs::is_directory(path, none) ? path : fs::path{};
        std::string file = path.filename().string();
        for (char& c : file) c = char(std::toupper(static_cast<unsigned char>(c)));
        if (file == "SYSTEM.CNF" || file == k.program || file == k.archive) folder = path.parent_path();
        if (!folder.empty()) { // a disc in a drive, or its files in a folder
            size = fs::file_size(folder / k.program, none);
            if (none) { problem = wrong; return false; }
            archive.open(folder / k.archive, std::ios::binary);
            program = std::make_shared<Bytes>(size_t(size));
            std::ifstream in(folder / k.program, std::ios::binary);
            in.read(reinterpret_cast<char*>(program->data()), std::streamsize(program->size()));
            if (!in || !archive) { problem = "The disc cannot be read."; close(); return false; }
        } else {
            image = ps2::Image::open(path, problem);
            if (!image) return false;
            uint64_t at[2]{}, bytes[2]{};
            try { search(at, bytes); } catch (const Fault&) { problem = wrong; close(); return false; }
            if (!bytes[0] || !bytes[1]) { problem = at[0] == 1 ? "This is not a disc image. Pick the .iso or .chd file of your copy." : wrong; close(); return false; }
            program = std::make_shared<Bytes>(size_t(bytes[0]));
            start = at[1];
            if (at[1] + bytes[1] > image->size()) { problem = cut; close(); return false; }
            if (image->read(at[0], program->data(), program->size()) != program->size()) { problem = cut; close(); return false; }
        }
        try {
            if (Data(*program).u32(0) != 0x464C457F || file2(0).empty()) throw Fault("");
        } catch (const Fault&) { problem = wrong; close(); return false; }
        return true;
    }
    void close() { image.reset(); archive = {}; program.reset(); start = 0; }
    bool ready() const { return program != nullptr; }
    // A piece of the program, by its place in the game's memory.
    Data memory(uint32_t address, size_t bytes) const { return Data(*program).part(size_t(address) - 0x100000 + kind->before, bytes); }
    uint32_t word(uint32_t address) const { return memory(address, 4).u32(0); }
    std::string text(uint32_t address) const
    {
        std::string s;
        if (address < 0x100000 || address >= 0x2000000) return s;
        for (uint32_t i = 0; i < 200; ++i) { const char c = char(memory(address + i, 1).u8(0)); if (!c) break; s += c; }
        return s;
    }
    uint32_t files() const { return kind->files; }
    Bytes file2(uint32_t number) const
    {
        if (number >= kind->files) throw Fault("A file of the game is missing.");
        const Data row = memory(kind->table + 16 * number, 16);
        const uint64_t at = uint64_t(row.u32(0)) * 2048;
        Bytes b(row.u32(8));
        if (b.size() > (64u << 20)) throw Fault("A file of the game is too large.");
        std::lock_guard<std::mutex> lock(mutex);
        bool ok = true;
        if (image) ok = image->read(start + at, b.data(), b.size()) == b.size();
        else { archive.clear(); archive.seekg(std::streamoff(at)); archive.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size())); ok = bool(archive); }
        if (!ok) throw Fault("The disc cannot be read here.");
        return b;
    }

private:
    const Kind* kind = &kXtreme;
    std::unique_ptr<ps2::Image> image;
    mutable std::ifstream archive;
    std::shared_ptr<Bytes> program;
    uint64_t start = 0;
    mutable std::mutex mutex;

    Bytes sectors(uint64_t at, size_t bytes) const
    {
        Bytes b(bytes);
        if (image->read(at * 2048, b.data(), bytes) != bytes) throw Fault("");
        return b;
    }
    // The two files' places on the disc (ISO 9660), wherever they lie. at[0] = 1: there are no files on it at all.
    void search(uint64_t (&at)[2], uint64_t (&bytes)[2]) const
    {
        const Bytes head = [&] { try { return sectors(16, 2048); } catch (const Fault&) { return Bytes(2048); } }();
        if (std::memcmp(head.data() + 1, "CD001", 5) != 0) { at[0] = 1; return; }
        std::vector<std::array<uint32_t, 2>> folders{{Data(head).u32(156 + 2), Data(head).u32(156 + 10)}};
        for (size_t f = 0; f < folders.size() && f < 200; ++f) {
            const Bytes list = sectors(folders[f][0], std::min<size_t>(folders[f][1], 1u << 20));
            const Data d(list);
            for (size_t o = 0; o + 34 <= list.size();) {
                const size_t size = d.u8(o);
                if (!size) { o = (o / 2048 + 1) * 2048; continue; }
                std::string name(reinterpret_cast<const char*>(d.span(o + 33, d.u8(o + 32))), d.u8(o + 32));
                name = name.substr(0, name.find(';'));
                for (char& c : name) c = char(std::toupper(static_cast<unsigned char>(c)));
                if (d.u8(o + 25) & 2) { if (name.size() > 1) folders.push_back({d.u32(o + 2), d.u32(o + 10)}); }
                else for (size_t k = 0; k < 2; ++k) if (name == (k ? kind->archive : kind->program)) { at[k] = uint64_t(d.u32(o + 2)) * 2048; bytes[k] = d.u32(o + 10); }
                o += size;
            }
        }
    }
};

constexpr int kOtherDisc = 10000; // file numbers from here on: Dynasty Warriors 3's own disc
constexpr int kNoFile = 0xC2D;    // the game's own "no file"

class Game {
public:
    Disc xtreme, first; // the second one only for what is not on the other
    // The last files stay in memory.
    File file(int number) const
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (const auto i = have.find(number); i != have.end()) { order.splice(order.begin(), order, i->second); return i->second->second; }
        }
        if (number < 0 || number == kNoFile || (number >= kOtherDisc && !first.ready())) throw Fault("A file of the game is missing.");
        File b = std::make_shared<const Bytes>(number >= kOtherDisc ? first.file2(uint32_t(number - kOtherDisc)) : xtreme.file2(uint32_t(number)));
        std::lock_guard<std::mutex> lock(mutex);
        if (have.count(number)) return have[number]->second;
        order.emplace_front(number, b); have[number] = order.begin(); held += b->size();
        while (held > (96u << 20) && order.size() > 1) { held -= order.back().second->size(); have.erase(order.back().first); order.pop_back(); }
        return b;
    }
    void forget() { std::lock_guard<std::mutex> lock(mutex); order.clear(); have.clear(); held = 0; }

private:
    mutable std::mutex mutex;
    mutable std::list<std::pair<int, File>> order;
    mutable std::unordered_map<int, std::list<std::pair<int, File>>::iterator> have;
    mutable size_t held = 0;
};
