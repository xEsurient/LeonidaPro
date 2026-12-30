#pragma once

#include "ol/ol.hpp"

/* The nitro of the game itself. Some vehicles have a tank from the workshop; the others can get one here. The start is from
 * OpenLeonidaMenu (MIT). */
namespace nitro {

extern bool isAlwaysFull;
extern bool isForAll;

/* Every frame, with the vehicle that the player drives, or an empty one. */
void update(const ol::Vehicle &vehicle);

/* Takes back what a vehicle got here. */
void putBack();

/* How full the tank of a vehicle is, from 0 to 1. Returns false when it has none, or when that cannot be read. */
bool readLevel(const ol::Vehicle &vehicle, float &level);

inline constexpr auto fullNeeds = ol::listOf<menu::natives::vehicleHasNitrous, menu::natives::vehicleSetNitrous>;
inline constexpr auto allNeeds = ol::listOf<fullNeeds, menu::natives::vehicleNitrousRoom>;

} // namespace nitro
