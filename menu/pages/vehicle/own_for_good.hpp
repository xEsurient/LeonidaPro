#pragma once

#include "missions/mission_list.hpp"
#include "vehicle/owned_cars.hpp"

#include "ol/ol.hpp"

/* Makes the car that the player sits in one of those that Jason and Lucia own, in the save of the game. */
extern const ol::List<const ol::Item> ownForGoodRows; /* of the page with their cars */
extern const ol::Feature ownForGoodFeature;

inline constexpr auto ownForGoodNeeds =
    ol::listOf<ol::scriptObjectNeeds, missionNeeds, menu::addresses::ownedVehicles, menu::addresses::missionFlag,
               ol::addresses::scriptThreads, ol::addresses::scriptRoutine, menu::natives::vehicleItem,
               menu::natives::itemVariant, ol::natives::pedVehicle, ol::natives::wantedLevel, menu::values::garagePlaces,
               menu::values::garageUsed, menu::values::garageAdd, menu::values::garageRemove, menu::values::garageCheck>;
