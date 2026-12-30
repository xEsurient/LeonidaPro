#include "common/entity_box.hpp"

#include "ol/box.hpp"

using namespace ol;

namespace {

/* Metres from the middle to each side. */
struct HalfSize {
    float length;
    float width;
    float height;
};

/* Near enough for a box around it. */
HalfSize sizeOf(const VehicleInfo *info) {
    using enum VehicleKind;
    switch (info ? info->kind : Sedan) {
    case Motorcycle:
    case Bicycle:
        return {.length = 1.1F, .width = 0.4F, .height = 0.7F};
    case Truck:
    case Service:
    case Train:
    case Trailer:
        return {.length = 4.0F, .width = 1.3F, .height = 1.5F};
    case Boat:
        return {.length = 3.5F, .width = 1.3F, .height = 1.0F};
    case Helicopter:
    case Plane:
        return {.length = 5.0F, .width = 2.0F, .height = 1.6F};
    default:
        return {.length = 2.3F, .width = 1.0F, .height = 0.8F};
    }
}

/* Whether a size of a model can be right: some have none, and some are as large as a street. */
bool isUsual(const Bounds &bounds) {
    constexpr float smallest = 0.05F; /* metres */
    constexpr float largest = 60.0F;
    const Vec3 size = bounds.max - bounds.min;
    return bounds && size.length() < largest && size.length() > smallest;
}

Bounds around(const Vec3 &half) {
    return {.min = Vec3{} - half, .max = half};
}

} // namespace

Pose Pose::of(uintptr_t object) {
    Pose pose = {
        .place = objectPosition(object),
        .right = memory::read<Vec3>(object + values::entityRight.get()),
        .forward = memory::read<Vec3>(object + values::entityForward.get()),
    };
    pose.up = crossOf(pose.right, pose.forward);
    return pose;
}

Bounds boundsOf(const Entity &entity) {
    const Bounds bounds = propBounds(entity);
    if (isUsual(bounds)) {
        return bounds;
    }
    if (entity.kind() == EntityKind::Vehicle) {
        const HalfSize half = sizeOf(infoOf(static_cast<VehicleModel>(entity.model())));
        return around({.x = half.width, .y = half.length, .z = half.height});
    }
    return around({.x = 0.3F, .y = 0.5F, .z = 0.4F});
}

bool findBox(const Lens &lens, const Pose &pose, const Bounds &bounds, ScreenBox &box) {
    constexpr uint32_t corners = 8;
    for (uint32_t corner = 0; corner < corners; corner++) {
        const Vec3 local = {
            .x = (corner & 1U) != 0 ? bounds.max.x : bounds.min.x,
            .y = (corner & 2U) != 0 ? bounds.max.y : bounds.min.y,
            .z = (corner & 4U) != 0 ? bounds.max.z : bounds.min.z,
        };
        ScreenPoint point;
        if (!lens.find(pose.toWorld(local), point)) {
            return false;
        }
        box.include(point);
    }
    return true;
}

bool findPersonBox(const Lens &lens, const Vec3 &place, bool lies, ScreenBox &box) {
    constexpr float toHead = 0.9F; /* metres from the middle */
    constexpr float toFeet = 1.0F;
    constexpr float width = 0.45F;    /* of the height */
    constexpr float lyingWidth = 3.0F;
    constexpr float lying = 0.3F; /* metres from the middle */
    ScreenPoint top;
    ScreenPoint bottom;
    if (!lens.find(place + Vec3{.z = lies ? lying : toHead}, top) ||
        !lens.find(place - Vec3{.z = lies ? lying : toFeet}, bottom)) {
        return false;
    }
    box.include(top);
    box.include(bottom);
    const float half = (box.bottom - box.top) * (lies ? lyingWidth : width) * 0.5F * stageHeight / stageWidth;
    box.left -= half;
    box.right += half;
    return true;
}
