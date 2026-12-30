#pragma once

#include "ol/ol.hpp"
#include "vehicle/handling.hpp"

extern const ol::Page vehiclePage;
extern const ol::Feature vehicleFeature;

/* The vehicle drives itself to the waypoint. */
extern const ol::Page autoDrivePage;
extern const ol::Feature autoDriveFeature;
void stopAutoDrive();

/* The alarm, the lights and the indicators, which are not settings. */
void turnVehicleDevicesOff();

/* Adds a page with the parts that fit the vehicle the player is in. */
extern ol::Page partsPage;

/* Every ready-made version of each vehicle, to spawn. */
extern const ol::Page versionsPage;

uint32_t iconOf(ol::VehicleKind kind);

/* Makes a vehicle in front of the player, some frames later. The parts are what it wears instead of its usual ones.
 * Without a look, the game picks one. */
void spawnVehicle(ol::VehicleModel model, ol::List<const ol::VehiclePart> parts = {},
                  const ol::VehicleVariant &look = {}, const HandlingPreset &preset = {});

/* How far from the player it is made. */
float distanceOf(ol::VehicleModel model);
