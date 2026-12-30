#pragma once

#include "ol/types.hpp"

namespace ol {

/* Where the memory of the running thread's own variables ends. The tests put another function here. */
extern uintptr_t (*threadEnd)();

/* The oldest of the game's own scripts, which runs all the time. 0 when there is none, such as while a save loads. */
uintptr_t mainScript();

/* Forgets where the game keeps the running script. */
void resetScriptSlot();

} // namespace ol
