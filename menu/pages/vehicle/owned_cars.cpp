#include "vehicle/owned_cars.hpp"

using namespace ol;

namespace owned {

namespace {

/* --- The list of the cars ----------------------------------------------------------------------- */

struct ListHeader {
    uintptr_t cars;
    uint32_t stride;
    uint32_t room;
    uint32_t count;
};

struct CarData {
    uint8_t unknown1[0x38];
    uintptr_t definition;
    uint8_t unknown2[0x18];
    uint32_t user;
    uint32_t id;
    uint8_t unknown3[0x10];
    uint32_t garage; /* or 0 while it is in none */
    uint8_t unknown4[0x14];
};

static_assert(offsetof(CarData, definition) == 0x38 && offsetof(CarData, user) == 0x58, "a car must match the game");
static_assert(offsetof(CarData, garage) == 0x70 && sizeof(CarData) == 0x88, "a car must match the game");

constexpr uintptr_t definitionName = 0x8;
constexpr uint32_t nobody = 0xffffffff; /* the user of one that they lost */

/* --- The marks of the map ------------------------------------------------------------------------ */

struct MarkPool {
    uintptr_t slots;
    uint32_t stride;
    uint32_t size;
    uint8_t unknown[0x10];
    uintptr_t tags;
    uint32_t inUse; /* the bits of a tag that are set then */
};

static_assert(offsetof(MarkPool, tags) == 0x20 && offsetof(MarkPool, inUse) == 0x28, "the marks must match the game");

constexpr uint32_t markStride = 0x150;
constexpr uintptr_t markStyle = 0x88;
constexpr uintptr_t markPosition = 0xd0;
constexpr uintptr_t markNumber = 0x140;
constexpr uintptr_t markIsRemoved = 0x14a; /* it will be gone soon */
constexpr uint32_t ownCarStyle = 0xd5287ecc;

/* --- The memory of the scripts -------------------------------------------------------------------- */

struct ScriptMemory {
    uintptr_t start = 0;
    uint64_t size = 0;

    static ScriptMemory find() {
        constexpr uint64_t most = 0x4000000;
        const uintptr_t start = memory::readPointer(menu::addresses::scriptMemory.get());
        const auto size = memory::read<uint64_t>(menu::addresses::scriptMemorySize.get());
        if (start == 0 || start % sizeof(uint64_t) != 0 || size > most) {
            return {};
        }
        return {.start = start, .size = size};
    }

