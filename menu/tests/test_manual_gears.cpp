#include "check.hpp"
#include "fake_traffic.hpp"

#include "vehicle/engine_data.hpp"
#include "vehicle/manual_gears.hpp"
#include "vehicle/vehicle.hpp"

#include <algorithm>
#include <cstring>

/* The gears that the player changes. */

using namespace ol;

namespace {

using Entities = FakeTraffic::Entities;
using Seat = test::Recorded<menu::natives::pedSeat>;
using Health = test::Recorded<natives::entityHealth>;

constexpr float ratios[] = {-4.0F, 4.0F, 2.5F, 1.8F, 1.4F, 1.15F, 1.0F};
int gearsKind;
struct Gears {
    const void *kind = &gearsKind;
    uint8_t unknown[offsetof(GearsHandling, isElectric) - sizeof(void *)] = {};
    uint8_t isElectric = 0;
    uint8_t unknown2[2] = {};
    const float *ratios = ::ratios;
};
static_assert(offsetof(Gears, ratios) == offsetof(GearsHandling, ratios));
Gears gears;

constexpr int32_t room = 4;
template <size_t size> struct Parts {
    struct alignas(8) Entry {
        uint8_t bytes[size];
    };
    Entry *first = entries;
    uint32_t entrySize = size;
    uint32_t most = room;
    uint32_t used = 2;
    uint32_t unknown = 0;
    Entry entries[room] = {};

    void own(int32_t place, uintptr_t vehicle) { std::memcpy(entries[place].bytes + 8, &vehicle, sizeof vehicle); }
};
Parts<0x108> gearboxes;
Parts<0x218> engines;
const void *gearboxList = &gearboxes;
const void *engineList = &engines;
EngineParts engine;

GearboxData &box(int32_t place = 1) {
    return *reinterpret_cast<GearboxData *>(gearboxes.entries[place].bytes);
}

void addGearbox(int32_t place, int32_t car) {
    const uintptr_t object = Entities::object(car);
    const void *const handling = &gears;
    gearboxes.own(place, object);
    std::memcpy(box(place).vehicle, &object, sizeof object);
    std::memcpy(box(place).handling, &handling, sizeof handling);
    box(place).gears = 7;
    box(place).firstForwards = 1;
    box(place).highest = 6;
    box(place).lowest = 0;
    box(place).gear = box(place).wanted = 1;
    box(place).ratio = 10.0F;
    box(place).clutch = 1.0F;
}

void setSpeed(float metres) {
    FakeTraffic::speeds[0] = {.y = metres};
}

/* What the game does after a frame of the menu: it wants a gear, keeps that between its limits, and changes to it. */
int32_t automatic; /* that it would take by itself */
uint32_t drive(uint32_t buttons = 0) {
    const uint32_t hidden = test::frame(buttons);
    box().wanted = std::max(std::min(automatic, box().highest), box().lowest);
    box().gear = box().wanted;
    box().ratio = box().gear == 0 ? -10.0F : 10.0F;
    return hidden;
}

void tap(uint32_t button, uint32_t also = 0) {
    drive(also | button);
    drive(also | button);
    drive(also);
    drive(also);
}

void begin(const char *settings = "") {
    test::start(settings);
    FakeTraffic::use();
    FakeTraffic::addCar(0, 100);
    FakeTraffic::addCar(1, 101);
    FakeTraffic::rides[FakeTraffic::player] = Entities::handle(0);
    Seat::use();
    Health::use();
    Health::result = 200;
    Seat::result = static_cast<uint32_t>(-1);
    gears = {};
    gearboxes = {};
    gearboxes.first = gearboxes.entries;
    engines = {};
    engines.first = engines.entries;
    addGearbox(1, 0);
    addGearbox(2, 1);
    engines.own(3, Entities::object(0));
    const uint32_t one = 1;
    const EngineParts *const first = &engine;
    std::memcpy(engines.entries[3].bytes + offsetof(EngineData, engines), &one, sizeof one);
    std::memcpy(engines.entries[3].bytes + offsetof(EngineData, firstEngine), static_cast<const void *>(&first), sizeof first);
    engine = {};
    engine.most = 700.0F;
    engine.idle = 80.0F;
    engine.revs = 300.0F;
    test::put(menu::addresses::gearboxList, &gearboxList);
    test::put(menu::addresses::engineList, &engineList);
    test::put(menu::addresses::handlingGears, &gearsKind);
    automatic = 1;
    setSpeed(20.0F);
    test::frames(2);
    manualGears::isOn = true;
    drive();
}

} // namespace

