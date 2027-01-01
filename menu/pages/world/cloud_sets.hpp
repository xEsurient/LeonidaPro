#pragma once

#include "ol/ol.hpp"

/* What the game keeps for each weather. The clouds are changed for all of them, so they stay when the weather changes. From
 * OpenLeonidaMenu (MIT). */
namespace cloudSets {

/* For every frame. The game's name for a set of clouds, or 0 to leave them to the weather. */
void keep(uint32_t name);

/* Forgets what was changed, for when the menu starts. */
void reset();

inline constexpr auto offsets = ol::listOf<menu::addresses::weathers, menu::addresses::weatherCount,
                                           menu::addresses::cloudSets, menu::addresses::cloudSetCount>;

} // namespace cloudSets
