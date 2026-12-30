<div align="center">

<img src="menu/assets/header.png" alt="The header of the menu: a city skyline and palm trees at sunset" width="700">

# LeonidaPro

**A story-mode menu for GTA VI on a jailbroken PS5.**<br>
Teleports to over 10,000 places, collectibles, vehicles, weapons, world, camera and more.

[![Download](https://img.shields.io/github/v/release/xEsurient/LeonidaPro?label=download&color=ff7a6b)](https://github.com/xEsurient/LeonidaPro/releases/latest)
[![Build](https://img.shields.io/github/actions/workflow/status/xEsurient/LeonidaPro/release.yml?branch=main&label=build)](https://github.com/xEsurient/LeonidaPro/actions/workflows/release.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-6b4a7a)](LICENSE)

[Website](https://xesurient.github.io/LeonidaPro/) · [Changelog](https://xesurient.github.io/LeonidaPro/changelog.html)

[Quick start](#quick-start) · [Features](#features) · [Good to know](#good-to-know) · [Problems](#problems) · [Build](#build) · [Credits](#credits)

</div>

> [!NOTE]
> LeonidaPro is a fork of **[OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu)** by James St-Pierre. Its
> 0.4 release is the base: the loader, the drawing, the controls and the C++ API.

> [!WARNING]
> For your own console and your own game, in single player only. **Back up your story save first.** Some options, such as
> unlocking collectibles, cannot be undone.

## Quick start

1. Download `LeonidaPro-v….elf` from the [latest release](https://github.com/xEsurient/LeonidaPro/releases/latest).
2. Send it to your PS5 on **port 9021** with any payload sender, before the game starts or while you play.
3. Load into story mode. A notification tells you that the menu is running.
4. Press **R3 + D-pad Right** to open it.

Or let the PS5 download it, with updates: add this source to
[PS5 Payload Manager](https://github.com/itsPLK/ps5-payload-manager)
([how to](https://xesurient.github.io/LeonidaPro/#ps5)).

```
https://xesurient.github.io/LeonidaPro/payloads.json
```

| Button | What it does |
|---|---|
| R3 + D-pad Right | Open the menu (you can change it in Settings) |
| Cross | Choose |
| D-pad Left / Right | Change a value |
| Square | Reset a value |
| R3 | Search |
| Triangle | Add a row to quick access, a hotkey, the quick wheel, or the top of its page |
| Circle | Back, or hold it to close. The menu opens again on the same page |

You need a jailbroken PS5 with an ELF loader. ps5debug is not needed. Do not use another menu at the same time.

### Supported games

| | |
|---|---|
| Game | `PPSA01547`, `PPSA38500`, `PPSA29660` (with `01.003.001`) |
| Version | `01.003.001`, `01.002.001` |
| Tested on | PS5 Pro, firmware 14.42, game `PPSA01547` `01.003.001` |

On any other version the menu stops without writing to the game. Options that your version does not support are grey.

## Features

### Teleport

- **Over 10,000 places**: landmarks, collectibles, shops, ATMs, safes, vehicle spawns, stunt jumps, 416 easter eggs and
  much more. Long lists are split by region, district or type.
- **Lands where you want to be**: on the right floor, in front of a thing instead of inside it, and only once the room
  has loaded. For a place that is only roughly known, you land next to it with a mark on the map.
- **Easter eggs in order**: those with several steps are numbered, with codes, times and buttons in the names.
- **Go through a list** place by place. A check mark shows what the game counts as found, an eye where you have been.
- **Phone scans**: goes to the next thing to scan and helps you to point the phone at it.
- To your waypoint, your last vehicle, your own saved places, or back to where you were.

### Everything else

| Page | What is on it |
|---|---|
| **Player** | God mode, endless stamina and focus, no ragdoll, wanted level, "The world ignores me", moves such as super run, super jump, flying, gliding and walking on the sea floor, and special powers: Hulk and a forcefield |
| **Fitness and relationship** | Levels and body of Lucia and Jason, training, their criminal profile, and how well they get on, which can be frozen |
| **Clothes and looks** | The wardrobe, piece by piece, over 1,000 pieces that only people in the street wear, and body shape, with saved bodies |
| **Money** | Cash and bank |
| **Weapons** | All weapons and special versions, endless ammo, aimbot and recoil, shooting range medals |
| **Items** | Any item, a stash bag, or items on the ground to pick up |
| **Vehicles** | Get any vehicle, search by make, fly a UFO, let it drive to your waypoint, parts and paint, stance and wheels, your own license plate, handling and drift mode, doors and lights, a garage with 100 slots, your own names, favourites and saved handling, boost, endless fuel |
| **Unlock collectibles** | One at a time, a whole list, or all of them |
| **Missions** | Every mission with its state; go to its start or mark it on the map. Also the animals that Bret wants, and the cars for Moses, Randy and Wyman |
| **People** | Bodyguards, on the map in the colour you like and in their own cars behind you, and people and animals |
| **World** | Weather, snow, time, slow motion, traffic and people on the streets, master key, safe codes, the whole map |
| **Chaos** | Zombies, lightning, fights in the street, meteor shower, black hole, explosions, launching vehicles |
| **Camera** | Field of view, first person, free, top-down and orbit camera |
| **Display and sound** | 60 FPS, resolution, a clean picture without blur and bloom, picture sliders, 145 screen effects, the HUD and the shape of the minimap, overlay, radio |
| **Quick access** | Your own page with rows from anywhere in the menu |
| **Settings** | Themes, size and place of the menu, its buttons, hotkeys and the quick wheel |

The **overlay** shows FPS, frame times, temperatures, fan speed and more, with one switch for all of it.

## Good to know

- **Save in another slot** before you unlock collectibles or win medals. Those become part of your story save.
- **60 FPS** lifts the limit of the game. What you get depends on the scene and the resolution.
- **New versions**: a build from this page asks GitHub once per start for the newest version, and tells you when there is
  one. You can turn that off in About. "Install version X now" in About downloads it, checks that it comes from GitHub, and
  puts it in the place of the running menu. This needs an ELF loader on port 9021.
- The menu keeps its files in `/data/leonidapro/`: `settings.ini` and `loader.log`.

## Problems

[Open an issue](https://github.com/xEsurient/LeonidaPro/issues) with:

- your firmware, and the game and menu versions (both are in About)
- what you did just before, with the name of the row or the place
- `/data/leonidapro/loader.log` from your console. Look through it before you share it.

## Build

You need LLVM (`clang`, `ld.lld`, `llvm-objcopy`, `llvm-nm`), Python 3.9 or newer, and the
[PS5 payload SDK](https://github.com/ps5-payload-dev/sdk) in `/opt/ps5-payload-sdk` or wherever `PS5_PAYLOAD_SDK` points.

```sh
make release                      # a build to give away, in build/release/
make deploy PS5_HOST=<address>    # build it and send it to the console
make test                         # run the tests on your computer
make help                         # the other commands
```

<details>
<summary>macOS, and checks before a commit</summary>

On macOS, put Homebrew's LLVM on the path first:

```sh
export PATH="$PATH:/opt/homebrew/opt/llvm/bin"
```

`make check` runs everything that has to pass before a commit. It also needs `clang-format`, `clang-tidy` and `ruff`.

</details>

On GitHub, a push to `main` with a new number in `menu/VERSION` builds, tests and releases that version.

### How it is divided

| Folder | What it is |
|---|---|
| `base/` | From OpenLeonidaMenu, with changes of our own: loading, drawing, controls, the API, offsets and tests |
| `menu/` | LeonidaPro itself: pages, lists, colors and pictures |

The documents of the base explain how it works:
[API](base/docs/API.md) ·
[Loader](base/docs/LOADER.md) ·
[Rendering](base/docs/RENDERING.md) ·
[Offsets](base/docs/OFFSETS.md) ·
[Natives](base/docs/NATIVES.md) ·
[Hooks](base/docs/HOOKS.md)

To make a menu of your own, start with [OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu) and its
[guide for forks](base/docs/FORKING.md).

## Credits

- **[OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu)** by James St-Pierre: the base of this menu (MIT)
- **LeonidaX** by a0yark: tables and native ids (MIT)
- **LeonidaPro** by [xEsurient](https://github.com/xEsurient)

Places and names come from the game itself and from maps made by players, corrected and sorted for this menu:

- [GTAVIMap](https://jeanropke.github.io/GTAVIMap/) by jeanropke
- [gta6karte.de](https://gta6karte.de/en/map/)
- [gta6-maps.net](https://gta6-maps.net/) and [Progressbar](https://progressbar.gg/gta6/map/), with data of the Open GTA 6
  Map by fbritoferreira ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)); names and positions were changed

## License

MIT, see [LICENSE](LICENSE). This is a fan project. It has nothing to do with Rockstar Games, Take-Two or Sony.
