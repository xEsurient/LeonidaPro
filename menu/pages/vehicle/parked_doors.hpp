#pragma once

#include "ol/ol.hpp"

/* The vehicles nearby that stand still open their doors, and shut them again when it goes off. */
extern bool opensParkedDoors;

inline constexpr auto parkedDoorNeeds =
    ol::listOf<ol::nearbyNeeds, ol::Entity::velocityNeeds, menu::natives::vehicleOpenDoor, menu::natives::vehicleShutDoors>;

extern const ol::Feature parkedDoorsFeature;
