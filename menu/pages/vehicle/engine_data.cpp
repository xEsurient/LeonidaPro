#include "vehicle/engine_data.hpp"

#include "common/common.hpp"
#include "vehicle/handling.hpp"

using namespace ol;

/* The game has a list of all engines and one of all gearboxes, with room for 300 each. An entry has the object of its vehicle, so
 * nothing has to be called to find it. Its own needles and engine sounds use the same numbers. */

namespace {

/* How one of these lists starts. The entries follow it. */
struct PartList {
    uintptr_t entries;
    uint32_t entrySize;
    uint32_t room;
    uint32_t used;
};

constexpr uintptr_t vehicleField = 8; /* of an entry. The lowest bits say something else */
constexpr uintptr_t otherBits = 15;

uintptr_t vehicleIn(uintptr_t entry) {
    return memory::read<uintptr_t>(entry + vehicleField) & ~otherBits;
}

/* Remembers where the entry of the last vehicle is. */
class PartFinder {
  public:
    constexpr PartFinder(AddressId list, uint32_t entrySize) : list_(list), entrySize_(entrySize) {}

    [[nodiscard]] bool isKnown() const { return list_.isKnown(); }

    /* Or 0. */
    uintptr_t find(uintptr_t object) {
        constexpr uint32_t framesBetween = 30; /* a new vehicle may not have it yet */
        if (object == 0) {
            return 0;
        }
        if (object == object_ && entry_ && vehicleIn(entry_) == object) {
            return entry_;
        }
        if (object == object_ && !entry_ && frameNumber() - frame_ < framesBetween) {
            return 0;
        }
        object_ = object;
        frame_ = frameNumber();
        entry_ = search(object);
        return entry_;
    }

  private:
    [[nodiscard]] uintptr_t search(uintptr_t object) const {
        constexpr uint32_t mostRoom = 2000;
        const uintptr_t address = memory::readPointer(list_.get());
        const auto list = address ? memory::read<PartList>(address) : PartList{};
        const bool isList = list.entrySize == entrySize_ && list.room > 0 && list.room <= mostRoom && list.used <= list.room &&
                            memory::isReadable(list.entries, static_cast<size_t>(list.room) * entrySize_);
        for (uint32_t i = 0; isList && i < list.room; i++) {
            const uintptr_t entry = list.entries + (static_cast<uintptr_t>(i) * entrySize_);
            if (vehicleIn(entry) == object) {
                return entry;
            }
        }
        return 0;
    }

    AddressId list_;
    uint32_t entrySize_;
    uintptr_t object_ = 0;
    uintptr_t entry_ = 0;
    uint32_t frame_ = 0;
};

PartFinder engineFinder(menu::addresses::engineList, 0x218);
PartFinder gearboxFinder(menu::addresses::gearboxList, 0x108);

/* False for what is not a number. */
bool isBetween(float value, float least, float most) {
    return value >= least && value <= most;
}

constexpr float aMinute = 60.0F / (360.0F * degree); /* from radians per second */

/* Returns the revs a minute that the game never goes below while the engine is on. */
float readRevs(const Vehicle &vehicle, Dashboard &board) {
    constexpr uint32_t mostEngines = 8;
    constexpr float slowest = 50.0F; /* radians per second, for the fastest that an engine goes: helicopters have 210 */
    constexpr float fastest = 3000.0F;
    const uintptr_t data = enginesOf(vehicle);
    const uint32_t engines = data ? memory::read<uint32_t>(data + offsetof(EngineData, engines)) : 0;
    const uintptr_t first =
        engines > 0 && engines <= mostEngines ? memory::readPointer(data + offsetof(EngineData, firstEngine)) : 0;
    if (!first) {
        return 0.0F;
    }
    const auto engine = memory::read<EngineParts>(first);
    if (!isBetween(engine.most, slowest, fastest) || !isBetween(engine.idle, 0.0F, engine.most * 0.7F) ||
        !isBetween(engine.revs, -1.0F, engine.most * 1.5F)) {
        return 0.0F;
    }
    board.hasRevs = true;
    board.revs = clamp(engine.revs, 0.0F, engine.most) * aMinute;
    board.told = board.revs;
    board.most = engine.most * aMinute;
    return engine.idle * aMinute;
}

/* The game never lets an engine go slower than its idle speed, not even an electric one, where it is what the car has at 110 km/h.
 * Below it the motor is as fast as the wheels turn it: the game makes the gears so that the last one reaches the top speed with the
 * most revs. From a little above on it is what the game says, and in between a bit of both, so it never jumps: wheels that spin are
 * faster than the car. */
void readMotor(const Gearbox &box, float idle, float speed, Dashboard &board) {
    constexpr float mixed = 0.15F; /* of the idle speed */
    const float top = topSpeedIn(box.handling);
    const float ratio = box.between(box.data.gear, box.data.gears - 1);
    if (!board.hasRevs || idle <= 0.0F || top <= 0.0F || ratio <= 0.0F) {
        return;
    }
    const float turned = clamp(board.most * ratio * speed / top, 0.0F, board.told); /* 0 while it is off */
    board.revs = turned + ((board.told - turned) * clamp((board.told - idle) / (idle * mixed), 0.0F, 1.0F));
}

void readGear(const Vehicle &vehicle, float speed, float idle, Dashboard &board) {
    constexpr float open = 0.05F;
    constexpr float standing = 0.7F; /* metres per second */
    const Gearbox box = gearboxOf(vehicle);
    if (!box.place) {
        return;
    }
    const bool isBackwards = box.data.gear < box.data.firstForwards;
    board.hasGear = true;
    board.gears = box.forwards();
    board.isElectric = box.isElectric;
    if (box.isElectric) {
        board.gear = isBackwards ? Dashboard::reverse : Dashboard::drive;
        readMotor(box, idle, speed, board);
        return;
    }
    board.gear = isBackwards ? Dashboard::reverse : box.data.gear - box.data.firstForwards + 1;
    /* The game has no neutral: it opens the clutch and stays in the first gear, or the one for backwards. */
    if (box.data.clutch < open && speed < standing && box.data.gear <= box.data.firstForwards) {
        board.gear = Dashboard::neutral;
    }
}

} // namespace

