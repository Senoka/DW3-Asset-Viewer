// What the viewer asks of Windows: discs, folders and the Explorer (outside.cpp).
#pragma once
#include <filesystem>
#include <string>
#include <vector>

std::filesystem::path programFolder();
void tell(const wchar_t* text);                                      // a box with a message, for when there is no window to write in
std::filesystem::path keepFolder();                                  // where the viewer keeps what the person chose: %LOCALAPPDATA%\DW3 Asset Viewer
std::filesystem::path chooseDisc(void* window, const wchar_t* title); // asks for a disc image; empty: nothing chosen
std::vector<std::filesystem::path> keptDiscs();                      // the two chosen last: Xtreme Legends, Dynasty Warriors 3
void keepDiscs(const std::vector<std::filesystem::path>& discs);
std::filesystem::path extractFolder();                               // where extracted files go: the folder chosen last, else "DW3 Asset Viewer" in Documents
std::string shownFolder(const std::filesystem::path& folder);        // to be read by people: "Documents\..." instead of the whole path
std::filesystem::path chooseFolder(void* window, const std::filesystem::path& begin); // asks; empty: nothing chosen. The choice is kept
void showInExplorer(const std::filesystem::path& what);              // opens a folder, or the folder of a file with the file marked
