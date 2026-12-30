#include "vehicle/nitro.hpp"

#include "common/common.hpp"
#include "vehicle/engine_data.hpp"

using namespace ol;

namespace nitro {

bool isAlwaysFull;
bool isForAll;

namespace {

/* What a tank from here holds. It stays full, so it only has to be more than nothing: the game asks for that before it lets
 * the player use nitro, and shows the level next to the map. */
constexpr float room = 5.0F;

Vehicle given; /* the one with a tank from here */

float roomOf(const Vehicle &vehicle) {
    const uintptr_t data = enginesOf(vehicle);
    return data ? memory::read<float>(data + offsetof(EngineData, nitroRoom)) : room;
}

} // namespace

void putBack() {
    if (given && roomOf(given) == room) { /* or else a workshop gave it a real one meanwhile */
        menu::natives::vehicleNitrousRoom.call(given, 0.0F);
    }
    given = {};
}

void update(const Vehicle &vehicle) {
    constexpr uint32_t framesBetween = 3;
    /* It keeps the tank while the player is out of it: the game looks for one when they take the wheel. */
    if (given.handle() && (!isForAll || !given || (vehicle && vehicle != given))) {
        putBack();
    }
    if (!vehicle || !(isAlwaysFull || isForAll) || !isEvery(framesBetween) || !isForRoads(vehicle)) {
        return;
    }
    bool hasTank = menu::natives::vehicleHasNitrous.call<bool>(vehicle);
    if (!hasTank && isForAll && menu::natives::vehicleNitrousRoom.isKnown()) {
        menu::natives::vehicleNitrousRoom.call(vehicle, room);
        given = vehicle;
        hasTank = true;
    }
    if (hasTank && (isAlwaysFull || vehicle == given)) {
        menu::natives::vehicleSetNitrous.call(vehicle, 1.0F);
    }
}

bool readLevel(const Vehicle &vehicle, float &level) {
    constexpr float most = 10000.0F; /* anything else is no tank */
    if (!menu::natives::vehicleHasNitrous.isKnown() || !vehicle || !menu::natives::vehicleHasNitrous.call<bool>(vehicle)) {
        return false;
    }
    const uintptr_t data = enginesOf(vehicle);
    const float holds = data ? memory::read<float>(data + offsetof(EngineData, nitroRoom)) : 0.0F;
    const float has = data ? memory::read<float>(data + offsetof(EngineData, nitro)) : 0.0F;
    if (!(holds > 0.0F && holds < most && has >= 0.0F && has <= holds * 1.01F)) {
        return false;
    }
    level = clamp(has / holds, 0.0F, 1.0F);
    return true;
}

} // namespace nitro
