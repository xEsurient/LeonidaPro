#pragma once

#include "teleport/map_mark.hpp"
#include "teleport/scan_list.hpp"

#include "ol/ol.hpp"

/* Taking the player to a place, and what the menu does and says on arrival. */

namespace places {

inline constexpr const char *arrivalNames[] = {"The best spot", "On the street", "On the roof", "Exactly there", nullptr};
extern int32_t arrival;

/* How to arrive at a point whose height nobody knows, such as the waypoint, as chosen in "Where to land". */
ol::Arrival arrivalAtPoint();

/* Tells the player when they are still on the way to the last place. */
bool go(const ol::Vec3 &place, ol::Arrival how, ol::Floor floor = ol::Floor::Street);

/* To one of the places in the lists, wherever it is best to stand there. */
void goTo(const ol::CatalogEntry &entry);

/* To where it can be scanned from. */
bool goToTarget(const ScanTarget &target, bool isLandmark);

/* A text for some seconds after the arrival, or nullptr for the one about the chosen scan. */
void tellSoon(const char *text);
void tellNothing();

/* Call it in every frame. */
void updateArrival();

void forgetArrival();

/* For a place that the menu only goes next to. */
extern MapMark placeMark;

} // namespace places
