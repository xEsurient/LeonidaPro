#include "core/vehicle_spot.hpp"

#include "ol/angle.hpp"
#include "ol/motion.hpp"
#include "ol/nearby.hpp"
#include "ol/prop.hpp"
#include "ol/ray.hpp"
#include "ol/vehicle_list.hpp"

namespace ol {

namespace {

constexpr float rings[] = {3.0F, 5.0F, 7.5F, 10.5F, 14.0F, 18.0F, 23.0F}; /* metres, for a car */
constexpr int32_t ringCount = sizeof rings / sizeof rings[0];
constexpr int32_t directions = 8;
constexpr int32_t mostSpots = 1 + (ringCount * directions);
constexpr float overTheKerb = 0.7F;
constexpr float edge = 0.15F; /* free on each side */

Vec3 levelRight(const Vec3 &way) {
    return {.x = way.y, .y = -way.x};
}

Vec3 raised(const Vec3 &place, float by) {
    return place + Vec3{.z = by};
}

/* No answer counts as nothing there, as for the others who look. */
bool meets(const Vec3 &from, const Vec3 &to, RayKind kind, const Entity &ignored) {
    RayEnd end;
    return castRay(from, to, kind, ignored, end) && end.hit;
}

/* A ray does not meet what it starts in, but from the other side it does. */
bool meetsEitherWay(const Vec3 &from, const Vec3 &to, const Entity &ignored) {
    return meets(from, to, RayKind::Solid, ignored) || meets(to, from, RayKind::Solid, ignored);
}

bool isInRoom(const Vec3 &place) {
    return areKnown(needs<natives::interiorAt>) && natives::interiorAt.call<int32_t>(raised(place, 1.0F)) > 0;
}

bool isUnderSky(const Vec3 &ground) {
    constexpr float sky = 1000.0F;
    constexpr float same = 0.6F;
    float height = 0.0F;
    return surfaceBelow({.x = ground.x, .y = ground.y, .z = sky}, height) && height < ground.z + same;
}

/* A large one may be around all rays. */
bool isVehicleIn(const VehiclePlace &place, const VehicleSize &size, uintptr_t own, uintptr_t other) {
    constexpr float tallest = 4.0F;
    const Vec3 right = levelRight(place.way);
    for (const uintptr_t object : EntityList(EntityKind::Vehicle)) {
        if (object == own || object == other) {
            continue;
        }
        const Vec3 way = objectPosition(object) - place.ground;
        if (__builtin_fabsf(way.dot(place.way)) < size.halfLength && __builtin_fabsf(way.dot(right)) < size.halfWidth &&
            __builtin_fabsf(way.z) < tallest) {
            return true;
        }
    }
    return false;
}

/* On ground that is nearly flat, with nothing solid in its body. */
bool hasRoom(const VehiclePlace &place, const VehicleSize &size, const Entity &own, const Entity &other) {
    constexpr float steepest = 0.25F; /* metres up on each metre */
    constexpr float bump = 0.3F;
    constexpr float low = 0.5F;       /* above the ground: over a kerb, under the top of a bench */
    constexpr float between = 0.19F;  /* rows: less than a pole is thick */
    constexpr int32_t mostRows = 48;
    const Vec3 along = place.way * (size.halfLength + edge);
    const Vec3 across = levelRight(place.way) * (size.halfWidth + edge);
    const float reach = 0.3F + ((size.halfLength + size.halfWidth) * steepest);
    Vec3 corners[4] = {place.ground + along - across, place.ground + along + across, place.ground - along - across,
                       place.ground - along + across};
    for (Vec3 &corner : corners) {
        if (!groundNear(corner, reach, reach, own, corner)) {
            return false;
        }
    }
    /* A corner on a wall or a step is not in one plane with the others. */
    const float twist = corners[0].z + corners[3].z - corners[1].z - corners[2].z;
    const float middle = (corners[0].z + corners[1].z + corners[2].z + corners[3].z) * 0.25F;
    if (__builtin_fabsf(twist) > bump * 2.0F || __builtin_fabsf(middle - place.ground.z) > bump) {
        return false;
    }
    const float top = size.height * 0.85F > low ? size.height * 0.85F : low;
    if (meets(raised(place.ground, low), raised(place.ground, size.height + edge), RayKind::Solid, own)) {
        return false;
    }
    const float heights[] = {low, top};
    for (const float height : heights) {
        Vec3 at[4];
        for (int32_t i = 0; i < 4; i++) {
            at[i] = raised(corners[i], height);
        }
        if (meetsEitherWay(at[0], at[3], own) || meetsEitherWay(at[1], at[2], own) || meetsEitherWay(at[0], at[2], own) ||
            meetsEitherWay(at[1], at[3], own)) {
            return false;
        }
    }
    const int32_t wanted = static_cast<int32_t>((size.halfLength + edge) * 2.0F / between) + 1;
    const int32_t rows = wanted < mostRows ? wanted : mostRows;
    for (int32_t row = 0; row <= rows; row++) {
        const float part = static_cast<float>(row) / static_cast<float>(rows);
        const Vec3 left = corners[0] + ((corners[2] - corners[0]) * part);
        const Vec3 right = corners[1] + ((corners[3] - corners[1]) * part);
        if (meets(raised(left, low), raised(right, low), RayKind::Solid, own)) {
            return false;
        }
    }
    return !isVehicleIn(place, size, own.object(), other.object());
}

} // namespace

VehicleSize VehicleSize::of(const Entity &vehicle) {
    const Bounds bounds = propBounds(vehicle);
    if (!bounds) {
        return {};
    }
    const auto larger = [](float a, float b) { return a > b ? a : b; };
    return {.halfLength = larger(bounds.max.y, -bounds.min.y),
            .halfWidth = larger(bounds.max.x, -bounds.min.x),
            .height = bounds.max.z - bounds.min.z,
            .bottom = -bounds.min.z};
}

bool groundNear(const Vec3 &place, float above, float below, const Entity &ignored, Vec3 &ground) {
    RayEnd end;
    if (!castRay(raised(place, above), raised(place, -below), RayKind::World, ignored, end) || !end.hit) {
        return false;
    }
    ground = end.position;
    return true;
}

bool standsOnGround(const Vehicle &vehicle) {
    const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(vehicle.model()));
    return info == nullptr || (info->kind != VehicleKind::Boat && info->kind != VehicleKind::Train);
}