    [[nodiscard]] bool canHave(uintptr_t object, uint64_t itsSize) const {
        return object >= start && itsSize <= size && object - start <= size - itsSize && object % sizeof(uint64_t) == 0;
    }
};

/* The game's id for the class of a script's object, the same in every version, or 0. */
uint64_t classOf(uintptr_t object) {
    constexpr uintptr_t classId = 0x10;
    const uintptr_t itsClass = memory::readPointer(object);
    return itsClass != 0 && itsClass % sizeof(uint64_t) == 0 ? memory::read<uint64_t>(itsClass + classId) : 0;
}

/* What a script knows about a car in use, also while it is far away: the user, some more, the id, and further on the
 * position. */
constexpr uintptr_t usedCarPosition = 0xa0;

/* The scripts that make the marks on the map have two more lists of those cars: {position, heading, id} and
 * {id, -1, id, 0, position}. That position is exactly the one of the mark, also where the one above is an older one. */
constexpr uintptr_t markedBeforeId = 0x10; /* from the position to the word with the id */
constexpr uintptr_t markedAfterId = 0x8;

/* The script that delivers counts the free ones of the day, and so does what it saves of itself. */
constexpr uint64_t deliveryClass = 0x2051f5e3c2e1b958;
constexpr uintptr_t deliverySaved = 0x28;
constexpr uintptr_t deliveryStateField = 0x68;
constexpr uintptr_t deliveryCount = 0x110;
constexpr uint64_t deliverySize = deliveryCount + sizeof(uint32_t);
constexpr uint64_t savedClass = 0x56363ce79c66fa4c;
constexpr uintptr_t savedDelivery = 0x18;
constexpr uint64_t savedSize = savedDelivery + sizeof(uintptr_t);

/* Cheap things first, as this is asked for many places. Most of them are something else, whose numbers are no pointers, so
 * they are only compared: readPointer() would tell the log about each one. */
bool isDelivery(const ScriptMemory &scripts, uintptr_t object) {
    if (!scripts.canHave(object, deliverySize)) {
        return false;
    }
    const auto saved = memory::read<uint64_t>(object + deliverySaved);
    return scripts.canHave(saved, savedSize) && memory::read<uint64_t>(saved + savedDelivery) == object &&
           classOf(object) == deliveryClass && classOf(saved) == savedClass;
}

/* What the phone tells the script. */
struct Order {
    uint32_t car;
    uint32_t user;
    VehicleModel model;
    uint8_t options[8];
    uint32_t price; /* 0 for a free one */
    uint32_t unknown;
};

static_assert(sizeof(Order) == 0x20, "the order must match the game");

struct Seen {
    uint32_t mark;
    uint32_t nameKey;
};
FixedList<Seen, mostMarks> seen;

} // namespace

bool readCars(Cars &cars) {
    constexpr uint32_t mostRoom = 0x400;
    cars.clear();
    const auto list = memory::read<ListHeader>(memory::readPointer(menu::addresses::ownedVehicles.get()));
    if (list.cars == 0 || list.stride != sizeof(CarData) || list.room > mostRoom || list.count > list.room) {
        return false;
    }
    for (uint32_t i = 0; i < list.count && !cars.isFull(); i++) {
        const auto data = memory::read<CarData>(list.cars + (i * sizeof(CarData)));
        if (data.id == 0 || data.user == nobody || data.definition == 0 || data.definition % sizeof(uint64_t) != 0) {
            continue;
        }
        cars.add({.id = data.id,
                  .nameKey = memory::read<uint32_t>(data.definition + definitionName),
                  .user = data.user,
                  .isInGarage = data.garage != 0});
    }
    return true;
}

const VehicleInfo *infoOf(const Car &car) {
    for (const VehicleInfo &info : allVehicles()) {
        if (car.nameKey != 0 && info.textKey == car.nameKey) {
            return &info;
        }
    }
    return nullptr;
}

const char *nameOf(const Car &car) {
    const VehicleInfo *const info = infoOf(car);
    return info ? ol::nameOf(*info) : gameText(car.nameKey);
}

bool readMarks(Marks &marks) {
    constexpr uint32_t mostSlots = 0x2000;
    constexpr uint32_t atOnce = 64;
    marks.clear();
    const auto pool = memory::read<MarkPool>(memory::readPointer(menu::addresses::mapMarks.get()));
    if (pool.slots == 0 || pool.tags == 0 || pool.stride != markStride || pool.size > mostSlots || pool.inUse == 0) {
        return false;
    }
    uint32_t tags[atOnce];
    for (uint32_t slot = 0; slot < pool.size; slot++) {
        if (slot % atOnce == 0) {
            const uint32_t left = pool.size - slot;
            memory::readBytes(pool.tags + (slot * sizeof(uint32_t)), tags,
                              (left < atOnce ? left : atOnce) * sizeof(uint32_t));
        }
        if ((tags[slot % atOnce] & pool.inUse) != pool.inUse) {
            continue;
        }
        const uintptr_t mark = pool.slots + (static_cast<uintptr_t>(slot) * markStride);
        if (memory::read<uint32_t>(mark + markStyle) == ownCarStyle && memory::read<uint8_t>(mark + markIsRemoved) == 0) {
            marks.add({.number = memory::read<uint32_t>(mark + markNumber),
                       .position = memory::read<Vec3>(mark + markPosition)});
        }
    }
    return true;
}

void rememberSeen(uint32_t mark, uint32_t nameKey) {
    for (Seen &one : seen) {
        if (one.mark == mark) {
            one.nameKey = nameKey;
            return;
        }
    }
    if (seen.isFull()) {
        seen.remove(0);
    }
    seen.add({.mark = mark, .nameKey = nameKey});
}

uint32_t seenAt(uint32_t mark) {
    for (const Seen &one : seen) {
        if (one.mark == mark) {
            return one.nameKey;
        }
    }
    return 0;
}

void forgetSeen() {
    seen.clear();
}

/* --- The search -------------------------------------------------------------------------------- */

void ScriptSearch::start() {
    readCars(cars_);
    readMarks(marks_);
    places_.clear();
    delivery_ = delivery();
    searched_ = 0;
    before_ = 0;
    isRunning_ = true;
}

/* A quarter of a megabyte in each frame: it has about 13 of them, so this takes a second or two. */
void ScriptSearch::update() {
    constexpr int32_t wordsAtOnce = 0x200;
    constexpr int32_t partsInFrame = 64;
    if (!isRunning_) {
        return;
    }
    const ScriptMemory scripts = ScriptMemory::find();
    uint64_t words[wordsAtOnce];
    for (int32_t i = 0; i < partsInFrame; i++) {
        const uintptr_t start = scripts.start + searched_;
        if (searched_ + sizeof words > scripts.size || !memory::readBytes(start, words, sizeof words)) {
            isRunning_ = false;
            return;
        }
        look(start, words, wordsAtOnce);
        searched_ += sizeof words;
    }
}

void ScriptSearch::look(uintptr_t start, const uint64_t *words, int32_t count) {
    constexpr uint32_t idShift = 32;
    const ScriptMemory scripts = ScriptMemory::find();
    for (int32_t i = 0; i < count; i++) {
        const uint64_t user = before_;
        const uint64_t word = words[i];
        const uintptr_t address = start + (static_cast<uintptr_t>(i) * sizeof word);
        before_ = word;
        if (user == jason || user == lucia) {
            for (const Car &car : cars_) {
                if (car.user == user && word >> idShift == car.id) {
                    places_.add({.id = car.id,
                                 .position = memory::read<Vec3>(address - sizeof word + usedCarPosition)});
                }
            }
        }
        lookForMarked(address, user, word);
        if (delivery_ == 0 && scripts.canHave(word, savedSize) && isDelivery(scripts, address - deliverySaved)) {
            delivery_ = address - deliverySaved;
        }
    }
}

/* The ids are in many other places too, so only what is at a mark counts. */
void ScriptSearch::lookForMarked(uintptr_t address, uint64_t before, uint64_t word) {
    constexpr uint32_t idShift = 32;
    constexpr uint64_t nothing = 0xffffffffULL << idShift;
    const auto high = static_cast<uint32_t>(word >> idShift);
    if (high == 0 && before != (nothing | word)) {
        return;
    }
    const uint32_t id = high != 0 ? high : static_cast<uint32_t>(word);
    for (const Car &car : cars_) {
        if (car.id != id) {
            continue;
        }
        const auto position = memory::read<Vec3>(high != 0 ? address - markedBeforeId : address + markedAfterId);
        if (isAtMark(position)) {
            places_.add({.id = id, .position = position});
        }
    }
}

bool ScriptSearch::isAtMark(const Vec3 &position) const {
    constexpr float same = 1.5F; /* metres */
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Mark &mark : marks_) {
        if (mark.position.distanceSquared(position) < same * same) {
            return true;
        }
    }
    return false;
}

