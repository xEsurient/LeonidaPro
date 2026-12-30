#pragma once

#include "ol/ol.hpp"

/* Fetching a car that is too far away to be in the world: the player goes there, gets in and comes back with it. The game
 * itself keeps such a car only as a place on the map, so nothing else moves it without making a second one. After fetch.cpp
 * of OpenLeonidaMenu (MIT). */

namespace fetch {

/* `mark` is the number of the car's mark on the map, and `place` where that is now. Tells the player when it cannot begin. */
void start(uint32_t mark, const ol::Vec3 &place);

[[nodiscard]] bool isOn();

/* The player goes back without the car. On the way back with it, it comes along. */
void cancel();

inline constexpr auto tripNeeds =
    ol::listOf<ol::Player::teleportNeeds, ol::Player::enterNeeds, ol::Vehicle::seatNeeds, ol::natives::pedVehicle,
               ol::natives::wantedLevel, ol::natives::vehicleOnGround, menu::natives::pedLeaveVehicle, ol::rayNeeds,
               ol::addresses::entityLists, ol::addresses::entityHandle>;

} // namespace fetch

extern const ol::Feature fetchFeature;
