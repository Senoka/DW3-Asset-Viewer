# Dynasty Warriors 3: Asset Viewer

![The first page of the viewer](docs/window.png)

Look at everything in Dynasty Warriors 3 and Xtreme Legends for the PlayStation 2: fly through the 23 stages, turn every officer, general,
soldier, horse, weapon, building and object around, with all their moves, and see the game's pictures in the same 3D space. Everything can be
taken out into files for other programs. One small Windows program, nothing to install.

**You need your own copy.** Nothing of the game is in the download:

| Disc | | |
| --- | --- | --- |
| **Dynasty Warriors 3: Xtreme Legends** | USA, SLUS-20617 | Needed. Nearly everything is on it, that of the first game too |
| **Dynasty Warriors 3** | USA, SLUS-20277 | If you like. Adds 94 pictures, most of them title and menu screens |

As an `.iso` or `.chd`, or the disc itself in a drive. Other regions and the other games of the series do not work.

## How to start

1. Download [DW3-Asset-Viewer-Windows-x64.zip](../../releases/latest/download/DW3-Asset-Viewer-Windows-x64.zip) and unpack it.
2. Double-click **DW3 Asset Viewer**. If Windows asks: *More info*, *Run anyway* (the program is not signed).
3. Click **Choose your copy**, or drop your disc image onto the window.
4. Click **Show everything**.

Your copy is only read, never changed, and the program never goes online. The viewer reads from it while you look around, so leave it where it
is. If it has moved, the viewer asks again.

## What is in it

| | |
| --- | --- |
| **Stages** | All 23, complete, to fly through, with the light, fog and sky of the game, and their other versions (key L) |
| **People** | 43 officers, 174 generals and 50 kinds of soldiers in their colours, with their weapons and moves |
| **Things** | Horses, elephants, weapons, trees, buildings, walls, gates, bridges, ships, siege engines, items |
| **Pictures** | Portraits, maps, menus, lettering, effects, skies and the pictures painted on the models |

About 3,300 things in 20 categories, with a search. Sounds, music and films are not in it.

## Taking something out for another program

Press **X** while looking at a thing or flying through a stage. **Extract all** (F3) on the first page or in a list does everything on that page.
Then choose what kind of file it should become:

| File | Good for | What is in it |
| --- | --- | --- |
| **GLB** | Blender, Godot, Unreal, web pages | Everything in one file: shape, pictures, bones, moves. Try this one first |
| **GLTF** | The same | The same, with the pictures beside it |
| **FBX** | Unity, Unreal, Maya, 3ds Max, Roblox and most game tools | The same as GLB |
| **BLEND** | Blender | The same as GLB. Blender is not needed to make it |
| **DAE** | Older programs, and sites that collect game models | The same, with one move |
| **USDZ** | iPhone, iPad and Mac; film programs | The same, with one move |
| **SMD** | Garry's Mod, Source Filmmaker, Half-Life | The same, a file for each move. Not for stages |
| **OBJ**, **PLY** | Almost everything; MeshLab | People stand as you see them. OBJ has the pictures, PLY only colours |
| **STL**, **3MF** | 3D printers | The shape, 3MF with its pictures; the longest side is 10 cm |
| **DXF** | Drawing programs such as AutoCAD | The shape |
| **PNG**, **TGA** | Any picture program | Only the pictures painted on it |

Pictures can also become **DDS**, **TIFF**, **BMP**, **JPG** or **TM2**.

For people and horses you choose this move, all moves or none. The files go to *DW3 Asset Viewer* in your Documents, or to a folder of your
choice, and nothing is ever written over.

What you take out is still part of the game: it is for you, please do not put it online.

**Checked so far:** GLB, FBX, BLEND, USDZ, OBJ, PLY and STL in Blender 5.2; the others only with readers written for that purpose, not in the
programs named above. BLEND is meant for Blender 2.93 and newer, but was only tried in 5.2. Blender may say "Library file, loading empty scene"
when it opens one: the model is there all the same. If something looks wrong in your program, please say so.

## Keys

| Looking at a model | |
| --- | --- |
| Drag, right drag, wheel | Turn, move, nearer or farther |
| Left / Right | Previous or next |
| Up / Down | Its moves (or click one in the list) |
| Space, S | Stop or go on, slow motion |
| C, V | Other colours, other weapon or none |
| P | The pictures it is painted with |
| T, G, B, R | Turns by itself, ground, brightness, first view |
| F | Pictures: smooth or sharp dots |
| X | Extract / convert |

| Flying through a stage | |
| --- | --- |
| W A S D, E / Q | Fly, up and down |
| Hold a mouse button | Look around |
| Shift / Ctrl, wheel | Faster or slower |
| R / T | First view, from straight above |
| B, F | Brightness, fog |
| Page Up / Page Down | Another stage |
| L | Another version of the stage |
| X | Extract / convert the stage |

H hides all writing, F2 on the first page is for choosing other discs, F11 is full screen, Esc goes back, and a gamepad works too.

## What your PC needs

Windows 10 or 11, 64-bit, and a graphics card with OpenGL 3.3. The viewer keeps only two short text files, with the places of your discs and of
the folder for extracted files, in `%LOCALAPPDATA%\DW3 Asset Viewer`.

It was made and tested on one PC with an NVIDIA card. If it does not work on yours, please open an issue with the message it shows. Do not
attach files of the game.

## For the curious

The viewer is C++ with [raylib](https://www.raylib.com), in `source`. To build it you need Visual Studio (tested with 2026) with "Desktop
development with C++" (it brings CMake along). In its *Developer PowerShell*, in this folder:

    cmake -S source -B build
    cmake --build build --config Release --target asset_viewer

The first line downloads raylib 5.5. The program is then in `build/Release`.

| File | What is in it |
| --- | --- |
| `game.h`, `image` | Reading a disc image or disc, and where its files are |
| `formats.h`, `stage.h`, `library.h` | The game's formats: models, pictures, moves, stages; and everything there is to see |
| `viewer.cpp`, `choose.inc` | Drawing, and the pages |
| `extract.inc`, `extract.h`, `writers.h`, `rigwriters.h`, `blendwriter.h` | Extracting: the panel, gathering what is shown, writing the kinds of files |
| `outside.cpp` | What Windows is asked for |
| `words.h`, `objects.h` | Names of moves, pictures and objects |
| `tests.inc` | Tests without a visible window |

## Credits and licence

Made by [Senoka](https://github.com/Senoka) with [Claude](https://claude.com/claude-code) (Anthropic), which wrote the code.

- [raylib](https://www.raylib.com) by Ramon Santamaria and others (zlib licence) draws everything.
- `.chd` files are read with code from [ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp) by exoteric33 and Samir Nuri (MIT
  licence, see `source/image/chd/NOTICE`).

The code is under the MIT licence, see [LICENSE](LICENSE). It covers the viewer only, not the game or anything made from your copy of it.

A fan project, not connected with or endorsed by KOEI TECMO or Sony. Dynasty Warriors is a trademark of
KOEI TECMO GAMES; PlayStation is a trademark of Sony Interactive Entertainment. Dynasty Warriors 3 was made by Omega Force and published by Koei.
