#pragma once

#include "ol/entity.hpp"

namespace ol {

/* What a ray can meet. */
enum class RayKind : int32_t {
    World = 0x1,
    Solid = 0x13,      /* the world, vehicles and objects */
    Shots = 0x1013,    /* the same, and what stops bullets: far from the player only that is there of a building */
    Everything = 0x1f, /* people too */
};

/* What a ray goes through as if it were not there. The numbers are the game's options for its scripts. */
enum class RayPast : int32_t {
    Nothing = 0,
    Glass = 0x3, /* what can be shot through and what can be seen through, such as the windows of a car */
};

struct RayEnd {
    bool hit = false;
    Vec3 position; /* where the way ends */
    Entity entity; /* a vehicle, a person or an object, and empty for the world */
};

/* Follows a straight line until it meets something. Returns false when the game gave no answer. */
bool castRay(const Vec3 &from, const Vec3 &to, RayKind kind, const Entity &ignored, RayEnd &out,
             RayPast past = RayPast::Nothing);

/* What the camera looks at, at most this many metres away. */
bool cameraRay(float reach, RayEnd &out);

inline constexpr auto rayNeeds = listOf<natives::rayStart, natives::rayResult>;
inline constexpr auto cameraRayNeeds = listOf<rayNeeds, natives::cameraPosition, addresses::cameraForward>;

} // namespace ol
