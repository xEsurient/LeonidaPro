#pragma once

#include "ol/ol.hpp"

/* Rockets of the player that fly to where the camera looks. From OpenLeonidaMenu (MIT). Call it every frame. */
void guideRockets();

inline constexpr auto guidedRocketNeeds =
    ol::listOf<ol::natives::cameraPosition, ol::addresses::cameraForward, ol::natives::pedCurrentWeapon, ol::addresses::entityObject,
               ol::addresses::entityHandle, menu::addresses::projectiles, ol::natives::entityPosition,
               ol::natives::entitySetVelocity>;