VehiclePlace seenFrom(const VehiclePlace &from, const VehiclePlace &place) {
    const Vec3 right = levelRight(from.way);
    const Vec3 gap = place.ground - from.ground;
    return {.ground = {.x = gap.dot(right), .y = gap.dot(from.way), .z = gap.z},
            .way = {.x = place.way.dot(right), .y = place.way.dot(from.way)}};
}

VehiclePlace placedFrom(const VehiclePlace &from, const VehiclePlace &seen) {
    const Vec3 right = levelRight(from.way);
    return {.ground = from.ground + (right * seen.ground.x) + (from.way * seen.ground.y) + Vec3{.z = seen.ground.z},
            .way = (right * seen.way.x) + (from.way * seen.way.y)};
}

void putVehicle(const Vehicle &vehicle, const VehiclePlace &place) {
    constexpr float overGround = 0.15F;
    constexpr float wrong = 1.5F; /* metres */
    const Vec3 position = raised(place.ground, VehicleSize::of(vehicle).bottom + overGround);
    vehicle.setPosition(position);
    vehicle.turnTo(place.way);
    if (!natives::vehicleOnGround.isKnown()) {
        return;
    }
    vehicle.putOnGround(); /* the game knows better how far the wheels reach down, and how it leans on a slope */
    if (vehicle.distanceTo(position) > wrong) {
        vehicle.setPosition(position);
        vehicle.turnTo(place.way);
    }
}

/* --- The search ------------------------------------------------------------------------------ */

void VehicleSpot::start(const Vehicle &vehicle, const VehiclePlace &wish, const Vehicle &trailer,
                        const VehiclePlace &itsPlace) {
    vehicle_ = vehicle;
    size_ = VehicleSize::of(vehicle);
    trailer_ = trailer;
    trailerSize_ = VehicleSize::of(trailer);
    trailerFrom_ = itsPlace;
    wish_ = wish;
    begin(isInRoom(wish.ground));
}

void VehicleSpot::leaveTrailer() {
    trailer_ = {};
    trailerSize_ = {};
    begin(isInRoom(wish_.ground));
}

void VehicleSpot::begin(bool underSky) {
    isUnderSky_ = underSky;
    next_ = 0;
}

/* One place in each frame, with up to some 100 rays. */
VehicleSpot::State VehicleSpot::update() {
    if (!size_) {
        return State::Nothing;
    }
    if (tryNext()) {
        return State::Found;
    }
    if (next_ < mostSpots) {
        return State::Looking;
    }
    if (isUnderSky_) {
        return State::Nothing;
    }
    begin(true);
    return State::Looking;
}

bool VehicleSpot::tryNext() {
    constexpr float above = 2.0F;
    constexpr float below = 3.0F;
    constexpr float carLength = 2.5F; /* half of it */
    constexpr float farthest = 2.0F;  /* times as far for a long one */
    const int32_t number = next_++;
    Vec3 spot = wish_.ground;
    if (number > 0) {
        const float longer = size_.halfLength / carLength;
        const float scale = longer < 1.0F ? 1.0F : longer > farthest ? farthest : longer;
        const float angle = fullTurn * static_cast<float>((number - 1) % directions) / static_cast<float>(directions);
        const Vec3 step = (wish_.way * cos(angle)) + (levelRight(wish_.way) * sin(angle));
        spot = spot + (step * (rings[(number - 1) / directions] * scale));
        if (!groundNear(spot, above, below, vehicle_, spot)) {
            return false;
        }
    }
    const bool isGood = isUnderSky_ ? isUnderSky(spot)
                                    : !meets(raised(wish_.ground, overTheKerb), raised(spot, overTheKerb), RayKind::World, vehicle_);
    if (!isGood) {
        return false;
    }
    const Vec3 ways[] = {wish_.way, levelRight(wish_.way)};
    for (const Vec3 &way : ways) {
        found_ = {.ground = spot, .way = way};
        if (fits(found_)) {
            return true;
        }
    }
    return false;
}

bool VehicleSpot::fits(const VehiclePlace &place) const {
    if (!hasRoom(place, size_, vehicle_, trailer_)) {
        return false;
    }
    if (!trailerSize_) {
        return true;
    }
    constexpr float uneven = 1.5F;
    VehiclePlace behind = placedFrom(place, trailerFrom_);
    return groundNear(behind.ground, uneven, uneven, trailer_, behind.ground) && hasRoom(behind, trailerSize_, trailer_, vehicle_);
}

} // namespace ol
