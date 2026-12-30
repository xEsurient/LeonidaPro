#pragma once

#include "ol/menu.hpp"

/*
 * Room for the rows of one long list, and for their texts. Long lists take a lot of memory and only one of them is on the
 * screen, so all of them use the same room: catalogs do, and pages of the menu can too.
 *
 *     void openHats(const Page &page) {
 *         longList::take(hatPages);
 *         ... fill longList::rows, with labels in longList::texts ...
 *     }
 *
 * Whoever opens such a list takes the room from the one before, so
 * - fill all of it in the page's `opened`,
 * - give the page `keepsRows` or `usesLongList`, so that it is opened again before one of its rows is used,
 * - ask `isTakenBy` before you change the rows at another time,
 * - never use it for a page with Submenu rows, whose own pages may take it while somebody goes through its rows.
 */

namespace ol::longList {

inline constexpr int32_t mostRows = 720;
inline constexpr int32_t textRoom = 64'000;

extern Item rows[mostRows];
alignas(16) extern char texts[textRoom];

/* `owner` is the address of something that only this list has. */
void take(const void *owner);
bool isTakenBy(const void *owner);

} // namespace ol::longList