TEST(thePlayerChangesTheGears) {
    begin();
    CHECK_EQUAL(box().gear, 1);
    automatic = 5; /* the game would go up */
    drive();
    CHECK_EQUAL(box().gear, 1);
    tap(buttons::padRight);
    CHECK_EQUAL(box().gear, 2);
    tap(buttons::padRight, buttons::r2);
    CHECK_EQUAL(box().gear, 3);
    automatic = 1;
    test::frames(5);
    drive(buttons::r2);
    CHECK_EQUAL(box().gear, 3);
    tap(buttons::padLeft, buttons::r2);
    CHECK_EQUAL(box().gear, 2);
    for (int32_t i = 0; i < 9; i++) {
        tap(buttons::padRight);
    }
    CHECK_EQUAL(box().gear, 6); /* there is no more */
    engine.revs = 100.0F;
    for (int32_t i = 0; i < 9; i++) {
        tap(buttons::padLeft);
    }
    CHECK_EQUAL(box().gear, 1); /* never backwards by a tap */
}

/* A shift in 1.54.0 test 2 was called not done at once, when its frame had an even number. */
TEST(theLogTellsWhatBecameOfAShift) {
    for (int32_t later = 0; later < 4; later++) {
        begin();
        for (int32_t i = 0; i < later; i++) {
            drive();
        }
        const auto has = [](const char *text) {
            return std::ranges::any_of(test::game.host.shared->logLines,
                                       [&](const char *line) { return std::strstr(line, text) != nullptr; });
        };
        tap(buttons::padRight);
        test::frames(3);
        CHECK(has("gears: 1 to 2 of 6"));
        CHECK(has("gears: has 2 after"));
        CHECK(!has("not done"));
    }
}

/* Only the taps are taken from the game. */
TEST(theGameSeesALongPressButNoTap) {
    begin();
    constexpr uint32_t both = buttons::padLeft | buttons::padRight;
    CHECK_EQUAL(drive(buttons::padLeft) & both, buttons::padLeft); /* from its first frame on */
    drive();
    tap(buttons::padRight);
    CHECK_EQUAL(box().gear, 2);
    uint32_t hidden = both;
    for (int32_t i = 0; i < 40; i++) {
        hidden = drive(buttons::padLeft);
    }
    CHECK_EQUAL(hidden & both, 0U);
    drive();
    drive();
    CHECK_EQUAL(box().gear, 2);

    manualGears::isOn = false;
    drive();
    CHECK_EQUAL(drive(buttons::padLeft) & both, 0U);
    drive();
    CHECK_EQUAL(box().gear, 1); /* as the game wants */
}

TEST(l1AndR1CanChangeTheGearsInstead) {
    constexpr uint32_t dpad = buttons::padLeft | buttons::padRight;
    constexpr uint32_t shoulders = buttons::l1 | buttons::r1;
    begin("manual_gears_buttons=1\n");
    CHECK_EQUAL(drive(buttons::r1) & shoulders, buttons::r1);
    drive();
    drive();
    CHECK_EQUAL(box().gear, 2);
    tap(buttons::l1);
    CHECK_EQUAL(box().gear, 1);
    CHECK_EQUAL(drive(buttons::padRight) & dpad, 0U); /* the game's again */
    drive();
    tap(buttons::padRight);
    CHECK_EQUAL(box().gear, 1);
    tap(buttons::r1, buttons::padRight); /* a combination */
    CHECK_EQUAL(box().gear, 1);
    uint32_t hidden = shoulders;
    for (int32_t i = 0; i < 40; i++) {
        hidden = drive(buttons::r1);
    }
    CHECK_EQUAL(hidden & shoulders, 0U); /* held, it does what it does in the game */
    drive();
    drive();
    CHECK_EQUAL(box().gear, 1);
}

