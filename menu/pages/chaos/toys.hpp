#pragma once

#include "chaos/targets.hpp"
#include "common/common.hpp"
#include "common/fight.hpp"

#include "ol/ol.hpp"

/* Things that keep happening around the player. They are not saved. */

namespace toys {

/* The switches, whose rows are on the page of the chaos. */
extern bool surprises;
extern int32_t surpriseSeconds; /* between them */
extern bool storm;
extern bool dropsDead;
extern bool launches;
inline constexpr ol::IntRange surpriseRange = {.min = 5, .max = 60, .step = 5, .initial = 15};

void strikeAim();
void blowUpWaypoint();

/* All of them use about the same, so one list saves memory. */
inline constexpr auto toyNeeds =
    ol::listOf<strangerNeeds, ol::Entity::velocityNeeds, ol::natives::explosion, ol::natives::entitySetHealth, menu::natives::lightning,
               ol::cameraRayNeeds, menu::natives::waypointIsSet, menu::natives::waypointPlace>;
inline constexpr auto crowdNeeds = ol::listOf<strangerNeeds, fightNeeds>;

/* Call every frame of play. */
void update(bool isPaused);

/* For everything that ends the chaos. */
void stop();

} // namespace toys
