#include "vehicle/parked_doors.hpp"

#include "common/common.hpp"

using namespace ol;

/* From OpenLeonidaMenu ("Open parked vehicles", with the undo of pull request 82). */

bool opensParkedDoors;

namespace {

constexpr float radius = 30.0F; /* metres */
bool areOpen;

bool isMine(const Entity &vehicle) {
    return vehicle == Entity(currentVehicle());
}

bool isLeftAlone(const Entity &vehicle) {
    return isMine(vehicle) || isPartOfMission(vehicle);
}

void open(const Entity &vehicle) {
    constexpr float slowest = 1.0F;     /* metres per second */
    constexpr int32_t usualDoors = 6; /* the game leaves out those that are not there */
    if (isLeftAlone(vehicle) || vehicle.velocity().horizontalLength() > slowest) {
        return;
    }
    for (int32_t door = 0; door < usualDoors; door++) {
        menu::natives::vehicleOpenDoor.call(vehicle, door, false, false);
    }
}

void shut(const Entity &vehicle) {
    if (!isLeftAlone(vehicle)) {
        menu::natives::vehicleShutDoors.call(vehicle, false);
    }
}

/* Once. Also those that the player has left a little behind. */
void shutAgain() {
    if (areOpen) {
        eachNear(EntityKind::Vehicle, radius * 2.0F, shut);
        areOpen = false;
    }
}

void frame() {
    constexpr uint32_t often = 6;
    if (!opensParkedDoors) {
        shutAgain();
    } else if (isEvery(often)) {
        eachNear(EntityKind::Vehicle, radius, open);
        areOpen = true;
    }
}

constexpr Events events = {.playEnded = [] { areOpen = false; }}; /* the vehicles are gone */

} // namespace

const Feature parkedDoorsFeature = {.init = [] { opensParkedDoors = areOpen = false; },
                                    .frame = frame,
                                    .events = &events,
                                    .stop =
                                        [] {
                                            opensParkedDoors = false;
                                            shutAgain();
                                        }};
