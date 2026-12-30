#pragma once

#include "ol/ol.hpp"

extern const ol::Page peoplePage;
extern const ol::Feature peopleFeature;

/* Bodyguards who drive behind the player in their own vehicles. */
extern bool hasConvoy;

/* The kind of car they get, for the ones made from now on. */
extern int32_t convoyCar;
extern const char *const convoyCarNames[];
void changeConvoy();
void forgetConvoy();
void removeConvoy(); /* at once, but not the car that the player is in */
bool isConvoyThere();
void updateConvoy(ol::List<const ol::Person> guards);

/* The bodyguards on the map. */
extern bool showsGuards;
extern int32_t guardColour;
extern const char *const guardColours[];
void recolourGuards();
bool isAnyGuardMarked();

/* When another save may be loaded: the game's numbers of the marks mean nothing any more. */
void forgetGuardMarks();
void removeGuardMarks(); /* only of those who are still there: the marks of another save are not ours */
void updateGuardMarks(ol::List<const ol::Person> guards);

inline constexpr auto guardMarkNeeds =
    ol::listOf<menu::natives::markName, menu::natives::mapMarkAdd,
               menu::natives::mapMarkMove, menu::addresses::mapMarkRemove, ol::natives::entityKeep,
               ol::addresses::inventoryLock, ol::addresses::lockEnter, ol::addresses::lockLeave>;

inline constexpr auto convoyNeeds =
    ol::listOf<ol::vehicleNeeds, ol::Person::enterNeeds, ol::Person::followNeeds, ol::Entity::removeNeeds,
               ol::Entity::invincibleNeeds, ol::Entity::velocityNeeds, ol::Vehicle::seatNeeds, ol::natives::entityMove,
               ol::natives::entitySetHeading, menu::natives::pedLeaveVehicle, menu::natives::pedFollowVehicle,
               menu::natives::pedDriverSkill>;
