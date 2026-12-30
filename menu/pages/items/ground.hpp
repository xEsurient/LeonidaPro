#pragma once

#include "ol/ol.hpp"

/* Items that lie in the world as an object until the player walks up to them. The game does not know that they can be
 * picked up: its own function for that crashes when none of its scripts is running. */
namespace ground {

inline constexpr float reach = 1.5F; /* metres */

/* Puts an item in front of the player. */
void put(ol::ItemId item, int32_t amount);

/* Takes everything away that still lies there. */
void clear();

extern const ol::Feature feature;

inline constexpr auto putNeeds = ol::listOf<ol::propNeeds, ol::Inventory::itemNeeds>;

} // namespace ground
