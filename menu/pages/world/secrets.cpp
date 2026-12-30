#include "world/secrets.hpp"

#include "common/common.hpp"
#include "common/door_abi.hpp"
#include "common/fixed_list.hpp"
#include "common/second_press.hpp"

using namespace ol;

/* From OpenLeonidaMenu (MIT). */

bool secrets::masterKey;

namespace {

using secrets::masterKey;

/* --- Doors ----------------------------------------------------------------------------------- */


using DoorId = uint64_t;

/* What a script wants from a door. The game has more of these for one door, and the most important one decides. */
struct DoorWish {
    uint32_t decides = 0; /* bits: 1 for whether it is locked */
    uint32_t answers = 0;

    [[nodiscard]] bool decidesLock() const { return (decides & 1U) != 0; }
    [[nodiscard]] bool isLocked() const { return (answers & 1U) != 0; }
};

void setWish(DoorId door, bool decides, bool isLocked) {
    const ScriptScope script; /* without one this can crash */
    if (!script) {
        return;
    }
    constexpr bool isImportant = true; /* the other kind loses against the locks of missions */
    menu::natives::doorSetLocked.call(door, isImportant, decides, isLocked, !decides);
}

class UnlockedDoor {
  public:
    UnlockedDoor() = default;
    explicit UnlockedDoor(DoorId id) : id_(id) {
        auto *const find = menu::addresses::doorFind.function<uintptr_t(DoorId door)>();
        const uintptr_t door = find ? find(id) : 0;
        before_ = door != 0 ? memory::read<DoorWish>(door + menu::values::doorWish.get()) : DoorWish{};
    }

    [[nodiscard]] DoorId id() const { return id_; }

    void open() const { setWish(id_, true, false); }
    void giveBack() const { setWish(id_, before_.decidesLock(), before_.isLocked()); }

  private:
    DoorId id_ = 0;
    DoorWish before_;
};

FixedList<UnlockedDoor, 64> unlockedDoors;

bool isUnlocked(DoorId id) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const UnlockedDoor &door : unlockedDoors) {
        if (door.id() == id) {
            return true;
        }
    }
    return false;
}

using MapName = menu::abi::MapName;

/* The game's own function for this makes a door of whatever it is asked about, and crashes for an object that is not
 * from the map. This one only looks. */
DoorId doorIdOf(uintptr_t object) {
    auto *const nameOf = menu::addresses::objectMapName.function<MapName(uintptr_t object)>();
    auto *const numberOf = menu::addresses::doorNumber.function<DoorId(const MapName *name)>();
    if (!nameOf || !numberOf || object == 0) {
        return 0;
    }
    const MapName name = nameOf(object);
    return numberOf(&name);
}

void unlock(uintptr_t object) {
    const DoorId id = doorIdOf(object);
    if (id == 0 || !menu::natives::doorLocked.call<bool>(id)) {
        return;
    }
    if (isUnlocked(id)) {
        setWish(id, true, false); /* a mission locked it again */
        return;
    }
    if (unlockedDoors.isFull()) {
        unlockedDoors[0].giveBack();
        unlockedDoors.remove(0);
    }
    const UnlockedDoor door(id);
    unlockedDoors.add(door);
    door.open();
}

void updateDoors() {
    constexpr uint32_t frames = 20;
    constexpr float reach = 6.0F; /* metres */
    if (masterKey ? frameNumber() % frames != 0 : unlockedDoors.isEmpty()) {
        return;
    }
    const ScriptScope script; /* without one the doors stay in the list, for the next try */
    if (!script) {
        return;
    }
    if (masterKey) {
        eachObjectNear(EntityKind::Object, reach, unlock);
        return;
    }
    for (const UnlockedDoor &door : unlockedDoors) {
        door.giveBack();
    }
    unlockedDoors.clear();
}

/* --- Safes ----------------------------------------------------------------------------------- */

/* The game's table of the codes: groups of 16 places. */
struct SafeGroup {
    static constexpr int32_t places = 16;

    struct Code {
        uint32_t name;
        uint8_t unknown[0x84];
    };

    int8_t used[places]; /* negative for a free place */
    Code codes[places];
};

static_assert(sizeof(SafeGroup) == 0x890, "a group must match the game");

/* The start of the game's pool for the parts of texts that scripts make. */
struct TextPool {
    uint8_t unknown[0xc];
    uint32_t places;
    uint32_t used;
};

/* The scripts of the game hear of each new code. After many at once this pool was full, and then the game stops itself, so
 * most of it stays free. Found and fixed in OpenLeonidaMenu, pull request 86. */
bool hasRoomForTexts() {
    const uintptr_t pool = memory::readPointer(menu::addresses::scriptTexts.get());
    if (pool == 0) {
        return false;
    }
    const auto texts = memory::read<TextPool>(pool);
    return texts.used < texts.places / 4;
}

