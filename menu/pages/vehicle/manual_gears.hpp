#pragma once

#include "vehicle/engine_data.hpp"

/* The player changes the gears. The game keeps the gear of each vehicle between a lowest and a highest one, so the menu only sets
 * both to the same. The game still does the rest: the clutch, the sound and how long it takes. */
namespace manualGears {

extern bool isOn;
extern int32_t shiftButtons; /* index into shiftButtonNames */
extern const char *const shiftButtonNames[];
extern bool startsInFirst; /* back to the first gear when the vehicle stands */

inline constexpr auto needed = ol::listOf<menu::addresses::gearboxList, menu::addresses::handlingGears, menu::natives::pedSeat,
                                          ol::Entity::velocityNeeds>;

/* In every frame, with the vehicle that the player drives, or an empty one. */
void update(const ol::Vehicle &vehicle);

/* The game changes the gears again. */
void letGo();

/* The vehicles are gone. */
void forget();

} // namespace manualGears
