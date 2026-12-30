#pragma once

#include "ol/ol.hpp"

/* Tricks, driving on two wheels, hopping, and turning over again. From OpenLeonidaMenu (MIT). */
namespace stunts {

extern int32_t trick;
inline constexpr const char *trickNames[] = {"Bunny hop",  "Barrel roll", "Backflip",  "Front flip",
                                             "360 spin", "Long jump",   "Slingshot", nullptr};
/* With the vehicle that the player drives, or an empty one. */
void doTrick(const ol::Vehicle &vehicle);

extern bool balances;
extern int32_t wheels;
inline constexpr const char *wheelNames[] = {"Left side", "Right side", "Rear", "Front", nullptr};

extern bool hops;
extern bool turnsOver;

/* Every frame, with the vehicle that the player drives when nothing else moves it, or an empty one. */
void update(const ol::Vehicle &vehicle);

/* Whatever goes on now. */
void forget();

inline constexpr auto needed = ol::listOf<ol::Entity::velocityNeeds, ol::natives::entitySpin, ol::natives::entityHeight,
                                          ol::addresses::entityObject, menu::natives::pedSeat>;

} // namespace stunts
