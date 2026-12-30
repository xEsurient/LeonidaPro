#pragma once

#include "ol/ol.hpp"

/* Small things that several pages use. */

/* The player's vehicle, but only while they drive it or sit in it. */
inline ol::Vehicle currentVehicle() {
    return ol::Player::current().vehicle();
}

/* Whether this frame is one of every `frames`, for work that need not be done all the time. They are counted as in
 * pacedFrames, so it is as often at any frame rate. */
inline bool isEvery(uint32_t frames) {
    return ol::hasPaceAdvanced() && ol::pacedFrames() % frames == 0;
}

/* False in game versions where the address is not known. */
inline bool isMissionOn() {
    return menu::addresses::missionFlag.isKnown() &&
           ol::memory::read<uint8_t>(menu::addresses::missionFlag.get()) != 0;
}

/* Something that a mission needs is left alone, or the mission may fail or hang. */
inline bool isFree(const ol::Entity &entity) {
    return !entity.isFromMission();
}

/* Whom the player may have to kill or keep alive: scripts made them, and a mission is on. */
inline bool isPartOfMission(const ol::Entity &entity) {
    return isMissionOn() && entity.isFromMission();
}

/* A car, a truck or a motorcycle, but not a bicycle. */
inline bool isForRoads(const ol::Vehicle &vehicle) {
    const ol::VehicleInfo *const info = ol::infoOf(static_cast<ol::VehicleModel>(vehicle.model()));
    return info != nullptr && info->kind <= ol::VehicleKind::Military && info->kind != ol::VehicleKind::Bicycle;
}
