#include "common/fight.hpp"

using namespace ol;

namespace {

/* What the game keeps about a group, or 0. */
uintptr_t findGroup(PersonGroup name) {
    constexpr uint32_t mostGroups = 300;
    struct Pair {
        PersonGroup name;
        uintptr_t group;
    };
    const uintptr_t groups = menu::addresses::personGroups.get();
    const uintptr_t pairs = memory::readPointer(groups);
    const uint32_t count = pairs ? memory::read<uint16_t>(groups + 8) : 0;
    for (uint32_t i = 0; i < count && i < mostGroups; i++) {
        const auto pair = memory::read<Pair>(pairs + (i * sizeof(Pair)));
        if (pair.name == name) {
            return memory::isReadable(pair.group, 1) ? pair.group : 0;
        }
    }
    return 0;
}

void setCombatFlags(const Person &person, List<const uint8_t> flags, bool on) {
    for (const uint8_t flag : flags) {
        menu::natives::pedCombatFlag.call(person, flag, on);
    }
}

} // namespace

PersonGroup groupOf(const Person &person) {
    return menu::natives::pedGroup.call<PersonGroup>(person);
}

void setGroup(const Person &person, PersonGroup group) {
    natives::pedSetGroup.call(person, group, 0);
}

bool isEnemy(const Person &person) {
    const PersonGroup group = groupOf(person);
    return (group == PersonGroup::Zombies || group == PersonGroup::HatesPlayer) && person.isAlive();
}

Opinion opinionOf(PersonGroup name) {
    constexpr uint32_t mostOpinions = 300;
    const uintptr_t group = findGroup(name);
    const uintptr_t player = findGroup(PersonGroup::Player);
    if (!group || !player) {
        return Opinion::None;
    }
    const auto index = memory::read<uint16_t>(player + menu::values::groupIndex.get());
    return index < mostOpinions ? memory::read<Opinion>(group + menu::values::groupOpinions.get() + index)
                                : Opinion::None;
}

bool isFriend(const Person &person) {
    const PersonGroup name = groupOf(person);
    if (name == PersonGroup::Player) {
        return true;
    }
    if (name == PersonGroup::Police || name == PersonGroup::PoliceOfPlayer || name == PersonGroup::Military) {
        return false; /* what they think of the player changes with the stars */
    }
    const Opinion opinion = opinionOf(name);
    return opinion == Opinion::Respect || opinion == Opinion::Like;
}

void makeBrave(const Person &person) {
    constexpr uint8_t braveFlags[] = {6, 7, 16, 17, 23, 36, 43, 102};
    constexpr uint8_t carefulFlags[] = {138, 143, 154};
    constexpr int32_t professional = 2;
    constexpr int32_t moveForward = 2;
    setCombatFlags(person, braveFlags, true);
    setCombatFlags(person, carefulFlags, false);
    menu::natives::pedCombatAbility.call(person, professional);
    menu::natives::pedCombatMovement.call(person, moveForward);
    menu::natives::pedIgnoreEvents.call(person, true);
}

void killEntity(const Entity &entity) {
    if (entity.health() <= 0) {
        return;
    }
    if (const Vehicle vehicle = entity.asVehicle()) {
        vehicle.explode();
    } else if (const Person person = entity.asPerson()) {
        person.kill();
    }
}
