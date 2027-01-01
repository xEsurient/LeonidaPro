#include "world/cloud_sets.hpp"

#include "common/common.hpp"

using namespace ol;

namespace cloudSets {

namespace {

struct Weather {
    uint32_t name;
    uint8_t unknown[0x24];
    uintptr_t clouds;
    uint8_t unknown2[8];
};
static_assert(offsetof(Weather, clouds) == 0x28 && sizeof(Weather) == 0x38, "a weather must match the game");

constexpr int32_t mostWeathers = 128;

uintptr_t usual[mostWeathers];
int32_t usualCount;
uintptr_t knownTable; /* the one that `usual` is from */
uint32_t applied;

/* The place of a set, or 0. */
uintptr_t find(uint32_t name) {
    constexpr size_t setSize = 0x170;
    constexpr uint32_t mostSets = 64;
    const uintptr_t sets = memory::readPointer(menu::addresses::cloudSets.get());
    const auto setCount = memory::read<uint32_t>(menu::addresses::cloudSetCount.get());
    for (uint32_t i = 0; sets != 0 && i < setCount && i < mostSets; i++) {
        if (const uintptr_t set = sets + (setSize * i); memory::read<uint32_t>(set) == name) {
            return set;
        }
    }
    return 0;
}

bool learn(uintptr_t table) {
    const auto weathers = memory::read<int32_t>(menu::addresses::weatherCount.get());
    if (weathers <= 0 || weathers > mostWeathers || !memory::isReadable(table, sizeof(Weather) * weathers)) {
        return false;
    }
    for (int32_t i = 0; i < weathers; i++) {
        usual[i] = memory::read<Weather>(table + (sizeof(Weather) * i)).clouds;
    }
    usualCount = weathers;
    knownTable = table;
    return true;
}

} // namespace

/* The game may load the table again, so it is looked at now and then. */
void keep(uint32_t name) {
    constexpr uint32_t framesBetween = 30;
    if ((name == applied && (name == 0 || !isEvery(framesBetween))) || !areKnown(needs<offsets>)) {
        return;
    }
    const uintptr_t table = memory::readPointer(menu::addresses::weathers.get());
    if (table == 0 || (table != knownTable && !learn(table))) {
        return;
    }
    const uintptr_t clouds = name != 0 ? find(name) : 0;
    for (int32_t i = 0; i < usualCount; i++) {
        const uintptr_t place = table + (sizeof(Weather) * i) + offsetof(Weather, clouds);
        const uintptr_t wanted = clouds != 0 ? clouds : usual[i];
        if (memory::readPointer(place) != wanted) {
            memory::write<uintptr_t>(place, wanted);
        }
    }
    applied = name;
}

void reset() {
    knownTable = 0;
    applied = 0;
}

} // namespace cloudSets
