#pragma once

#include "ol/ol.hpp"

/* Fewer people and vehicles on the streets, in percent of what is normal. */
extern int32_t trafficPercent;
extern int32_t peoplePercent;
extern const ol::Feature densityFeature;

inline constexpr ol::IntRange densityRange = {.min = 0, .max = 100, .step = 10, .initial = 100};

inline constexpr auto trafficDensityNeeds = ol::listOf<menu::natives::trafficDensity, menu::addresses::trafficLimits>;
inline constexpr auto peopleDensityNeeds = ol::listOf<menu::natives::peopleDensity, menu::natives::streetPeopleDensity,
                                                      menu::natives::scenarioDensity, menu::addresses::gameLimits>;

/* Puts people and vehicles on the streets around the player at once. */
void fillStreets();

inline constexpr auto fillNeeds = ol::listOf<menu::natives::peopleFill, menu::natives::trafficFill>;
