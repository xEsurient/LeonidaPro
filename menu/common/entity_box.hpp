#pragma once

#include "common/lens.hpp"

/* Where something is and how it is turned, read once: each question to an Entity looks it up again. */
struct Pose {
    ol::Vec3 place;
    ol::Vec3 right;
    ol::Vec3 forward;
    ol::Vec3 up;

    static Pose of(uintptr_t object);

    /* A place that is given in metres from its middle, along its own sides. */
    [[nodiscard]] ol::Vec3 toWorld(const ol::Vec3 &local) const {
        return place + (right * local.x) + (forward * local.y) + (up * local.z);
    }
};

/* The corners of a vehicle or an animal from its middle: those of its model, or else what is usual for its kind. */
ol::Bounds boundsOf(const ol::Entity &entity);

/* The box around the corners of something. Returns false when a part of it is behind the camera. It may reach beyond the
 * picture. */
bool findBox(const Lens &lens, const Pose &pose, const ol::Bounds &bounds, ScreenBox &box);

/* The same for a person who stands, and for one who lies on the ground. */
bool findPersonBox(const Lens &lens, const ol::Vec3 &place, bool lies, ScreenBox &box);
