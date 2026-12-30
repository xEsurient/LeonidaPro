#include "vehicle/shell.hpp"

#include "common/entity_data.hpp"

using namespace ol;

namespace {

/* People are hidden with the vehicle they sit in, and would still be when they get out. */
void showRiders(const Vehicle &vehicle) {
    enum class Who : int32_t { Script = 2 };
    constexpr uint32_t slotPart = 0x1ffff;
    auto *const show = menu::addresses::entityShow.function<void(uintptr_t object, Who who, bool on, bool attached)>();
    const uintptr_t riders = dataOf(vehicle, addresses::vehicleRiders);
    if (!show || !riders) {
        return;
    }
    const EntityList people(EntityKind::Person);
    const uintptr_t seats = riders + values::vehicleSeats.get();
    for (int32_t i = 0; i < vehicle.seatCount(); i++) {
        const auto rider = memory::read<uint32_t>(seats + (static_cast<uintptr_t>(i) * sizeof(uint32_t)));
        const uint32_t slot = rider & slotPart; /* all ones for nobody */
        if (const uintptr_t person = slot < people.size() ? people.at(slot) : 0) {
            show(person, Who::Script, true, true);
        }
    }
}

} // namespace

void Shell::put(const Entity &object, const Vehicle &vehicle) {
    const ScriptScope script; /* the object is a script's */
    object_ = object;
    vehicle_ = vehicle;
    isAttached_ = false;
    menu::natives::entityHold.call(object_, false);
    object_.setFrozen(true); /* or it falls between two frames */
    makePassable();
    vehicle_.setVisible(false);
    object_.setVisible(true); /* it was hidden with the vehicle */
    showRiders(vehicle_);
}

void Shell::follow(const Vec3 &position, const Place &place) const {
    if (isAttached_ || !object_ || !vehicle_) {
        return;
    }
    const Vec3 ahead = vehicle_.forward().horizontal().normalized();
    const Vec3 side = {.x = ahead.y, .y = -ahead.x};
    object_.setVelocity({});
    object_.setPosition(position + (side * place.offset.x) + (ahead * place.offset.y) + Vec3{.z = place.offset.z});
    object_.turnTo(ahead);
}

void Shell::keep() const {
    object_.setVisible(true);
    makePassable();
}

void Shell::takeOff() {
    const ScriptScope script;
    if (object_ && menu::natives::entityPassThroughNone.isKnown()) {
        menu::natives::entityPassThroughNone.call(object_);
    }
    object_.remove();
    if (vehicle_) {
        vehicle_.setVisible(true);
    }
    forget();
}

void Shell::forget() {
    object_ = {};
    vehicle_ = {};
    isAttached_ = false;
}

void Shell::attach(const Place &place) {
    constexpr int32_t noPart = -1;
    constexpr int32_t usualOrder = 2;
    const ScriptScope script; /* the object is a script's */
    if (!script || !object_ || !vehicle_) {
        return;
    }
    if (isAttached_) {
        ol::natives::entityDetach.call(object_, true, true);
    }
    isAttached_ = true;
    object_.setFrozen(false);
    menu::natives::entityAttach.call(object_, vehicle_, noPart, place.offset, Vec3(), false, false, false, false,
                                     usualOrder);
    makePassable();
}

/* Neither the world nor the vehicle inside of it touches the object. */
void Shell::makePassable() const {
    menu::natives::entityCollision.call(object_, false, 0, 1);
    if (menu::natives::entityPassThrough.isKnown()) {
        menu::natives::entityPassThrough.call(object_, vehicle_, false);
    }
}