float Gearbox::between(int32_t gear, int32_t other) const {
    constexpr float least = 0.05F;
    constexpr float most = 50.0F;
    const uintptr_t ratios = memory::readPointer(handling + offsetof(GearsHandling, ratios));
    if (!ratios) {
        return 0.0F;
    }
    const auto ratioIn = [&](int32_t which) { return memory::read<float>(ratios + (static_cast<uintptr_t>(which) * sizeof(float))); };
    const float now = ratioIn(gear);
    const float then = ratioIn(other);
    const float ratio = (now < 0.0F ? -now : now) / then;
    return isBetween(then, least, most) && isBetween(ratio, least, most) ? ratio : 0.0F;
}

Gearbox gearboxOf(const Vehicle &vehicle) {
    constexpr int32_t mostGears = 16;
    if (!gearboxFinder.isKnown() || !menu::addresses::handlingGears.isKnown() ||
        (infoOf(static_cast<VehicleModel>(vehicle.model())) && !isForRoads(vehicle))) {
        return {};
    }
    const uintptr_t object = vehicle.object();
    const uintptr_t place = gearboxFinder.find(object);
    const uintptr_t handling = place ? memory::readPointer(place + offsetof(GearboxData, handling)) : 0;
    if (!handling || memory::read<uintptr_t>(place + offsetof(GearboxData, vehicle)) != object ||
        memory::read<uintptr_t>(handling) != menu::addresses::handlingGears.get()) {
        return {};
    }
    const Gearbox box = {.place = place,
                         .handling = handling,
                         .isElectric = memory::read<uint8_t>(handling + offsetof(GearsHandling, isElectric)) == 1,
                         .data = memory::read<GearboxData>(place)};
    const GearboxData &data = box.data;
    if (data.firstForwards < 0 || data.firstForwards > 2 || data.gears > mostGears || box.forwards() < (box.isElectric ? 1 : 2) ||
        data.gear < 0 || data.gear >= data.gears || !isBetween(data.clutch, 0.0F, 1.01F)) {
        return {};
    }
    const bool isRight = data.gear < data.firstForwards ? data.ratio <= 0.0F : data.ratio >= 0.0F;
    return isRight ? box : Gearbox();
}

float revsOf(const Vehicle &vehicle) {
    Dashboard board;
    readRevs(vehicle, board);
    return board.hasRevs ? board.revs / board.most : -1.0F;
}

/* The function is for a version whose list is not known. */
uintptr_t enginesOf(const Vehicle &vehicle) {
    return engineFinder.isKnown() ? engineFinder.find(vehicle.object()) : dataOf(vehicle, menu::addresses::vehicleEngines);
}

Dashboard dashboardOf(const Vehicle &vehicle, float speed) {
    Dashboard board;
    const float idle = readRevs(vehicle, board);
    readGear(vehicle, speed, idle, board);
    return board;
}
