#pragma once

#include "ol/types.hpp"

/*
 * The menu has its turn when the game reads the controller. Some of what the scripts do is over by then, such as a sign
 * that lasts a part of a frame. For that, a small task can run right after the game's main script did:
 *
 *     runAfterScript([] { wasSeen = wasSeen || isSomethingGoingOn(); });
 *
 * Ask again in every frame: it is forgotten soon after the last time, so there is nothing to stop. It is an extra
 * and never comes for sure, such as when another tool took that place, so there must be a way without it. It runs only
 * during play and never at the same time as the menu's own turn. Keep it short, and draw nothing in it.
 */

namespace ol {

using ScriptTask = void (*)();

void runAfterScript(ScriptTask task);

/* Whether such tasks came in the last moment. */
bool doTasksFollowScript();

} // namespace ol
