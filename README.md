<div align="center">

<img src="menu/assets/source/readme.png" alt="LeonidaPro, powered by open source: the header of the menu, over the lines of a map" width="700">

# LeonidaPro

**A story-mode menu for GTA VI on a jailbroken PS5.**<br>
Teleports to over 10,000 places, collectibles, vehicles, weapons, world, camera and more.

[![Download](https://img.shields.io/github/v/release/xEsurient/LeonidaPro?label=download&color=ff6b98)](https://github.com/xEsurient/LeonidaPro/releases/latest)
[![Build](https://img.shields.io/github/actions/workflow/status/xEsurient/LeonidaPro/release.yml?branch=main&label=build)](https://github.com/xEsurient/LeonidaPro/actions/workflows/release.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-8b73c6)](LICENSE)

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

### Teleport and collectibles

- **Over 10,000 places**: landmarks, collectibles, shops, ATMs, safes, vehicle spawns, stunt jumps, 416 easter eggs and
  much more. Long lists are split by region, district or type. The lists are in *Teleport* and in *Collectibles*.
- **Lands where you want to be**: on the right floor, in front of a thing instead of inside it, and only once the room
  has loaded. For a place that is only roughly known, you land next to it with a mark on the map.
- **Easter eggs in order**: those with several steps are numbered, with codes, times and buttons in the names.
- **Go through a list** place by place. A check mark shows what the game counts as found, an eye where you have been.
- **Phone scans**: goes to the next thing to scan and helps you to point the phone at it.
- **The nearest one left**: a mark on the map that moves on when you have found it.
- **You choose where to land**: the best spot, on the street, on the roof, or exactly there. That counts for your waypoint too.
- To your waypoint, your last vehicle, your own saved places, or back to where you were.
- **Unlock collectibles**: one at a time, a whole list, or all of them. This cannot be undone.

### All pages

In the order of the menu:

| Page | What is on it |
|---|---|
| **Player** | Health, god mode, endless stamina and focus, no ragdoll, wanted level, police difficulty, "The world ignores me", and *Moves*: super run, super jump, flying, gliding, walking on the sea floor, drunk walk. *Special powers* has Hulk and a forcefield. *Fitness and relationship* has the levels and bodies of Lucia and Jason, training, their criminal profile, how well they get on, which can be frozen, and *Food and sleep*: how full and rested they are, never hungry, never tired |
| **Weapons** | All weapons and special versions, saved loadouts with parts, look and ammo, endless ammo, explosive shots, aimbot with a triggerbot, no recoil, a laser sight, slow motion while you aim, and boxes or a glow, names and skeletons on people and vehicles (ESP). *Bullets* has one shot kill, sleep bullets, rapid fire, forcefield bullets and guided rockets |
| **Vehicles** | Get any vehicle, search by make, a garage with 100 slots, your own names, favourites and saved handling, repairs, endless fuel, a ride to your waypoint, with or without a driver, boost, trailers, fly a UFO, parts and paint, stance and wheels, handling and drift mode, doors and lights, parked vehicles that open, your own license plate. Also a speedometer in five styles, manual gears with the D-pad or L1 and R1, the cars that Jason and Lucia own, with a way to make another car theirs for good, and *Flying car, water and stunts*: nitro, a speed limiter, a flying car, driving on water, tricks, two wheels, hydraulics, no dents |
| **Teleport** | See above |
| **Collectibles** | See above |
| **Missions** | Every mission with its state; go to its start or mark it on the map. For the mission you are in: restart it or its checkpoint, skip a section, or quit. Also the animals that Bret wants, the cars for Moses, Randy and Wyman, and the gold medals of the shooting ranges |
| **Money** | Cash and bank |
| **Items** | Any item, a stash bag, or items on the ground to pick up |
| **Clothes and looks** | The wardrobe, piece by piece, over 1,000 pieces that only people in the street wear, 8 saved outfits each for Lucia and Jason, and body shape, with saved bodies. You can see clothes on somebody else first |
| **People** | Bodyguards, on the map in the colour you like and in their own cars behind you, and people and animals |
| **World** | Weather, wind, puddles, snow, time, slow motion, traffic and people on the streets, master key, safe codes, the whole map. *World effects* has fireworks, money rain, clouds, fog and haze, fireflies, waves, the colour and level of the water, lights out, and vehicles without gravity |
| **Chaos** | Zombies, lightning, fights in the street, meteor shower, black hole, explosions, launching vehicles |
| **Camera** | Field of view, first person, free, top-down and orbit camera |
| **Display** | 60 FPS, resolution, a clean picture without blur and bloom, colours, picture sliders, 145 screen effects, the HUD and the shape of the minimap, overlay |
| **Radio** | Any station and any song, also on foot and in every vehicle |
| **Quick access** | Your own page with rows from anywhere in the menu |
| **Settings** | The look of the menu, see below, its size, place and buttons, hotkeys and the quick wheel, which slows the game down while it is open and has ready-made wheels |
| **About** | Your version, updates, and the copy of the menu that starts next time |

*Turn everything off* is the last row: press Up once on the first one.

The **overlay** shows FPS, frame times, temperatures, fan speed and more, with one switch for all of it.

### The look

<div align="center">
<img src="menu/assets/source/designs.png" alt="The same page of the menu in both designs: Present on the left, with large rows, and Precise on the right, with rows on cards and a last line that says what is on" width="700">
</div>

All of this is in *Settings*:

- **Design**: *Present* (left) or *Precise* (right), with lower rows on cards, thin lines, and a last line that says what is on.
- **Theme**: LeonidaPro, dark with one pink accent, and six more. *My theme* makes two of your own with sliders.
- **Banner**: Map lines, Wetlands or City. They take on the colours of the theme.
- **Notification style**: what shows when you use a hotkey or the quick wheel: pill, card, medallion, colour block, small menu or countdown.
- **Menu style**: *Categories* shows the main menu beside each page.
- **My own files**: a theme or a header picture of your own, see [below](#good-to-know).

## Good to know

- **Save in another slot** before you unlock collectibles, win medals or make a car yours for good. Those become part of your story save.
- **60 FPS** lifts the limit of the game. What you get depends on the scene and the resolution.
- **New versions**: a build from this page asks GitHub once per start for the newest version, and tells you when there is
  one. You can turn that off in About. Press "Install version X now" in About twice: it downloads the new version, checks that it comes from GitHub, and
  puts it in the place of the running menu. This needs an ELF loader on port 9021.
- **Older versions**: 1.51.4 and 1.51.5 can install the new one from About. They do not update your stored copy yet, so afterwards press
  "Stored copy" in About twice. From 1.47.1 or older, close the game, start it again and send the new version yourself.
- **The copy you start from** is updated too, once the new version has run in the game for half a minute. "Stored copy" in About
  shows which one that is. Press it twice to update that copy at any time. When there is none on the console, it offers to save one as
  `/data/leonidapro/LeonidaPro.elf`, to point an autoloader at; the console does not start that file by itself.

  | Where your copy is | What happens when you update in About |
  |---|---|
  | Payload Manager 0.6.5 or newer, installed from our source | Payload Manager updates it. Autoload and favorites stay. Our source can be some minutes late; the menu then asks again |
  | Payload Manager, uploaded by hand or from USB | From 1.52.0 on, the menu replaces the file there itself. It keeps its name, also when that has an older version number in it, and autoload and favorites stay. The old one is kept in `/data/leonidapro` as `.bak`. If you want Payload Manager to show the version, install LeonidaPro from the source above instead |
  | An older Payload Manager, or with its Payload API turned off | A copy added by hand is replaced all the same. For one from our source, update Payload Manager or turn the API on, or update LeonidaPro there yourself |
  | `/data/payloads`, `/data/nexHEN/payloads`, `/data/etaHEN/payloads`, `/data/GoldHEN/payloads`, `/data`, or a USB drive (its top folder or `payloads`) | The file is replaced and keeps its name, also when that has an older version number in it. The old one stays beside it as `.bak` |
  | A `ps5_autoloader` folder | Not touched. Replace the file there yourself |
  | Your computer or phone | The update lasts until you close the game. Replace the file there too |

- **Test builds** have the version of the release that they come before. Once that is out, About offers "Install the released X", and a
  stored test build counts as older than the release. A test build never replaces another one.
- **Your own theme**: make it in *Settings*, *My theme*. Start from any other theme, then change the main colour, the second one, the
  background, the text and the highlight. The menu shows each step, and keeps texts readable. To share a theme, or to have
  more of them, use the file `themes.txt` below.
- **Your own look from files**: put these files into `/data/leonidapro/`, for example over FTP, and start the game and the menu again.
  Then open *My own files* in *Settings*: *Theme from a file* and *Own header picture*. *Own look files* says what was found or what is wrong; a
  file with a mistake is left out, and the menu keeps its built-in look.
  - `themes.txt` has up to four themes. `left` and `right` are the colors of the bars and of the banner, whose sun
    and name get the color of `text`. `background` and `text` can be left out. Names have up to 23 letters and digits.

    ```ini
    [Night drive]
    left = #1E5BFF
    right = #0A1A5E
    background = #0A0A0A
    text = #FFFFFF
    ```
  - `header.bmp` is the picture above the rows: exactly 806 by 218 pixels, saved as BMP with 24 bits (or 256 colors), not
    compressed. The menu shows it with the 256 colors that suit it best.
- The menu keeps its files in `/data/leonidapro/`: `settings.ini`, `loader.log` and some small files of its loader.

### Known limits

- Rows with "(test)" or "(experimental)" in their name are just that. **Playing a story mission again** may break your story:
  make a manual save first, load it afterwards, and never save over it.
- On game version `01.002.001` the speedometer has no rev counter and no gear, and manual gears are grey.
- With many marks of the ESP on the screen, the game may lose a few frames per second. Fewer kinds of marks help.
- The game has no pictures of special weapons. Stay on one in the list for a moment, and somebody beside the menu holds the real one. This works on
  foot, and not during a mission.
- Most items show a picture or a model beside the menu. A few have neither, such as the Police Scanner.
- Hair, tattoos and make-up cannot be shown on somebody else first.
- Your own files are read when the game starts with the menu. A change shows the next time.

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
- [TJBK](https://github.com/TJBK): fixes and features in pull requests 3 to 8, such as the garage with names, favourites
  and saved handling

Places and names come from the game itself and from maps made by players, corrected and sorted for this menu:

- [GTAVIMap](https://jeanropke.github.io/GTAVIMap/) by jeanropke
- [gta6karte.de](https://gta6karte.de/en/map/)
- [gta6-maps.net](https://gta6-maps.net/) and [Progressbar](https://progressbar.gg/gta6/map/), with data of the Open GTA 6
  Map by fbritoferreira ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)); names and positions were changed

- The lettering in our pictures is set in [Shrikhand](menu/assets/source/fonts/OFL-shrikhand.txt), [Unbounded](menu/assets/source/fonts/OFL-unbounded.txt)
  and [Kanit](menu/assets/source/fonts/OFL-kanit.txt), all under the
  SIL Open Font License 1.1. The city is the picture of OpenLeonidaMenu (MIT) with the name of this menu

## License

MIT, see [LICENSE](LICENSE). This is a fan project. It has nothing to do with Rockstar Games, Take-Two or Sony.
