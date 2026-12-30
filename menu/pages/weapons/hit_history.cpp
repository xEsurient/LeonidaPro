#include "weapons/hit_history.hpp"

#include "common/entity_data.hpp"
#include "weapons/shots.hpp"

using namespace ol;

namespace {

struct Hit {
    uint8_t unknown[8];
    uintptr_t attacker;
    uint8_t unknown2[8];
    uint32_t way; /* a hash, such as for a bullet */
    Weapon weapon;
    uint8_t unknown3[0x10];
    uint32_t time;
    float damage;
    uint8_t unknown4[0x20];
};
static_assert(sizeof(Hit) == 0x58 && offsetof(Hit, damage) == 0x34, "it must match the game");

struct HitList {
    uintptr_t first = 0;
    int32_t size = 0;
};

/* Empty for who was never hit. */
HitList hitsOf(uintptr_t object) {
    constexpr int32_t most = 10;
    constexpr uintptr_t ownerField = 8;
    constexpr uintptr_t marks = 0xf; /* the game keeps some bits in that pointer */
    const uintptr_t history = dataOf(object, menu::addresses::damageHistory);
    if (!history || (memory::readPointer(history + ownerField) & ~marks) != object) {
        return {};
    }
    const uintptr_t first = memory::readPointer(history + menu::values::damageHits.get());
    const auto size = first ? memory::read<int32_t>(first + menu::values::damageHitCount.get()) : 0;
    return size > 0 && size <= most ? HitList{.first = first, .size = size} : HitList{};
}

} // namespace

void HitHistory::update(const Player &player, void (*use)(const Person &person, float damage)) {
    const uintptr_t shooter = player.object();
    if (!shooter) {
        return;
    }
    uint32_t newest = seen_;
    for (const uintptr_t object : EntityList(EntityKind::Person)) {
        const HitList hits = object != shooter ? hitsOf(object) : HitList{};
        bool isHit = false;
        float damage = 0.0F;
        for (int32_t i = 0; i < hits.size; i++) {
            const auto hit = memory::read<Hit>(hits.first + (static_cast<uintptr_t>(i) * sizeof(Hit)));
            if (hit.attacker != shooter || hit.time <= seen_ || !isForManyShots(hit.weapon)) {
                continue;
            }
            newest = hit.time > newest ? hit.time : newest;
            isHit = true;
            damage += hit.damage;
        }
        if (isHit && isWatching_) {
            use(Entity::of(object).asPerson(), damage);
        }
    }
    seen_ = newest;
    isWatching_ = true;
}
