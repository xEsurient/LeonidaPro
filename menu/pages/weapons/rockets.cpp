#include "weapons/rockets.hpp"

using namespace ol;

namespace {

/* The game's list of what flies after a shot or a throw. */
struct Slots {
    uintptr_t items;
    uint32_t stride;
    uint32_t size;
    uint64_t unknown[2];
    uintptr_t flags;
};
static_assert(offsetof(Slots, flags) == 0x20, "the list must match the game");

bool isUsed(const Slots &list, uint32_t slot) {
    constexpr uint32_t used = 0x1ffff;
    return (memory::read<uint32_t>(list.flags + (static_cast<uintptr_t>(slot) * sizeof(uint32_t))) & used) == used;
}

/* The object that flies there, or 0 when it is over or not of the player. */
uintptr_t rocketAt(uintptr_t item, uint32_t player) {
    constexpr uint8_t over = 0x20;
    constexpr uintptr_t marks = 0xf; /* the game keeps some in the lowest bits */
    if ((memory::read<uint8_t>(item + menu::values::projectileState.get()) & over) != 0 ||
        memory::read<uint32_t>(item + menu::values::projectileOwner.get()) != player) {
        return 0;
    }
    const uintptr_t object = memory::readPointer(item + menu::values::projectileObject.get()) & ~marks;
    const bool isObject = object != 0 && memory::isReadable(object + values::entityKind.get(), 1) &&
                          memory::read<EntityKind>(object + values::entityKind.get()) == EntityKind::Object;
    return isObject ? object : 0;
}

/* Towards a place far away that the camera looks at, so that turning the camera steers. */
void steer(const Entity &rocket) {
    constexpr float reach = 300.0F; /* metres */
    constexpr float speed = 45.0F;  /* metres per second */
    const Vec3 target = cameraPosition() + (cameraForward() * reach);
    rocket.setVelocity((target - rocket.position()).normalized() * speed);
}

} // namespace

void guideRockets() {
    constexpr uint32_t mostSlots = 1024;
    constexpr uint32_t leastStride = 0x40;
    const Player player = Player::current();
    if (player.inventory().currentWeapon() != Weapon::HaunersHAT) { /* the homing one finds its way itself */
        return;
    }
    const uint32_t number = numberOf(player.object());
    const uintptr_t source = memory::readPointer(menu::addresses::projectiles.get());
    if (number == 0 || !memory::isReadable(source, sizeof(Slots))) {
        return;
    }
    const auto list = memory::read<Slots>(source);
    if (list.items == 0 || list.flags == 0 || list.stride < leastStride || list.size > mostSlots) {
        return;
    }
    for (uint32_t slot = 0; slot < list.size; slot++) {
        const uintptr_t rocket = isUsed(list, slot) ? rocketAt(list.items + (static_cast<uintptr_t>(slot) * list.stride), number) : 0;
        if (rocket != 0) {
            steer(Entity::of(rocket));
        }
    }
}
