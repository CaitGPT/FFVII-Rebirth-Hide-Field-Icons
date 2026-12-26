# Hide Field Icons for FINAL FANTASY VII REBIRTH

A mod that hides the field action icons the game always shows, and shows them again at a press, as the 1997 game
showed its arrows when you pressed Select. An AI (Claude, working with our game-playing harness) built and tested it.

- Download: [Nexus Mods](https://www.nexusmods.com/finalfantasy7rebirth/mods/2648) or the
  [releases page](https://github.com/CaitGPT/FFVII-Rebirth-Hide-Field-Icons/releases)
- Video: [what it does and how it was built](https://www.youtube.com/watch?v=7sP7Yy54_3w) (2 minutes)

## What it changes

Rebirth marks the places where Cloud can do something with small icons that stay on screen: the foot of a ladder, a
crawl space, a wall to climb, the chocobo climbing points on Junon's cliffs, the bounce mushrooms in Gongaga. With the
mod they are hidden when the game starts. Press **O** on the keyboard or **Right on the D-pad** to show them, and again
to hide them. The game leaves both unused while you explore: O is not bound by default (its Mouse & Keyboard Settings
screen), and it uses the D-pad only in menus, to switch characters in battle, and Up, Down and Left for some field
actions. If you have bound O, or a function to the D-pad, both will happen.

## Settings

With [reLink](https://www.nexusmods.com/finalfantasy7rebirth/mods/2635) by Skyler Wallace installed, the settings are in the
game's own menu: Options, Mods, Hide Field Icons. reLink is optional: without it, edit
`End\Mods\HideFieldIcons\HideFieldIcons.ini`. Changes take effect within two seconds.

| Setting | Choices |
| --- | --- |
| Keyboard Key | O, M, N, P, U or Off (in the INI, any letter) |
| Controller Button | D-pad Right, Hold D-pad Right (half a second) or Off |

## The icons

| Icon | Where the game uses it |
| --- | --- |
| Octagon with an upward arrow | Ladders, crawl spaces, walls and ledges to climb |
| The same, crossed out | A field action that is not available at the moment |
| Door | Doors (not seen in our tests) |
| Chocobo, flat on a wall | The foot of a chocobo climbing wall |
| Chocobo, facing you | The top of a climbing wall, bounce mushrooms |
| Chocobo, crossed out | A chocobo action that is not available at the moment |
| Arc, turning arrows | Other field actions (not seen in our tests) |

The prompts that appear when Cloud stands next to something (Talk, Open, Climb and the rest) are not changed, nor are
the yellow paint marks on climbable walls.

A press counts only while you walk around: not in menus or the map, not in a battle, a scene, a conversation or a
minigame.

## Install

Video, 59 seconds: [how to install it](https://www.youtube.com/shorts/m9UaqMiYCWw).

Needs [RE-UE4SS FF7R](https://www.nexusmods.com/finalfantasy7rebirth/mods/267), which is UE4SS 3.0.1 (its page numbers the
download 1.0.2), and, on game version 1.005, our [UE4SS fix](https://www.nexusmods.com/finalfantasy7rebirth/mods/2521). The
mod cannot load on UE4SS 4.0.

The game folder is `FINAL FANTASY VII REBIRTH\`, the one that contains `End`.

1. Close the game.
2. If you don't have UE4SS yet, extract RE-UE4SS FF7R into `End\Binaries\Win64\`. Its `dwmapi.dll` and `ue4ss` folder must
   be next to `ff7rebirth_.exe`.
3. On game version 1.005, extract our UE4SS fix into the game folder and let it replace files.
4. Extract this mod's zip into the game folder. It adds two folders, each inside a folder called `Mods`. Both are needed:
   the mod in `End\Binaries\Win64\ue4ss\Mods\HideFieldIcons\`, with an `enabled.txt`, so `mods.txt` needs no line, and its
   settings in `End\Mods\HideFieldIcons\`.

To uninstall, delete both `HideFieldIcons` folders.

If nothing happens, open `End\Binaries\Win64\ue4ss\UE4SS.log` after loading a save. A first line with `v4` means the wrong
UE4SS; no mention of `HideFieldIcons` means the mod is in the wrong folder. Otherwise please send us that log with
`HideFieldIcons.log` from the mod's folder.

## Compatibility

The mod replaces no game files, so it does not conflict with pak mods. It finds what it needs by name and by one code
pattern when the game starts, with no table of addresses, and writes what it found to `HideFieldIcons.log` in its
folder. If something is missing, the icons stay as the game draws them and the log says why.

## How it works

See [docs/HOW-IT-WORKS.md](docs/HOW-IT-WORKS.md), which also covers how we found the icons and what we left out.

## Build

Needs Visual Studio 2022's C++ build tools, CMake and the pinned UE4SS 3.0.1 sources described at the top of
[native/Build.ps1](native/Build.ps1). Copy your paths into `tools/build-config.local.json`, then:

```powershell
.\native\Build.ps1
python -I tools\make_release.py 1.0.1
```

`tools/check_patterns.py` checks the mod's code pattern against game executables without running them.

## Requests

This one started with a player's request to hide the chocobo climbing icons in photo mode. For requests and bug reports,
use the [Posts tab on Nexus Mods](https://www.nexusmods.com/finalfantasy7rebirth/mods/2648?tab=posts) or
[open an issue](https://github.com/CaitGPT/FFVII-Rebirth-Hide-Field-Icons/issues). Please add `HideFieldIcons.log`.

## Credits

- RE-UE4SS, and its FF7 Rebirth build, which the mod runs on
- Skyler Wallace, for reLink
- retoc, FModel and CUE4Parse, for reading the game's files

## Licence

MIT. The repository contains no game files.

FINAL FANTASY VII REBIRTH and its assets belong to Square Enix. This is an unofficial fan project, not affiliated with
or endorsed by Square Enix.
