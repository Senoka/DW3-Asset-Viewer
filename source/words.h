// Names for what has none in the game: categories, movements, pictures. Ours; the names of people, weapons, items and battles are read from the person's disc.
#pragma once

struct CategoryName { const char *key, *name, *cover; };
struct MoveName { int group; const char *name, *numbers; };
struct PictureName { const char* category; int file, first, last; const char* name; }; // first, last: the pictures in the file; -1: all

constexpr CategoryName kCategories[] = {
    {"officers", "Officers", "Lu Bu"}, {"generals", "Generals", "Hua Xiong"}, {"soldiers", "Soldiers", "Private"}, {"horses", "Horses and elephants", "Horse"},
    {"weapons", "Weapons", "Sky Piercer, Sky Scorcher"}, {"nature", "Trees and nature", "Tree"}, {"buildings", "Buildings and tents", "Pagoda"}, {"walls", "Walls and gates", "Castle gatehouse"},
    {"bridges", "Bridges and platforms", "Stone bridge"}, {"ships", "Ships and siege engines", "Sailing boat with cargo"}, {"things", "Things", "Carriage"}, {"items", "Items", "War God's Armor"},
    {"portraits", "Portraits", "Lu Bu, portrait"}, {"maps", "Maps", ""}, {"pictures", "Pictures", ""}, {"menus", "Menus and lettering", "Points and ranks"}, {"effects", "Effects and skies", "Flames"},
    {"skins", "Skins and textures", "Weapons, skin"}, {"first", "Only on the first disc", "Title picture"},
};
// The battles of Xtreme mode, in the order of their opening pictures (written on them).
constexpr const char* kXtreme[42] = {
    "Battle of Ru Nan", "Battle of Ru Nan", "The Battle at Hu Lao Gate", "The Battle at Hu Lao Gate", "The Battle at Hu Lao Gate", "Surprise Attack on Liu Biao", "The Battle at Wan Castle",
    "Assault on the Wu Territory", "The Battle at Guan Du", "The Battle at Guan Du", "Diao Chan's Escape", "Diao Chan's Escape", "The Battle of Chang Ban", "The Battle of Chang Ban",
    "The Battle of Chang Ban", "The Battle of Chang Ban", "The Battle at Chi Bi", "The Battle at Chi Bi", "The Battle at Chi Bi", "The Battle at Chi Bi", "Assault on Cheng Du",
    "The Battle at Tong Gate", "The Battle at He Fei", "The Battle at He Fei", "The Battle at He Fei", "The Battle at Fan Castle", "The Battle of Mt. Ding Jun", "The Battle at Yi Ling",
    "The Battle at Yi Ling", "The Battle at Yi Ling", "The Nanman Campaign", "The Nanman Campaign", "The Battle of Jie Ting", "The Battle at You Ting", "The Siege of He Fei Castle",
    "The Siege of He Fei Castle", "The Siege of He Fei Castle", "Battle at Wu Zhang Plains", "Battle at Wu Zhang Plains", "The Mountain Bandit Campaign", "Raid on the Rogue Fortress", "Wu Navy Skirmish",
};
// Groups: 1 standing and running, 2 attacks, 3 guarding, 4 on horseback, 5 bow and crossbow, 6 jumping, 7 hit and falling, 8 defeated, 9 others. Numbers: hexadecimal.
constexpr const char* kGroups[] = {"Poses", "Standing and running", "Attacks", "Guarding", "On horseback", "Bow and crossbow", "Jumping", "Hit and falling", "Defeated", "Others"};
constexpr int kLastGroup = 9;
constexpr MoveName kMoves[] = {
    {1, "Standing", "00 86-88"}, {1, "Running", "05"}, {1, "Setting off", "01-04"}, {3, "Guarding", "06 78"}, {3, "Step while guarding", "07-0a"},
    {3, "Slow step while guarding", "70-73"}, {3, "Hit on the guard", "10"}, {3, "Guard broken", "31"}, {6, "Jump", "0b-0d"}, {6, "Landing", "0e"},
    {6, "Hard landing", "0f"}, {7, "Light hit", "11-16"}, {7, "Dizzy", "1f 20 33 34"}, {7, "Knocked into the air", "21-26 32 67-6a 38"}, {7, "Thrown against a wall", "27 28"},
    {7, "Falling", "29 2a"}, {7, "Hitting the ground", "2b-2e"}, {7, "Lying on the back", "2f"}, {7, "Lying on the front", "30"}, {7, "Getting up", "7a-7d"},
    {7, "Thrown", "35-37 39-3b"}, {7, "Caught in the air", "3c"}, {8, "Dying", "17-1e 74-77"}, {5, "Drawing", "40"}, {5, "Aiming", "41"}, {5, "Putting it away", "42"},
    {5, "Walking while aiming", "43-46"}, {5, "Shooting", "47-4b"}, {4, "Mounting", "4c 4d"}, {4, "Sitting", "4e"}, {4, "Getting off", "4f"}, {4, "Setting off", "50"},
    {4, "Turning round", "51"}, {4, "Turning left", "52"}, {4, "Turning right", "53"}, {4, "Galloping", "54"}, {4, "Guarding", "55 79"}, {4, "Walking while guarding", "56"},
    {4, "Stopping", "57"}, {4, "Rearing up", "58"}, {4, "Hit on the guard", "59"}, {4, "Falling off", "3d 3e"}, {4, "Attack: start", "be c5"}, {4, "Attack", "bf-c4"},
    {4, "Charge attack", "c6-cb"}, {4, "Musou attack: start", "cc"}, {4, "Musou attack", "cd ce"}, {4, "Musou attack: end", "cf d0"},
    {4, "On an elephant: mounting", "5a 5b"}, {4, "On an elephant: sitting", "5c"}, {4, "On an elephant: getting off", "5d"}, {4, "On an elephant: setting off", "5e"},
    {4, "On an elephant: turning round", "5f"}, {4, "On an elephant: turning left", "60"}, {4, "On an elephant: turning right", "61"}, {4, "On an elephant: running", "62"},
    {4, "On an elephant: guarding", "63 7e"}, {4, "On an elephant: walking while guarding", "64"}, {4, "On an elephant: stopping", "65"}, {4, "On an elephant: rearing up", "66"},
    {9, "Crossed weapons", "6d-6f"}, {2, "Attack", "96-99 9a-9d"}, {2, "Charge attack", "9e-a4 d1-d8"}, {2, "Running attack", "a5"}, {2, "Jump attack", "a6-a8"},
    {2, "Musou attack: start", "a9"}, {2, "Musou attack", "aa ab"}, {2, "Musou attack: end", "ac"}, {2, "Double Musou", "ad-bd"}, {2, "Second set of attacks", "e6-ef"},
    {2, "Second set: jump attack", "f0-f2"}, {0, "Pose", "80-85"},
};
constexpr const char* kHorseMoves[] = {
    "Standing", "Standing 2", "Standing 3", "Setting off", "Turning round", "Turning left", "Turning right", "Galloping", "Stopping", "Rearing up", "Stepping", "Stepping 2",
    "Stepping 3", "Stepping 4",
};
constexpr const char* kElephantMoves[] = {
    "Standing", "Standing 2", "Standing 3", "Standing 4", "Setting off", "Setting off 2", "Turning", "Running", "Turning left", "Turning right", "Stopping", "Rearing up",
    "Rearing up 2", "Stepping", "Stepping 2", "Stepping 3", "Stepping 4", "Attack", "Attack 2",
};
