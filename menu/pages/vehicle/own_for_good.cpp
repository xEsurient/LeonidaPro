#include "vehicle/own_for_good.hpp"

#include "common/common.hpp"
#include "common/second_press.hpp"
#include "vehicle/standout_script.hpp"

using namespace ol;

/* How the game's script is asked is from OpenLeonidaMenu (MIT). The menu writes nothing into the save itself: it asks the
 * script that has the garages, in the way that the script asks itself. */

namespace {

using owned::Car;
using owned::Cars;

/* --- The script that has the garages ------------------------------------------------------------- */

constexpr uint32_t garageName = 0x472d68eb;
constexpr ScriptObject::Kind garageKind = {.id = 0x2c8cd7bd1508eaf5, .methods = 0xb9};
constexpr ScriptObject::Method countPlaces = {.slot = 0x33, .code = menu::values::garagePlaces, .starts = 0xd93cfb087afaab37};
constexpr ScriptObject::Method countUsed = {.slot = 0x34, .code = menu::values::garageUsed, .starts = 0x0bddb6a7fee096d6};
constexpr ScriptObject::Method removeCar = {.slot = 0x8e, .code = menu::values::garageRemove, .starts = 0x8cb7b6a7bfaa96d6};
constexpr ScriptObject::Method addCar = {.slot = 0x9b, .code = menu::values::garageAdd, .starts = 0x21e8b6a77a0396d6};

/* What says whether a car may be theirs is kept by another object. */
constexpr uint32_t ownerName = 0x0eb4a306;
constexpr ScriptObject::Kind ownerKind = {.id = 0x86b3cc08ce435ca6, .methods = 7};
constexpr uint32_t rulesPlace = 0x18;
constexpr ScriptObject::Kind rulesKind = {.id = 0xca4027c183251116, .methods = 9};
constexpr ScriptObject::Method checkCar = {.slot = 8, .code = menu::values::garageCheck, .starts = 0x5d3eb6a7137c96d6};

constexpr const char *unexpected = "The game's garage is not as expected. Nothing was changed.";

struct Garage {
    ScriptObject itself;
    ScriptObject rules;

    static Garage find() {
        return {.itself = ScriptObject::service(garageName, garageKind),
                .rules = ScriptObject::service(ownerName, ownerKind).member(rulesPlace, rulesKind)};
    }

    /* All of it, also for a part of the work, as a script that differs in one place may differ in others. */
    [[nodiscard]] bool isAsExpected() const {
        return itself.has(countPlaces) && itself.has(countUsed) && itself.has(removeCar) && itself.has(addCar) &&
               rules.has(checkCar);
    }

    [[nodiscard]] bool isReady() const { return itself.isReady() && rules.isReady(); }

    /* Where the program of both begins, or 0. */
    [[nodiscard]] uintptr_t code() const {
        const uintptr_t check = rules.codeAddress(checkCar);
        return check != 0 ? check - menu::values::garageCheck.get() : 0;
    }
};

/* --- What the menu added ------------------------------------------------------------------------- */

/* The id and the name of each, the newest first. The game gives every car an id of its own. */
constexpr int32_t mostAdded = 16;
constexpr int32_t numbersOfOne = 2;
uint32_t addedNumbers[mostAdded * numbersOfOne];

void remember(const Car &car) {
    for (int32_t i = count(addedNumbers) - 1; i >= numbersOfOne; i--) {
        addedNumbers[i] = addedNumbers[i - numbersOfOne];
    }
    addedNumbers[0] = car.id;
    addedNumbers[1] = car.nameKey;
}

const Car *findCar(const Cars &cars, uint32_t id, uint32_t nameKey) {
    for (const Car &car : cars) {
        if (id != 0 && car.id == id && car.nameKey == nameKey) {
            return &car;
        }
    }
    return nullptr;
}

/* The newest that they still own, or one with id 0. */
Car lastAdded(const Cars &cars) {
    for (int32_t i = 0; i < count(addedNumbers); i += numbersOfOne) {
        if (const Car *const car = findCar(cars, addedNumbers[i], addedNumbers[i + 1])) {
            return *car;
        }
    }
    return {};
}

/* --- The work ------------------------------------------------------------------------------------ */

enum class Work : uint8_t { None, Add, Remove };
enum class Step : uint8_t { Ask, Watch };

Work work;
Step step;
uint32_t since;      /* a paced frame */
Vehicle wanted;      /* the car to add */
Car chosen;          /* the one to remove, or the name of the one to add */
Cars before;         /* what they owned */
const char *failure; /* what the task after the script found */

Vehicle keptByGame;       /* the one that the game refused as it keeps it for itself */
bool isStandoutWanted;    /* the player knows that, and wants it all the same */
bool mayBeChanged = true; /* the game's script, also by a menu that was there before */

SecondPress addPress;
SecondPress removePress;

void begin(Work which) {
    work = which;
    step = Step::Ask;
    since = pacedFrames();
    failure = nullptr;
}

/* The game's script is as it was again. If there is none now, this is for a later frame. */
void putScriptBack() {
    if (mayBeChanged && areKnown(needs<ownForGoodNeeds>)) {
        mayBeChanged = !standout::putBack(Garage::find().code());
    }
}

void end(const char *text) {
    work = Work::None;
    putScriptBack();
    char line[200];
    log(TextWriter(line).append("own: ", text).text());
    showHelp(text);
}

const char *wordFor(const Car &car) {
    const char *const name = owned::nameOf(car);
    return name ? name : "car";
}

const char *reasonToWait() {
    if (work != Work::None) {
        return "Wait until the last car is done.";
    }
    if (Player::current().wantedLevel() > 0) {
        return "Lose the police first.";
    }
    if (isMissionOn() || isAnyMissionRunning()) {
        return "Not during a mission.";
    }
    return nullptr;
}

const char *reasonAgainst(const Vehicle &vehicle) {
    if (!vehicle) {
        return "Get in the car first.";
    }
    const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(vehicle.model()));
    if (!info || info->textKey == 0 || !isForRoads(vehicle)) {
        return "The game's garage has no place for this kind of vehicle.";
    }
    return nullptr;
}

