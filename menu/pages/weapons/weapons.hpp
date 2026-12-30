#pragma once

#include "ol/ol.hpp"

extern const ol::Page weaponsPage;
extern const ol::Feature weaponsFeature;

/* Aimbot */
extern const ol::Page aimbotPage;
extern const ol::Feature aimbotFeature;

bool isGun(ol::Weapon weapon);
/* A gun that the list does not have, such as one of a later version, counts too. */
bool canShoot(ol::Weapon weapon);
/* Whether they shot since the last frame. Ask in every frame, as the sign for it is looked for only while somebody asks. */
bool isPlayerShooting();

/* What needs to find a target. */
inline constexpr auto targetNeeds = ol::listOf<ol::nearbyNeeds, ol::cameraRayNeeds, ol::natives::entityHealth,
                                               menu::natives::pedGroup, ol::natives::pedVehicle>;
inline constexpr auto aimbotNeeds = ol::listOf<targetNeeds, menu::natives::cameraAim, menu::natives::pedSeat>;

/* What needs to know where a shot ends. */
inline constexpr auto shotNeeds = ol::listOf<ol::cameraRayNeeds, menu::natives::pedShooting>;
