#pragma once

#include "ol/types.hpp"

namespace ol {

/* For a new start of the core. */
void resetAfterScript();

/* Once per frame. Puts the table with the core's function into the main script's object while there are tasks, and takes
 * it out when there are none or the core leaves. */
void updateAfterScript();

/* Runs the tasks. The caller makes sure that it is the time for them, and that nothing else of the core runs. */
void runScriptTasks();

/* Whether this is the table of the core, which stands for the game's own. */
bool isOwnScriptTable(uintptr_t table);

/* In core.cpp: runs the tasks if this is the time for them. */
void followScript();

} // namespace ol