constexpr uint32_t allowed = 0; /* what the game answers for a usual car */

/* The other answers are for cars that the game keeps for itself. */
const char *reasonFrom(uint32_t answer) {
    switch (answer) {
    case allowed:
        return nullptr;
    case 1:
        return "It is too broken. Repair it first.";
    case 2:
        return "It is theirs already.";
    case 5:
    case 6:
        return "It has a tracker. Remove that first.";
    default:
        return standout::isPossible() ? nullptr : "The game does not let them own this car.";
    }
}

/* Only questions to the game. Returns nullptr when nothing speaks against it, or only that the game keeps it for itself. */
const char *askGame(const Garage &garage, const Vehicle &vehicle, bool &isStandout) {
    constexpr uint64_t rulesOfShops = 0x2a9;
    constexpr int32_t leastFree = 2; /* the script goes another way for the last place, which was not looked at in full */
    const Handle handle = vehicle.handle();
    const uint64_t question[] = {handle.lo, handle.hi, rulesOfShops, 0};
    uint64_t answer = 0;
    uint64_t places = 0;
    uint64_t used = 0;
    if (!garage.rules.call(checkCar, question, &answer) || !garage.itself.call(countPlaces, {}, &places) ||
        !garage.itself.call(countUsed, {}, &used)) {
        return unexpected;
    }
    const auto all = static_cast<int32_t>(places);
    const auto taken = static_cast<int32_t>(used);
    char text[96];
    log(TextWriter(text).append("own: the game answers ", static_cast<int32_t>(answer), ", ", taken, " of ", all, " places taken, ")
            .append(before.size(), " cars").text());
    if (const char *const reason = reasonFrom(static_cast<uint32_t>(answer))) {
        return reason;
    }
    isStandout = static_cast<uint32_t>(answer) != allowed;
    if (all < 1 || all > Car::most || taken < 0 || taken > before.size()) {
        return unexpected;
    }
    if (all - taken < leastFree || before.isFull()) {
        return "Their garage needs two free places. Sell a car first.";
    }
    const auto item = menu::natives::vehicleItem.call<uint32_t>(vehicle);
    if (item == 0 || menu::natives::itemVariant.call<uint32_t>(item) == 0) {
        return "The game cannot save the look of this car.";
    }
    return nullptr;
}

/* What the script gives itself, too. */
void add(const Garage &garage) {
    constexpr uint64_t reason = 0x59f0b5b9;
    const Handle handle = wanted.handle();
    const uint64_t arguments[] = {
        handle.lo, handle.hi, 0,      0,    /* which garage and place: the script chooses */
        0,         1,         0,      1, 1, /* tells the player */
        1,                                  /* keeps the plate */
        0,         0,         reason,
    };
    log(garage.itself.call(addCar, arguments) ? "own: the script added it" : "own: the script did NOT come to its end");
}

const char *startAdding(const Garage &garage) {
    if (currentVehicle() != wanted) {
        return "Stay in the car until it is yours.";
    }
    bool isStandout = false;
    const char *reason = reasonAgainst(wanted);
    reason = reason ? reason : askGame(garage, wanted, isStandout);
    if (reason) {
        return reason;
    }
    if (isStandout) {
        if (!isStandoutWanted) {
            keptByGame = wanted;
            return "The game keeps this car for itself. To take it all the same, choose this again.";
        }
        if (!standout::allow(garage.code())) {
            return unexpected;
        }
        mayBeChanged = true; /* until end(), as the game answers the script later */
        log("own: one that the game keeps for itself, the script is changed for it");
    }
    add(garage);
    return nullptr;
}

const char *startRemoving(const Garage &garage) {
    constexpr uint64_t byPlayer = 2;
    if (!findCar(before, chosen.id, chosen.nameKey)) {
        return "It is not theirs any more.";
    }
    const uint64_t arguments[] = {chosen.id, byPlayer};
    uint64_t isGone = 0;
    const bool isDone = garage.itself.call(removeCar, arguments, &isGone);
    char text[64];
    log(TextWriter(text).append("own: the script ", isDone ? "removed it, " : "did NOT come to its end, ", static_cast<int32_t>(isGone)).text());
    return nullptr;
}

