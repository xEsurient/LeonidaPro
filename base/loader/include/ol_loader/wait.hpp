#pragma once

#include <cstdint>
#include <optional>

#include "ol_loader/game.hpp"

namespace ol::loader {

/* Waits for the game to start and for every check to pass. The payload may be sent before the game:
 * this waits five minutes for the process, then gives it time to finish loading its modules. A game that
 * closes again may be started once more. Gives up at once on a game version without offsets. Only reads
 * the game, except for the chosen resolution, which it changes only in the first game that starts: with
 * `hasClosed`, one was there and closed already. Returns nothing when the loader should exit. A game
 * that has a menu already is returned at once, so that has to be looked at next. */
std::optional<Game> waitForGame(bool hasClosed = false);

enum class StoryWait : uint8_t { Ready, GameClosed, TimedOut };

/* Waits until story mode is up. Injecting while the game is still bringing up its main loop can leave
 * it on a black screen. Only reads the game. */
StoryWait waitForStoryMode(const Game &game);

} // namespace ol::loader
