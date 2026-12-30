#pragma once

#include "ol/ol.hpp"

/* For items of which the game has no picture: their model turns beside the menu while the player stays on their row. It is a real
 * object in front of the camera that touches nothing, and goes with the row. */
extern const ol::Feature itemModelFeature;

/* The picture of an item, also where the game only has the one for another amount of it, or one without a name. */
ol::Texture itemPicture(ol::ItemId item);

inline constexpr auto itemModelNeeds =
    ol::listOf<ol::propNeeds, ol::Entity::removeNeeds, ol::Entity::moveNeeds, ol::natives::entityFreeze,
               ol::natives::entitySetHeading, menu::natives::entityCollision, menu::natives::screenPosition,
               ol::natives::cameraPosition, ol::addresses::cameraForward, ol::addresses::itemCatalog>;