/* Right after the game's script, as only there one can ask another one. It happens once. */
void askScript() {
    if (work == Work::None || step != Step::Ask || failure) {
        return;
    }
    const Garage garage = Garage::find();
    if (!garage.isAsExpected() || !owned::readCars(before)) {
        failure = unexpected;
        return;
    }
    if (!garage.isReady()) {
        return; /* frame() gives up after a while */
    }
    putScriptBack(); /* or the game would allow every car */
    if (mayBeChanged) {
        failure = unexpected;
        return;
    }
    step = Step::Watch;
    since = pacedFrames();
    failure = work == Work::Add ? startAdding(garage) : startRemoving(garage);
}

/* It only counts when it is the one thing that changed, so that the menu never removes a car that it did not add. */
void lookForNewOne(const Cars &now) {
    for (const Car &old : before) {
        if (!findCar(now, old.id, old.nameKey)) {
            return;
        }
    }
    for (const Car &car : now) {
        if (now.size() == before.size() + 1 && car.nameKey == chosen.nameKey && !findCar(before, car.id, car.nameKey)) {
            remember(car);
            char text[128];
            end(TextWriter(text).append("The ", wordFor(car), " is yours now. Save by hand when all is well.").text());
            return;
        }
    }
}

void watch() {
    static Cars now;
    if (!owned::readCars(now)) {
        return;
    }
    if (work == Work::Add) {
        lookForNewOne(now);
    } else if (!findCar(now, chosen.id, chosen.nameKey)) {
        char text[96];
        end(TextWriter(text).append("The ", wordFor(chosen), " is not yours any more.").text());
    }
}

void frame() {
    constexpr uint32_t patience[] = {60, 300}; /* paced frames for each step */
    constexpr uint32_t framesBetween = 30;
    if (work == Work::None) {
        if (frameNumber() % framesBetween == 0) {
            putScriptBack();
        }
        return;
    }
    if (failure) {
        end(failure);
        return;
    }
    if (step == Step::Ask) {
        runAfterScript(askScript);
    } else {
        watch();
    }
    if (work != Work::None && pacedFrames() - since > patience[static_cast<int32_t>(step)]) {
        end(step == Step::Ask      ? "The game's script cannot be asked now. Nothing was changed."
            : work == Work::Add ? "The game did not add it. Look at the list before you save."
                                : "The game did not remove it.");
    }
}

/* --- The rows ------------------------------------------------------------------------------------ */

void askToAdd() {
    const Vehicle vehicle = currentVehicle();
    const char *reason = reasonToWait();
    reason = reason ? reason : reasonAgainst(vehicle);
    if (reason) {
        showHelp(reason);
        return;
    }
    const VehicleInfo &info = *infoOf(static_cast<VehicleModel>(vehicle.model()));
    const bool isStandout = vehicle == keptByGame;
    char text[240];
    TextWriter(text).append(isStandout ? "One of a kind: it may lose its parts and its plate. " : "",
                            "This changes your save. Make a save by hand first! Then press again, and the ", ol::nameOf(info),
                            " is yours for good.");
    if (addPress.confirms(text)) {
        wanted = vehicle;
        isStandoutWanted = isStandout;
        chosen = {.nameKey = info.textKey};
        begin(Work::Add);
    }
}

void askToRemove() {
    static Cars cars;
    const char *reason = reasonToWait();
    if (!reason && currentVehicle()) {
        reason = "Get out of the car first.";
    }
    const Car car = !reason && owned::readCars(cars) ? lastAdded(cars) : Car();
    if (!reason && car.id == 0) {
        reason = "They own no car that this menu added.";
    }
    if (reason) {
        showHelp(reason);
        return;
    }
    char text[200];
    TextWriter(text).append("This changes your save. Make a save by hand first! Then press again, and the ", wordFor(car),
                            " is gone from their garage.");
    if (removePress.confirms(text)) {
        chosen = car;
        begin(Work::Remove);
    }
}

void forget() {
    work = Work::None;
    failure = nullptr;
    wanted = keptByGame = {};
    isStandoutWanted = false;
    addPress = removePress = {};
}

void stop() {
    forget();
    putScriptBack();
}

const Setting settings[] = {
    {"cars_added_for_good", addedNumbers},
};

constexpr Events events = {.playEnded = forget};

constexpr Item items[] = {
    Section("Keep a car for good"),
    Action("Make this car yours for good", askToAdd)
        .icon(icons::carKey)
        .foundBy("own keep stolen buy standout one of a kind")
        .needs(needs<ownForGoodNeeds>)
        .about("The one you sit in joins their real cars, with its look. Save by hand first: it changes your save."),
    Action("Take back the last car made yours", askToRemove)
        .icon(icons::cross)
        .foundBy("remove own give up")
        .needs(needs<ownForGoodNeeds>)
        .about("Only cars that the row above added, the newest first. Never one that you bought."),
};

} // namespace

constexpr List<const Item> ownForGoodRows = items;

const Feature ownForGoodFeature = {.settings = settings, .init = forget, .frame = frame, .events = &events, .stop = stop};
