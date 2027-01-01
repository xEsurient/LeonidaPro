#pragma once

#include "ol/feature.hpp"

/*
 * The quick wheel: up to eight rows of the menu around the middle of the screen, to use one without opening the menu.
 * The player fills it with Triangle on a row (see shortcuts.hpp), holds R3 and a direction button to see it, points
 * with the right stick and lets go of the button. Circle closes it without using anything. To have it in a menu, list
 * the feature and link the page:
 *
 *     const Feature *const features[] = {&quickWheelFeature, ...};
 *     Submenu("Quick wheel", quickWheelPage),
 *
 * A row does there what Cross does with it in the menu. Rows that only show something and plain numbers cannot go on
 * it.
 *
 * A menu can also offer rows to tick on one page, wheels that are ready to use, and rows of its own for the page. Call it
 * from a feature's `init`, with lists that stay:
 *
 *     offerForWheel({.groups = groups, .sets = sets, .more = rows});
 */

namespace ol {

extern const Feature quickWheelFeature;
extern Page quickWheelPage;

/* Rows that go together, by their paths, such as "self_menu/god_mode", which are the names of the rows: see Item::id. */
struct WheelGroup {
    const char *name;
    List<const char *const> paths;
};

/* A whole wheel, clockwise from the top. */
struct WheelSet {
    const char *name;
    const char *about; /* what is on it */
    List<const char *const> paths;
};

struct WheelOffer {
    static constexpr int32_t mostRows = 64; /* of all groups */
    static constexpr int32_t mostGroups = 8;
    static constexpr int32_t mostSets = 8;
    static constexpr int32_t mostMore = 4;

    List<const WheelGroup> groups;
    List<const WheelSet> sets;
    List<const Item> more; /* on the page of the wheel */
};

void offerForWheel(const WheelOffer &offer);

/* Tells for a moment, below the middle of the screen, that something is on or off now. It looks the same after a hotkey and
 * after the wheel. Without the quick wheel in the menu, this is a help text of the game. */
void showSwitched(const char *name, bool isOn, uint32_t icon = 0);

/* Whether it is on the screen. The game goes on, without the right stick. */
bool isQuickWheelOpen();

} // namespace ol
