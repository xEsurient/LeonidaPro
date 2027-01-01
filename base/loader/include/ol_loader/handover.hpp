#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "ol_loader/inject.hpp"
#include "ol_loader/loader_lock.hpp"
#include "ol_loader/menu_record.hpp"

/* Takes the menu of an earlier loader out of the running game, so that a new one can go in. */

namespace ol::loader {

enum class Handover : uint8_t {
    Done,
    NotOurs,    /* what is in the game is not the menu that the file tells of. Nothing was changed */
    NotReady,   /* something that the new menu needs is missing. The old one goes on */
    NoAnswer,   /* the old menu could not leave now, and goes on */
    Slow,       /* it is leaving, but not done. Another try can go on from there */
    LoaderStays, /* it left, but its loader did not end */
    Parked,     /* it left and does nothing, but its memory stays until the game ends. A new menu can go beside it, see loadMenu */
    Kept,       /* it left, but the game is not as it was before. No other menu may go in */
    GameGone,
};

/* Asks the menu to leave, waits until its loader ended, saves what the player chose last, and gives its memory back. */
Handover takeOut(const Game &game, const MenuPlace &menu, LoaderLock &lock);

/* What the core saved last, if it is whole. */
std::optional<std::string> readSettings(const Process &process, const MenuPlace &menu);

/* Whether that menu left the game and nothing uses it any more, but its memory is still there. */
bool isLeftOver(const Game &game, const MenuRecord &menu, const MenuPlace &place);

/* Whether the core has left the game. */
bool hasLeft(const Process &process, const MenuPlace &menu);

} // namespace ol::loader
