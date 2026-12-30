#pragma once

#include "ol/ol.hpp"
#include "vehicle/handling.hpp"

extern const ol::Page vehiclePage;
extern const ol::Feature vehicleFeature;

/* The vehicle drives itself to the waypoint. */
extern const ol::Page autoDrivePage;
extern const ol::Feature autoDriveFeature;
void stopAutoDrive();

/* Also while it still slows down, or while a driver comes and goes. */
bool isAutoDriving();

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

/* Free room for a vehicle beside the player, on the ground. Returns false when there is none. */
bool findFreeSpace(ol::VehicleModel model, ol::Vec3 &place);

/* How far from the player it is made. */
float distanceOf(ol::VehicleModel model);
