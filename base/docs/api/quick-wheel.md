# The quick wheel

`quick_wheel.hpp`

Up to eight rows of the menu in a ring around the middle of the screen, to use one while playing. The player puts a row
on it with [Triangle](shortcuts.md) in the menu. **R3 + D-pad Left**, in either order, shows the ring for as long as the
D-pad button is held. The right stick points at a row, which stays chosen when the stick is let go of. Letting go of the
D-pad button uses it, and Circle closes the ring without using anything.

A menu has it when it lists the feature and links the page:

```cpp
constexpr Item items[] = {
    Submenu("Quick wheel", quickWheelPage),
};

const Page settingsPage = {.title = "Settings", .items = items};

const Feature *const features[] = {&quickWheelFeature};
```

The page picks the button that opens it together with R3, which skips what opens the menu. A button that a feature took
with `hideWhileHeld(buttons::r3, ...)` goes to that feature: the page then tells the player to choose another one.

## Filling it

Triangle on a row puts it on the wheel. A menu can also offer rows to tick on one page, whole wheels that are ready to
use, and rows of its own for the page. Do it in the `init` of a feature, with lists that stay:

```cpp
constexpr const char *const forPlayer[] = {"player/god_mode", "player/never_wanted"};
constexpr WheelGroup groups[] = {{.name = "Player", .paths = forPlayer}};
constexpr WheelSet sets[] = {{.name = "Calm", .about = "God mode and never wanted", .paths = forPlayer}};

void init() {
    offerForWheel({.groups = groups, .sets = sets, .more = {}});
}
```

Rows that the menu or the version of the game does not have are left out. A ready wheel asks before it takes the place of
another one.

## Arranging it

"Arrange the wheel" on that page, and adding a row, show the ring in place of the menu:

| Button | What it does |
|---|---|
| Right stick, D-pad Up / Down | choose a row |
| Cross | picks it up: point where it goes, and Cross puts it down |
| D-pad Left / Right | moves it by one place |
| Square | takes it off |
| Circle | done |

A new row is picked up already. When all eight places are taken, the player first chooses the row that it replaces.

## What a row does there

The same as Cross does with it in the menu:

| Row | On the wheel |
|---|---|
| `Toggle` | switches it, and shows whether it is on |
| `Action`, or any row with `onConfirm` | does it |
| `Choice` | goes to the next one |
| `Submenu` | opens the menu on that page |

A row that the menu no longer has gets no slice. It can still be taken off while arranging.

## While it is on the screen

`isQuickWheelOpen()` tells whether it is. The game goes on, but it does not get the right stick, Circle, and the buttons
that opened the wheel. `padInput()` does not have them either, so no feature reacts to them.

## What changed

After a row was used there or with a hotkey, a card below the middle of the screen tells for a moment what it is now, with
a switch for what can be on or off. `showSwitched("Everything", false, icons::cross)` shows the same. How it looks is `config.theme.notice`, one of `NoticeStyle`.