TEST(theHandbrakeDoesNotStopAShift) {
    begin();
    tap(buttons::padRight, buttons::r1);
    CHECK_EQUAL(box().gear, 2);
}

namespace {

constexpr uint32_t shoulders = buttons::l1 | buttons::r1;

/* What the game does not see of them after some frames with these buttons. */
uint32_t hiddenAfter(int32_t frames, uint32_t held) {
    uint32_t hidden = 0;
    for (int32_t i = 0; i < frames; i++) {
        hidden = drive(held);
    }
    return hidden & shoulders;
}

} // namespace

TEST(aHeldButtonStaysWithTheGameWhileTheOtherOneShifts) {
    for (const bool isUp : {true, false}) {
        begin("manual_gears_buttons=1\n");
        engine.revs = 100.0F;
        tap(buttons::r1);
        CHECK_EQUAL(box().gear, 2);
        const uint32_t held = isUp ? buttons::l1 : buttons::r1;
        const uint32_t tapped = shoulders & ~held;
        CHECK_EQUAL(hiddenAfter(20, held), 0U);
        for (int32_t i = 0; i < 3; i++) {
            CHECK_EQUAL(hiddenAfter(1, shoulders), tapped); /* from its first frame on */
        }
        CHECK_EQUAL(hiddenAfter(1, held), 0U);
        CHECK_EQUAL(hiddenAfter(1, held), 0U);
        CHECK_EQUAL(box().gear, isUp ? 3 : 1);
        drive();
        drive();
        CHECK_EQUAL(box().gear, isUp ? 3 : 1);
    }
}

/* The other one is tapped before the first one counts as held. */
TEST(aButtonHeldForAMomentStillReachesTheGame) {
    begin("manual_gears_buttons=1\n");
    CHECK_EQUAL(hiddenAfter(3, buttons::l1), buttons::l1);
    CHECK_EQUAL(hiddenAfter(2, shoulders), shoulders);
    hiddenAfter(2, buttons::l1);
    CHECK_EQUAL(box().gear, 2);
    CHECK_EQUAL(hiddenAfter(10, buttons::l1), 0U);
    drive();
    drive();
    CHECK_EQUAL(box().gear, 2);
}

TEST(aPressThatIsNoShiftGoesBackToTheGame) {
    for (const uint32_t other : {buttons::l3, buttons::padUp, buttons::padLeft}) {
        begin("manual_gears_buttons=1\n");
        CHECK_EQUAL(hiddenAfter(2, buttons::l1), buttons::l1);
        CHECK_EQUAL(hiddenAfter(3, buttons::l1 | other), 0U);
        CHECK_EQUAL(hiddenAfter(3, buttons::l1), 0U); /* and stays there */
        drive();
        drive();
        CHECK_EQUAL(box().gear, 1);
        CHECK_EQUAL(hiddenAfter(3, buttons::l1 | other), 0U); /* both in one frame */
        drive();
        CHECK_EQUAL(hiddenAfter(3, shoulders), 0U);
    }
}

TEST(gettingOutGivesAHeldButtonBack) {
    begin("manual_gears_buttons=1\n");
    CHECK_EQUAL(hiddenAfter(2, buttons::l1), buttons::l1);
    FakeTraffic::rides[FakeTraffic::player] = {};
    CHECK_EQUAL(hiddenAfter(3, buttons::l1), 0U);
}

