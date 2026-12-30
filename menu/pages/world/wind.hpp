#pragma once

#include "ol/ol.hpp"

/* The wind and the puddles, which the weather decides at 0. */
extern int32_t windChoice;
extern int32_t puddleChoice;
extern const ol::Feature windFeature;

inline constexpr const char *windNames[] = {"Natural", "Breeze", "Windy", "Strong wind", "Storm", "Hurricane", nullptr};
inline constexpr const char *puddleNames[] = {"Natural", "None", "A few", "Many", "Everywhere", nullptr};

inline constexpr auto windNeeds = ol::listOf<menu::natives::windSet>;
inline constexpr auto puddleNeeds = ol::listOf<menu::natives::puddlesSet, menu::natives::puddlesClear>;
