#pragma once

#include "ol/ol.hpp"

/* Driving on top of the water, or on the ground below it. From OpenLeonidaMenu (MIT). */
namespace waterDrive {

extern bool isOnTop;
extern bool isBelow;

/* Every frame, with the vehicle that the player drives, or an empty one. Returns whether it moved the vehicle. */
bool keepOnTop(const ol::Vehicle &vehicle);

/* The same for the bottom of the water. Here the vehicle drives by itself. */
void dive(const ol::Vehicle &vehicle);

/* Gives the player their normal breath. */
void putBack();

inline constexpr auto topNeeds = ol::listOf<ol::Entity::velocityNeeds, ol::natives::entitySpin, ol::natives::surfaceHeight,
                                            ol::natives::entityHeight, menu::natives::pedSeat>;
inline constexpr auto belowNeeds =
    ol::listOf<ol::Vehicle::engineNeeds, ol::addresses::vehicleRiders, menu::addresses::vehicleEngines,
               menu::addresses::entityWater, menu::values::vehicleStopped, menu::natives::pedMaxBreath,
               menu::natives::pedSeat>;

/* Whether the player is down there in a vehicle. See player.cpp, which has the one switch for the breath. */
bool needsAir();

} // namespace waterDrive
