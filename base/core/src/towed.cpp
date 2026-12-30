#include "core/towed.hpp"

#include "ol/game.hpp"
#include "ol/log.hpp"
#include "ol/nearby.hpp"
#include "ol/ray.hpp"
#include "ol/vehicle_list.hpp"

namespace ol {

namespace {

constexpr auto towedNeeds =
    listOf<natives::vehicleHasTrailer, natives::vehicleAttachTrailer, natives::vehicleDetachTrailer, natives::entityMove,
           natives::entityFreeze, natives::entitySetVelocity, natives::entityWake, natives::vehicleOnGround,
           addresses::entityLists, addresses::entityHandle, addresses::entityObject, rayNeeds>;

bool hasTrailer(const Vehicle &vehicle) {
    return vehicle && natives::vehicleHasTrailer.call<bool>(vehicle);
}

VehiclePlace placeOf(const Vehicle &vehicle) {
    const Vec3 way = vehicle.forward().horizontal().normalized();
    return {.ground = vehicle.position() - Vec3{.z = VehicleSize::of(vehicle).bottom},
            .way = way.lengthSquared() > 0.0F ? way : Vec3{.y = 1.0F}};
}

/* The game only says that there is one. It is the one whose front end is at the back of the vehicle. */
Vehicle findTrailer(const Vehicle &puller) {
    constexpr float reach = 25.0F; /* metres, for the middle of it */
    constexpr float slack = 4.0F;  /* a long bar, or a trailer that lies over the back */
    const Vec3 back = puller.position() - (puller.forward() * VehicleSize::of(puller).halfLength);
    float best = slack;
    uintptr_t found = 0;
    for (const uintptr_t object : EntityList(EntityKind::Vehicle)) {
        const Vec3 place = objectPosition(object);
        const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(modelOf(object)));
        if (info == nullptr || info->kind != VehicleKind::Trailer || place.distance(back) > reach) {
            continue;
        }
        const Vehicle trailer = Entity::of(object).asVehicle();
        const Vec3 front = place + (trailer.forward() * VehicleSize::of(trailer).halfLength);
        const float gap = front.distance(back);
        if (gap < best) {
            best = gap;
            found = object;
        }
    }
    return found != 0 ? Entity::of(found).asVehicle() : Vehicle();
}

} // namespace

void Towed::start(const Vehicle &puller) {
    forget();
    if (!puller || !areKnown(needs<towedNeeds>) || !hasTrailer(puller)) {
        return;
    }
    trailer_ = findTrailer(puller);
    if (!trailer_) {
        log("[ol] teleport: has a trailer, but which one is not known");
        return;
    }
    puller_ = puller;
    before_ = placeOf(trailer_);
    seen_ = seenFrom(placeOf(puller), before_);
    natives::vehicleDetachTrailer.call(puller);
}

bool Towed::isLettingGo() const {
    return trailer_ && hasTrailer(puller_);
}

void Towed::hold(const Vec3 &pullerPosition) const {
    constexpr Vec3 above = {.z = 25.0F};
    if (trailer_) {
        trailer_.setFrozen(true);
        trailer_.setPosition(pullerPosition + above);
    }
}

void Towed::stopFall() const {
    if (trailer_ && !isSettling_) {
        trailer_.setVelocity({});
    }
}

void Towed::putAt(const VehiclePlace &place) const {
    putVehicle(trailer_, place);
    trailer_.setVelocity({});
    trailer_.setFrozen(false);
    natives::entityWake.call(trailer_); /* what was held hangs in the air until something touches it */
}

void Towed::land(const VehiclePlace &puller) {
    constexpr float uneven = 1.5F;
    if (!trailer_) {
        return;
    }
    VehiclePlace behind = placedFrom(puller, seen_);
    groundNear(behind.ground, uneven, uneven, trailer_, behind.ground);
    putAt(behind);
    landedAt_ = pacedFrames();
    isSettling_ = true;
    hookOn();
}

void Towed::sendBack() {
    if (trailer_) {
        trailer_.setPosition(before_.ground + Vec3{.z = VehicleSize::of(trailer_).bottom});
        trailer_.turnTo(before_.way);
        trailer_.setVelocity({});
        trailer_.setFrozen(false);
        log("[ol] teleport: no room for the trailer, so it stays");
        forget();
    }
}

void Towed::hookOn() const {
    if (!hasTrailer(puller_)) {
        natives::vehicleAttachTrailer.call(puller_, trailer_, 0.0F);
    }
}

void Towed::update() {
    constexpr uint32_t longest = 30;
    constexpr uint32_t between = 5;
    if (!isSettling_) {
        return;
    }
    const uint32_t since = pacedFrames() - landedAt_;
    if (!trailer_ || !puller_ || since > longest) {
        log(hasTrailer(puller_) ? "[ol] teleport: the trailer is on" : "[ol] teleport: the trailer is NOT on");
        forget();
    } else if (since % between == 0) {
        hookOn();
    }
}

void Towed::release() {
    if (trailer_ && !isSettling_) {
        trailer_.setFrozen(false);
    }
    forget();
}

} // namespace ol
