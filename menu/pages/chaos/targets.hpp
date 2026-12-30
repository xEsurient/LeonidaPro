#pragma once

#include "ol/ol.hpp"

/* Whom and what the zombies, the crowd and the toys may use. */

/* Chaos waits for the end of a mission. */
extern const ol::Pause chaosPause;

/* Call it for every vehicle that the player gets into. The last ones count as theirs. */
void rememberOwnCar(const ol::Vehicle &vehicle);
bool isOwnCar(const ol::Vehicle &vehicle);

/* Somebody alive from the street: nobody from a mission or the menu, no police, no animal, no friend, and no passenger of the
 * player. */
bool isStranger(const ol::Person &person);

/* A vehicle from the street that the player never drove. */
bool isStreetCar(const ol::Vehicle &vehicle);

/* A random one of the strangers around who is not close to the player, or nobody. */
ol::Person findVictim();

/* Whether an explosion there spares the player, their cars, and all that a mission or the menu made. Zombies do not
 * count. */
bool canExplodeAt(const ol::Vec3 &place);

/* Near a place, and on the ground if the world is loaded there. */
ol::Vec3 onGround(const ol::Vec3 &place);

inline constexpr auto strangerNeeds =
    ol::listOf<ol::nearbyNeeds, menu::natives::pedGroup, ol::natives::entityHealth, ol::natives::pedVehicle>;
