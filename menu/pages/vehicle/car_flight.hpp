#pragma once

#include "ol/ol.hpp"

/* The player's car in the air. From OpenLeonidaMenu (MIT). */
namespace carFlight {

extern bool isOn;
extern int32_t style;
extern int32_t topSpeed; /* km/h */
inline constexpr const char *styleNames[] = {"Like a plane", "Where you look", nullptr};
inline constexpr ol::IntRange speedRange = {.min = 50, .max = 500, .step = 25, .initial = 200};

/* Every frame, with the vehicle that the player drives, or an empty one. Returns whether it flies in this frame. */
bool update(const ol::Vehicle &vehicle);

/* It flew in the last frame, so nothing else should push it. */
bool isFlying();

/* It falls, or drives on. */
void end();

inline constexpr auto needed =
    ol::listOf<ol::Entity::velocityNeeds, ol::natives::entitySpin, ol::natives::entityHeight, ol::natives::surfaceHeight,
               ol::addresses::cameraForward, menu::natives::pedSeat>;

} // namespace carFlight
