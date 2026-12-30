# Features and settings

`feature.hpp`, `settings.hpp`

A feature is anything that happens outside the pages. This one keeps the player's health full for as long as its switch
is on, and remembers the switch:

```cpp
bool alwaysHealthy;

void frame() {
    if (alwaysHealthy) {
        Player::current().heal();
    }
}

constexpr Setting settings[] = {
    {"example_always_healthy", alwaysHealthy, false},
};

const Feature healthFeature = {.settings = settings, .frame = frame};
```

List it in `features` in `menu/main.cpp`. Every field is optional:

| Field | When it runs |
|---|---|
| `settings` | its saved values |
| `init` | once, after the settings are loaded |
| `background` | every frame, also in loading screens |
| `frame` | every frame while the player is in control |
| `events` | when something happens, such as a death: see [events.md](events.md) |
| `render` | each time the game draws its HUD |
| `hudGone` | when the HUD went, with every object in it |
| `leaveHud` | when another version takes over: take your objects out of the HUD |
| `isBusy` | the same, after everything was turned off: whether something is still to be undone |
| `stop` | for "Turn everything off", and before another version takes over: end all that is running or waiting |
| `clear` | the same for choices that belong to the switches. It may run before play begins, so only set variables |

All but `render`, `hudGone` and `leaveHud` run on the game's script thread, like the functions of menu items, and may call natives. The game
waits for them, so spread long work over several frames. The [Scheduler](scheduler.md) helps with that.

`render`, `hudGone` and `leaveHud` run on the render thread. They cannot call natives, but they can use `gfx.hpp`: see
[screen.md](screen.md).

Switching a feature off should give the game back as it was. For something that belongs to one person or vehicle, an
[`EntitySwitch`](entity.md) does this for you.

`turnFeaturesOff()` turns off every switch that is off at first, and then calls each `stop`. So a new feature with a switch needs
nothing for this, and one that starts work which goes on by itself needs a `stop`. `switches` says what the switches are:

| `switches` | |
|---|---|
| `Switches::End` | they change the game. The default |
| `Switches::EndLooks` | they only change how it looks, so `turnSwitchesOff(false)`, for a start with everything off, leaves them on |
| `Switches::Stay` | they do nothing by themselves, such as *Inverted*, and are never turned off |

## Settings

A `Setting` ties a variable to a key in `settings.ini`.

```cpp
bool isOn;
int32_t speed;
int32_t mode;
uint32_t paint;
uint32_t favourites[10];

constexpr IntRange speedRange = {.min = 1, .max = 10, .step = 1, .initial = 3};
constexpr const char *modeNames[] = {"Slow", "Fast", nullptr};

constexpr Setting settings[] = {
    {"example_on", isOn, false},
    {"example_speed", speed, speedRange},
    {"example_mode", mode, modeNames, 0}, /* starts with the first name */
    {"example_paint", paint},             /* 0xRRGGBB, or noColor */
    {"example_favourites", favourites},   /* an array of ids */
};
```

The variable gets its initial or saved value before `init`, and is saved when the menu closes. All features share the
file, so start your keys with the name of the feature.