/* The game must not see a press that was for the menu. */
TEST(aPressThatTheMenuUsedStaysHidden) {
    begin("manual_gears_buttons=1\n");
    test::press(test::openCombo);
    CHECK(isMenuOpen());
    drive(buttons::l1);
    drive(buttons::l1 | test::openCombo);
    CHECK(!isMenuOpen());
    const uint32_t before = hiddenAfter(1, buttons::l1);
    CHECK_EQUAL(hiddenAfter(20, buttons::l1), before);
}

/* What the game keeps about somebody who holds their phone. */
bool isPhoneOpen;
uintptr_t taskLists[0x670 / sizeof(uintptr_t)];
void addPhone() {
    constexpr uintptr_t place = 0x658;
    isPhoneOpen = true;
    taskLists[place / sizeof(uintptr_t)] = reinterpret_cast<uintptr_t>(taskLists); /* any place that can be read */
    test::put(menu::addresses::personTasks, +[](uint32_t /*number*/) { return reinterpret_cast<uintptr_t>(taskLists); });
    test::put(menu::addresses::taskFind, +[](uintptr_t first, uintptr_t /*second*/, uint32_t kind, bool /*inBoth*/) {
        return static_cast<uintptr_t>(isPhoneOpen && first == reinterpret_cast<uintptr_t>(taskLists) && kind == 0x162 ? 1 : 0);
    });
}

TEST(thePhoneKeepsItsButtons) {
    constexpr uint32_t both = buttons::padLeft | buttons::padRight;
    begin();
    addPhone();
    drive();
    CHECK_EQUAL(drive(buttons::padRight) & both, 0U);
    drive();
    tap(buttons::padRight);
    tap(buttons::padLeft);
    CHECK_EQUAL(box().gear, 1);
    isPhoneOpen = false;
    drive();
    CHECK_EQUAL(drive(buttons::padRight) & both, buttons::padRight);
    drive();
    drive();
    CHECK_EQUAL(box().gear, 2);
}

TEST(aHeldButtonGoesToThePhoneWhenItOpens) {
    begin("manual_gears_buttons=1\n");
    addPhone();
    isPhoneOpen = false;
    drive();
    CHECK_EQUAL(hiddenAfter(2, buttons::l1), buttons::l1);
    isPhoneOpen = true;
    CHECK_EQUAL(hiddenAfter(3, buttons::l1), 0U);
    drive();
    isPhoneOpen = false;
    drive();
    drive();
    CHECK_EQUAL(box().gear, 1);
}

/* A press that began before the phone was there is no shift either. */
TEST(aPressThatEndsOnThePhoneChangesNoGear) {
    begin();
    addPhone();
    isPhoneOpen = false;
    drive();
    drive(buttons::padRight);
    isPhoneOpen = true;
    drive(buttons::padRight);
    drive();
    isPhoneOpen = false;
    drive();
    drive();
    CHECK_EQUAL(box().gear, 1);
}

TEST(theButtonsOfTheMenuChangeNoGear) {
    begin();
    test::press(test::openCombo);
    CHECK(isMenuOpen());
    drive();
    tap(buttons::padRight);
    CHECK_EQUAL(box().gear, 1);
    test::press(test::openCombo);
    drive();
    CHECK(!isMenuOpen());
    CHECK_EQUAL(box().gear, 1);
}

TEST(aLowerGearIsRefusedWhenTheEngineWouldBreak) {
    begin();
    tap(buttons::padRight);
    tap(buttons::padRight);
    CHECK_EQUAL(box().gear, 3);
    engine.revs = 600.0F; /* times 2.5 / 1.8 */
    tap(buttons::padLeft);
    CHECK_EQUAL(box().gear, 3);
    engine.revs = 480.0F;
    tap(buttons::padLeft);
    CHECK_EQUAL(box().gear, 2);
}

