#pragma once

#include "common/bullet.hpp"
#include "common/fight.hpp"
#include "common/screen_box.hpp"
#include "weapons/shots.hpp"
#include "weapons/weapons.hpp"

/* What the bullets of the player do, the laser sight and slow motion while aiming. Most of it comes from OpenLeonidaMenu
 * (MIT). */
extern const ol::Page bulletsPage;
extern const ol::Feature bulletsFeature;

/* Two rows of the page of the weapons. The names begin with "Off". */
extern int32_t laser;
extern const char *const laserNames[];
extern int32_t slowAim;
extern const char *const slowAimNames[];
extern int32_t slowAimSpeed;
extern const char *const slowAimSpeeds[];

/* What it takes to know of a shot and what it hits. */
inline constexpr auto shotHitNeeds =
    ol::listOf<shotNeeds, ol::natives::pedCurrentWeapon, ol::natives::entityHealth, ol::natives::pedVehicle, menu::natives::pedSeat>;
inline constexpr auto dotNeeds = ol::listOf<menu::natives::drawBar, ol::drawingNeeds>;
inline constexpr auto laserNeeds =
    ol::listOf<ol::cameraRayNeeds, ol::natives::pedCurrentWeapon, menu::natives::pedSeat, menu::natives::light, dotNeeds>;