uint32_t ScriptSearch::carAt(const Vec3 &position) const {
    constexpr float reach = 10.0F; /* metres */
    float closest = reach * reach;
    uint32_t found = 0;
    for (const Place &place : places_) {
        const float distance = place.position.distanceSquared(position);
        if (distance <= closest) {
            closest = distance;
            found = place.id;
        }
    }
    return found;
}

float ScriptSearch::distanceSquared(uint32_t id, const Vec3 &position) const {
    float closest = 1e12F;
    for (const Place &place : places_) {
        const float distance = place.position.distanceSquared(position);
        if (place.id == id && distance < closest) {
            closest = distance;
        }
    }
    return closest;
}

uintptr_t ScriptSearch::delivery() const {
    return delivery_ != 0 && isDelivery(ScriptMemory::find(), delivery_) ? delivery_ : 0;
}

/* --- Having one brought -------------------------------------------------------------------------- */

DeliveryState deliveryState(uintptr_t delivery) {
    constexpr uint32_t isDelivering = 0x2;
    return {.isBusy = (memory::read<uint32_t>(delivery + deliveryStateField) & isDelivering) != 0,
            .freeOnes = memory::read<uint32_t>(delivery + deliveryCount)};
}

/* The game copies it into its queue of events, which any thread may do. */
void sendOrder(const Car &car, VehicleModel model) {
    constexpr uint32_t orderEvent = 0x8ae82c70;
    const Order order = {.car = car.id, .user = car.user, .model = model, .options = {}, .price = 0, .unknown = 0};
    auto *const tell = menu::addresses::scriptEvent.function<void(uint32_t event, const void *data, uint32_t size)>();
    if (tell != nullptr) {
        tell(orderEvent, &order, sizeof order);
    }
}

} // namespace owned