TEST(l2StillGoesBackwardsAndR2ForwardsAgain) {
    begin();
    tap(buttons::padRight);
    setSpeed(1.0F);
    automatic = 0;
    drive(buttons::l2);
    drive(buttons::l2);
    CHECK_EQUAL(box().gear, 0);
    setSpeed(4.0F);
    tap(buttons::padRight, buttons::l2);
    CHECK_EQUAL(box().gear, 0);
    automatic = 1;
    drive(buttons::r2);
    drive(buttons::r2);
    CHECK_EQUAL(box().gear, 1); /* and not the second one */
    automatic = 0;
    setSpeed(20.0F);
    drive(buttons::l2);
    CHECK_EQUAL(box().gear, 1); /* only once it nearly stands */
}

TEST(standingGoesBackToTheFirstGearWhenAsked) {
    begin();
    tap(buttons::padRight);
    tap(buttons::padRight);
    setSpeed(0.0F);
    drive(buttons::r2); /* it starts */
    CHECK_EQUAL(box().gear, 3);
    drive();
    CHECK_EQUAL(box().gear, 1);
    manualGears::startsInFirst = false;
    tap(buttons::padRight);
    drive();
    CHECK_EQUAL(box().gear, 2);
}

/* A good start puts the vehicle into the second gear. */
TEST(followsAGearThatTheGameSetsByItself) {
    begin();
    drive(buttons::r2);
    drive(buttons::r2);
    box().gear = box().wanted = 2;
    drive(buttons::r2);
    CHECK_EQUAL(box().gear, 2);
    drive(buttons::r2);
    CHECK_EQUAL(box().gear, 2);
}

TEST(theGameGetsItsLimitsBack) {
    begin();
    const auto isFree = [](int32_t place) { return box(place).highest == 6 && box(place).lowest == 0; };
    CHECK(!isFree(1));
    CHECK(isFree(2));
    FakeTraffic::rides[FakeTraffic::player] = Entities::handle(1); /* another car */
    drive();
    CHECK(isFree(1) && !isFree(2));
    FakeTraffic::rides[FakeTraffic::player] = {};
    drive();
    CHECK(isFree(1) && isFree(2));
    FakeTraffic::rides[FakeTraffic::player] = Entities::handle(0);
    drive();
    CHECK(!isFree(1));
    Seat::result = 0; /* somebody else drives */
    drive();
    CHECK(isFree(1));
    Seat::result = static_cast<uint32_t>(-1);
    drive();
    CHECK(!isFree(1));
    manualGears::isOn = false;
    drive();
    CHECK(isFree(1));
    manualGears::isOn = true;
    drive();
    manualGears::letGo();
    CHECK(isFree(1));

    /* The place of a car that is gone belongs to another one. */
    drive();
    const uintptr_t other = Entities::object(1);
    std::memcpy(box().vehicle, &other, sizeof other);
    gearboxes.own(1, other);
    box().highest = 4;
    box().lowest = 0;
    drive();
    CHECK_EQUAL(box().highest, 4);
    CHECK_EQUAL(box().lowest, 0);
}

/* It can look odd for a moment while the game changes gears. That does not start anew. */
TEST(aGearboxInTheMiddleOfAChangeIsLeftAsItIs) {
    begin();
    tap(buttons::padRight);
    box().ratio = -3.0F;
    test::frame();
    CHECK_EQUAL(box().highest, 2);
    CHECK_EQUAL(box().lowest, 2);
}

TEST(nothingHappensWithoutGearsToChange) {
    constexpr uint32_t both = buttons::padLeft | buttons::padRight;
    begin();
    manualGears::letGo();
    gears.isElectric = 1;
    CHECK_EQUAL(drive() & both, 0U);
    CHECK_EQUAL(box().highest, 6);
    gears.isElectric = 0;
    box().highest = 90; /* another version of the game keeps something else there */
    CHECK_EQUAL(drive() & both, 0U);
    CHECK_EQUAL(box().highest, 90);
    box().highest = 6;
    gearboxes.entrySize = 0x110;
    test::frames(40);
    test::remove(menu::addresses::gearboxList);
    CHECK_EQUAL(drive() & both, 0U);
}
