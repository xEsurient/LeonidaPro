#pragma once

#include "ol/types.hpp"

/* The work behind Scheduler. */

namespace ol {

void resetTasks();
void cancelPlayTasks();

/* Runs what is due. Call once per game frame while the player can play. */
void updateTasks();

/* How many of them run again and again. */
int32_t repeatingTasks();

} // namespace ol
