#include "chaos/targets.hpp"

#include "chaos/zombies.hpp"
#include "common/common.hpp"
#include "common/fight.hpp"
#include "common/fixed_list.hpp"

using namespace ol;

namespace {

constexpr float safeDistance = 15.0F; /* metres; nothing explodes closer to the player */
constexpr float farDistance = 60.0F;

FixedList<Vehicle, 16> ownCars;

/* What an explosion must not reach. */
bool isPrecious(uintptr_t object, EntityKind kind) {
    if (isFromMission(object)) {
        return kind != EntityKind::Person || !zombies::has(Person(Entity::of(object).handle()));
    }
    return kind == EntityKind::Vehicle && isOwnCar(Vehicle(Entity::of(object).handle()));
}

} // namespace

const Pause chaosPause = {.isOn = isMissionOn, .reason = "Paused for the mission. It comes back by itself after it."};

void rememberOwnCar(const Vehicle &vehicle) {
    if (ownCars.has(vehicle)) {
        return;
    }
    if (ownCars.isFull()) {
        ownCars.remove(0);
    }
    ownCars.add(vehicle);
}

bool isOwnCar(const Vehicle &vehicle) {
    return ownCars.has(vehicle) || vehicle == Player::current().lastVehicle();
}

bool isStranger(const Person &person) {
    if (!person.isStreetLife() || !person.isOut() || person.isAnimal() || !person.isAlive()) {
        return false;
    }
    if (groupOf(person) == PersonGroup::Police || isFriend(person)) {
        return false;
    }
    const Vehicle ride = person.vehicle();
    return !ride.handle() || (isFree(ride) && !isOwnCar(ride));
}

bool isStreetCar(const Vehicle &vehicle) {
    return vehicle.isStreetLife() && !isOwnCar(vehicle);
}

Person findVictim() {
    static int32_t found;
    static Person victim;
    found = 0;
    victim = {};
    eachNear(EntityKind::Person, farDistance, [](const Entity &entity) {
        const Person person = entity.asPerson();
        if (person.distanceTo(Player::current()) >= safeDistance && isStranger(person) && randomBelow(++found) == 0) {
            victim = person;
        }
    });
    return victim;
}

bool canExplodeAt(const Vec3 &place) {
    constexpr float reach = 10.0F; /* metres */
    if (place.distance(Player::current().position()) < safeDistance) {
        return false;
    }
    constexpr EntityKind kinds[] = {EntityKind::Vehicle, EntityKind::Person};
    for (const EntityKind kind : kinds) {
        for (const uintptr_t object : EntityList(kind)) {
            if (objectPosition(object).distance(place) < reach && isPrecious(object, kind)) {
                return false;
            }
        }
    }
    return true;
}

Vec3 onGround(const Vec3 &place) {
    constexpr float above = 30.0F; /* metres */
    float ground = 0.0F;
    Vec3 found = place;
    if (surfaceBelow(place + Vec3{.z = above}, ground)) {
        found.z = ground;
    }
    return found;
}