/* Tells the character all codes, one at a time. */
class SafeCodes {
  public:
    void press() {
        if (isRunning_ || !question_.confirms("This stays in your save. Press again to learn all safe codes.")) {
            return;
        }
        isRunning_ = true;
        next_ = 0;
        learned_ = 0;
    }

    void update() {
        if (!isRunning_) {
            return;
        }
        constexpr uint32_t framesPerCode = 4; /* the texts for a code come a little later */
        if (!isEvery(framesPerCode) || !hasRoomForTexts()) {
            return;
        }
        constexpr int32_t placesAtOnce = 4;
        constexpr uint32_t mostGroups = 0x1000;
        const uintptr_t table = menu::addresses::safeCodes.get();
        const auto groups = memory::read<uint32_t>(table);
        const uintptr_t first = memory::readPointer(table + 8);
        const int32_t places =
            first != 0 && groups <= mostGroups ? static_cast<int32_t>(groups) * SafeGroup::places : 0;
        for (int32_t i = 0; i < placesAtOnce && next_ < places; i++) {
            if (learn(first, next_++)) {
                break;
            }
        }
        if (next_ >= places) {
            isRunning_ = false;
            showHelp(learned_ > 0 ? "You know all safe codes now." : "There is no safe code left to learn.");
        }
    }

    void stop() { isRunning_ = false; }

  private:
    /* Whether it was a new one. */
    bool learn(uintptr_t first, int32_t place) {
        const uintptr_t group = first + (static_cast<uintptr_t>(place / SafeGroup::places) * sizeof(SafeGroup));
        const int32_t index = place % SafeGroup::places;
        if (memory::read<int8_t>(group + index) < 0) {
            return false;
        }
        const auto code = memory::read<uint32_t>(group + offsetof(SafeGroup, codes) +
                                                 (static_cast<uintptr_t>(index) * sizeof(SafeGroup::Code)));
        const Player player = Player::current();
        if (code == 0 || menu::natives::safeCodeKnown.call<bool>(code, player)) {
            return false;
        }
        menu::natives::safeCodeLearn.call(code, player, true, true);
        learned_++;
        return true;
    }

    SecondPress question_;
    bool isRunning_ = false;
    int32_t next_ = 0;
    int32_t learned_ = 0;
};

SafeCodes safeCodes;

/* --- The part of the map that is not discovered yet ------------------------------------------- */

/* The map has hundreds of areas, which the game uncovers when the player gets there. This visits all of them, over
 * some seconds. */
class MapRevealer {
  public:
    /* It is saved with the game, so the first press only asks. */
    void press() {
        if (isRunning() || !question_.confirms("This stays in your save. Press again to reveal the whole map.")) {
            return;
        }
        next_ = 0;
        showHelp("Revealing the map...");
    }

    void update() {
        constexpr int32_t placesPerFrame = 500;
        if (!isRunning()) {
            return;
        }
        const int32_t end = clamp(next_ + placesPerFrame, 0, places);
        for (; next_ < end; next_++) {
            reveal(next_);
        }
        if (!isRunning()) {
            showHelp("The whole map is revealed.");
        }
    }

    void reset() { *this = {}; }

  private:
    /* Even twice this step finds all the areas. */
    static constexpr float step = 50.0F; /* metres */
    static constexpr float west = -10400.0F;
    static constexpr float south = -10400.0F;
    static constexpr int32_t columns = 261;
    static constexpr int32_t rows = 381;
    static constexpr int32_t places = columns * rows;

    [[nodiscard]] bool isRunning() const { return next_ < places; }

    static void reveal(int32_t place) {
        constexpr uint32_t mainMap = 0x36548962;
        const auto column = static_cast<float>(place % columns);
        const auto row = static_cast<float>(place / columns); // NOLINT(bugprone-integer-division): whole rows
        menu::natives::mapReveal.call(Vec3{.x = west + (column * step), .y = south + (row * step)}, mainMap);
    }

    int32_t next_ = places;
    SecondPress question_;
};

MapRevealer revealer;


constexpr Setting settings[] = {
    {"world_master_key", masterKey, false},
};

/* The next save must not get the rest. */
constexpr Events events = {
    .playEnded =
        [] {
            safeCodes.stop();
            revealer.reset();
        },
};

} // namespace

const Feature secretsFeature = {
    .settings = settings,
    .init = [] { revealer.reset(); },
    .frame =
        [] {
            updateDoors();
            safeCodes.update();
            revealer.update();
        },
    .events = &events,
    .stop = events.playEnded,
};

void secrets::learnSafeCodes() {
    safeCodes.press();
}

void secrets::revealMap() {
    revealer.press();
}
