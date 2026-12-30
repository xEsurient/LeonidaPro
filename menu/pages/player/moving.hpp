#pragma once

#include "ol/ol.hpp"

/* The options on the page of the moves. player.cpp, moves.cpp and powers.cpp do what they say. */

namespace moving {

extern bool superRun;
extern int32_t runSpeed; /* metres per second */
extern bool throughWalls;

extern bool superJump;
extern int32_t jumpHeight; /* metres */
extern int32_t airJumps;
inline constexpr const char *airJumpNames[] = {"Off", "Double", "Triple", nullptr};
extern bool airDash;
extern int32_t dashSpeed; /* metres per second */

extern bool fliesFree;
extern int32_t flySpeed;
extern bool walksDrunk;
extern bool wingsuit;
void dropFromSky();

extern bool sinks;
extern bool walksUnderWater;

inline constexpr ol::IntRange runSpeedRange = {.min = 10, .max = 60, .step = 5, .initial = 20};
inline constexpr ol::IntRange jumpRange = {.min = 2, .max = 30, .step = 1, .initial = 6};
inline constexpr ol::IntRange dashRange = {.min = 5, .max = 60, .step = 5, .initial = 20};
inline constexpr ol::IntRange flySpeedRange = {.min = 5, .max = 200, .step = 5, .initial = 25};

} // namespace moving
