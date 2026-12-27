#include "outside.h"

#include <fstream>
#include <vector>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <commdlg.h>

namespace fs = std::filesystem;

namespace {
fs::path documents()
{
    PWSTR p = nullptr;
    const fs::path r = SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &p)) ? fs::path(p) : fs::path();
    CoTaskMemFree(p);
    return r;
}
fs::path variable(const wchar_t* name)
{
    std::wstring v(32768, L'\0');
    v.resize(GetEnvironmentVariableW(name, v.data(), DWORD(v.size())));
    return fs::path(v);
}
fs::path choiceFile() { return keepFolder() / "extract folder.txt"; }
std::string utf8(const fs::path& p) { const std::u8string s = p.u8string(); return {s.begin(), s.end()}; }
} // namespace

fs::path programFolder()
{
    std::wstring name(32768, L'\0');
    name.resize(GetModuleFileNameW(nullptr, name.data(), DWORD(name.size())));
    return fs::path(name).parent_path();
}
fs::path keepFolder()
{
    if (const fs::path test = variable(L"DW3_VIEWER_KEEP"); !test.empty()) return test; // (tests)
    const fs::path base = variable(L"LOCALAPPDATA");
    return base.empty() ? programFolder() / "DW3 Asset Viewer files" : base / "DW3 Asset Viewer";
}
fs::path chooseDisc(void* window, const wchar_t* title)
{
    wchar_t name[4096]{};
    OPENFILENAMEW ask{};
    ask.lStructSize = sizeof(ask);
    ask.hwndOwner = static_cast<HWND>(window);
    ask.lpstrFilter = L"Disc of the game (*.iso, *.chd, *.bin, *.img, SYSTEM.CNF)\0*.iso;*.chd;*.bin;*.img;SYSTEM.CNF\0All files\0*.*\0";
    ask.lpstrFile = name;
    ask.nMaxFile = DWORD(std::size(name));
    ask.lpstrTitle = title;
    ask.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY | OFN_EXPLORER;
    return GetOpenFileNameW(&ask) ? fs::path(name) : fs::path();
}
std::vector<fs::path> keptDiscs()
{
    std::vector<fs::path> out;
    std::ifstream in(keepFolder() / "discs.txt", std::ios::binary);
    for (std::string line; out.size() < 2 && std::getline(in, line);) { while (!line.empty() && line.back() == '\r') line.pop_back(); out.push_back(fs::path(std::u8string(line.begin(), line.end()))); }
    out.resize(2);
    return out;
}
void keepDiscs(const std::vector<fs::path>& discs)
{
    std::error_code none;
    fs::create_directories(keepFolder(), none);
    std::ofstream out(keepFolder() / "discs.txt", std::ios::binary);
    for (const fs::path& p : discs) out << utf8(p) << "\n";
}
fs::path extractFolder()
{
    if (const fs::path test = variable(L"DW3_VIEWER_OUT"); !test.empty()) return test; // (tests)
    std::error_code none;
    std::ifstream in(choiceFile(), std::ios::binary);
    std::string line;
    if (std::getline(in, line) && !line.empty()) if (const fs::path p(std::u8string(line.begin(), line.end())); fs::is_directory(p, none)) return p;
    const fs::path d = documents();
    return (d.empty() ? programFolder() : d) / "DW3 Asset Viewer";
}
std::string shownFolder(const fs::path& folder)
{
    const fs::path d = documents();
    if (!d.empty()) if (const fs::path r = folder.lexically_relative(d); !r.empty() && *r.begin() != "..") return r == "." ? "Documents" : "Documents\\" + utf8(r);
    PWSTR home = nullptr; // the person's own folder: without its name, which is often theirs
    std::string out = utf8(folder);
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Profile, 0, nullptr, &home))) if (const fs::path r = folder.lexically_relative(home); !r.empty() && *r.begin() != ".." && r != ".") out = utf8(r);
    CoTaskMemFree(home);
    return out;
}
void tell(const wchar_t* text) { MessageBoxW(nullptr, text, L"Dynasty Warriors 3 - Asset Viewer", MB_OK | MB_ICONINFORMATION); }
fs::path chooseFolder(void* window, const fs::path& begin)
{
    fs::path out;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    IFileOpenDialog* ask = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&ask)))) {
        DWORD how = 0;
        ask->GetOptions(&how);
        ask->SetOptions(how | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR);
        ask->SetTitle(L"Where should extracted files go?");
        IShellItem* item = nullptr;
        std::error_code none;
        if (fs::is_directory(begin, none) && SUCCEEDED(SHCreateItemFromParsingName(begin.c_str(), nullptr, IID_PPV_ARGS(&item)))) { ask->SetFolder(item); item->Release(); item = nullptr; }
        if (SUCCEEDED(ask->Show(static_cast<HWND>(window))) && SUCCEEDED(ask->GetResult(&item))) {
            PWSTR p = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) out = p;
            CoTaskMemFree(p); item->Release();
        }
        ask->Release();
    }
    if (SUCCEEDED(com)) CoUninitialize();
    if (!out.empty()) {
        std::error_code none;
        fs::create_directories(keepFolder(), none);
        std::ofstream(choiceFile(), std::ios::binary) << utf8(out) << "\n";
    }
    return out;
}
void showInExplorer(const fs::path& what)
{
    std::error_code none;
    if (fs::is_directory(what, none)) { ShellExecuteW(nullptr, L"open", what.c_str(), nullptr, nullptr, SW_SHOWNORMAL); return; }
    const std::wstring words = L"/select,\"" + what.wstring() + L"\"";
    ShellExecuteW(nullptr, L"open", L"explorer.exe", words.c_str(), nullptr, SW_SHOWNORMAL);
}
