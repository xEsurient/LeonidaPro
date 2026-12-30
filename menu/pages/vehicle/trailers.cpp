#include "vehicle/trailers.hpp"

using namespace ol;

namespace {

Task check; /* until it shows whether the trailer is on */

bool hasTrailer(const Vehicle &vehicle) {
    return vehicle && menu::natives::vehicleHasTrailer.call<bool>(vehicle);
}

/* Within reach of the player, or an empty one. */
Vehicle nearestTrailer() {
    constexpr float reach = 30.0F; /* metres */
    static Vehicle nearest;
    static float best;
    nearest = {};
    best = reach;
    eachNear(EntityKind::Vehicle, reach, [](const Entity &entity) {
        const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(entity.model()));
        const float distance = entity.distanceTo(Player::current());
        if (info != nullptr && info->kind == VehicleKind::Trailer && distance < best) {
            nearest = entity.asVehicle();
            best = distance;
        }
    });
    return nearest;
}

} // namespace

void attachTrailer() {
    constexpr int32_t settleFrames = 30;
    const Vehicle vehicle = Player::current().lastVehicle();
    if (!vehicle) {
        showHelp("Get in a vehicle first.");
        return;
    }
    if (hasTrailer(vehicle)) {
        showHelp("Your vehicle has a trailer already.");
        return;
    }
    const Vehicle trailer = nearestTrailer();
    if (!trailer) {
        showHelp("There is no trailer within 30 metres.");
        return;
    }
    menu::natives::vehicleAttachTrailer.call(vehicle, trailer, 0.0F);
    check.cancel();
    check = Scheduler::later({.frames = settleFrames}, [vehicle] {
        showHelp(hasTrailer(vehicle) ? "The trailer is on." : "This trailer does not fit on your vehicle.");
    });
}

void releaseTrailer() {
    const Vehicle vehicle = Player::current().lastVehicle();
    if (hasTrailer(vehicle)) {
        menu::natives::vehicleDetachTrailer.call(vehicle);
        showHelp("The trailer is off.");
    } else {
        showHelp("Your vehicle has no trailer.");
    }
}

void forgetTrailer() {
    check.cancel();
}
