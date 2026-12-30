#pragma once

#include "ol/events.hpp"
#include "ol/menu.hpp"
#include "ol/settings.hpp"

namespace ol {

/* What "Turn everything off" does with the switches in the settings of a feature. It only takes those that are off at first. */
enum class Switches : uint8_t {
    End,      /* off: they change the game */
    EndLooks, /* off, but they only change how it looks, so they may come back when a player starts with everything off */
    Stay,     /* nothing: they do nothing by themselves, such as "Inverted", or only show something of the menu */
};

/*
 * Something the menu does besides showing its pages. Every hook is optional and runs on the game's
 * script thread, where natives can be called, unless it says otherwise. Keep them short: the game waits
 * for them.
 */
struct Feature {
    List<const Setting> settings;

    void (*init)() = nullptr;       /* once, after the settings are loaded */
    void (*background)() = nullptr; /* every frame, also in loading screens, before `frame` */
    void (*frame)() = nullptr;      /* every frame while the player is in control */
    const Events *events = nullptr; /* when something happens, such as a death: see events.hpp */

    /* These run on the game's render thread, where gfx.hpp works and natives cannot be called. */
    void (*render)() = nullptr;  /* each time the game draws its HUD */
    void (*hudGone)() = nullptr; /* the HUD went, with every object that was opened or made in it */

    /* The menu makes room for another version while the HUD stays. Take what `render` made out of it. */
    void (*leaveHud)() = nullptr;

    /* The same, on the script thread, after everything was turned off: whether there is still something to undo, such as a
     * sound or a borrowed outfit. The other version waits for that. */
    bool (*isBusy)() = nullptr;

    /* For "Turn everything off", and before another version comes. The switches in `settings` are off by then. */
    void (*stop)() = nullptr; /* ends all that is running or waiting here, and what no switch ends. May call natives */
    Switches switches = Switches::End;
    void (*clear)() = nullptr; /* ends choices that go with the switches, also with `Stay`. Only sets variables, as play may not have begun */
};

/* For the `stop` of a feature with events at a loading screen, when it needs none: what it starts is over in a moment by itself, or
 * is meant to stay. */
inline void endsByItself() {}

/* Turns off the switches of all features and calls `clear`, as their `switches` says. Works before play has begun. */
void turnSwitchesOff(bool alsoLooks);

/* The same with everything that is running. The core does it before another version comes. */
void turnFeaturesOff();

/* A switch that the list of what is on treats in its own way: see core/active_list.hpp. */
struct ActiveName {
    static constexpr int32_t mostMains = 4;

    const char *label; /* of its row */
    const char *name;  /* for a label that says nothing by itself. nullptr for the label */
    enum class Rule : uint8_t {
        Usual,
        Always, /* although "Turn everything off" leaves it alone */
        Never,  /* it only shows something, or does nothing to the game */
    } rule = Rule::Usual;
    const char *with[mostMains] = {}; /* labels of the switches it is for: it does nothing while all of them are off */
};

/* Rows that an older version had in another place, with all that is below them: {"world/doors", "world"}. Quick access, hotkeys,
 * the quick wheel and pinned rows then find them. Rows whose name is only once in the menu are found without it. */
struct MovedRow {
    const char *from; /* the path that was saved */
    const char *to;   /* of the same row now, or of the page that has the rows of a page that is gone */
};

/* What the menu is made of. */
struct MenuDefinition {
    const Page &firstPage;
    List<const Feature *const> features;
    void (*turnOff)() = nullptr; /* what no feature ends, before another version of the menu comes */
    const char *credit = nullptr; /* who made it */
    List<const ActiveName> activeNames;
    List<const MovedRow> movedRows; /* the first one that fits counts */
};

/* Provided by menu/main.cpp. */
extern const MenuDefinition menuDefinition;

} // namespace ol
