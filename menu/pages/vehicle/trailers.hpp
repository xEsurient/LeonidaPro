#pragma once

#include "ol/ol.hpp"

/* Puts the nearest trailer on the vehicle that the player used last, or takes the one off that it has. */
void attachTrailer();
void releaseTrailer();

/* At a loading screen, so that the next save hears nothing of it. */
void forgetTrailer();

inline constexpr auto releaseTrailerNeeds =
    ol::listOf<menu::natives::vehicleDetachTrailer, menu::natives::vehicleHasTrailer>;
inline constexpr auto attachTrailerNeeds =
    ol::listOf<menu::natives::vehicleAttachTrailer, menu::natives::vehicleHasTrailer, ol::nearbyNeeds>;
