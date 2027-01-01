#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_missions.hpp"
#include "fake_natives.hpp"
#include "fake_script_objects.hpp"
#include "recorded.hpp"
#include "vehicle/own_for_good.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cstring>
#include <memory>
#include <vector>

using namespace ol;

/* Making the car that the player sits in one of theirs, for good. */

namespace {

using Objects = fake::ScriptObjects;
using Wanted = test::Recorded<natives::wantedLevel>;
using CarItem = test::Recorded<menu::natives::vehicleItem>;
using Variant = test::Recorded<menu::natives::itemVariant>;
using Entities = test::FakeEntities<1>;

constexpr const char *addRow = "Make this car yours for good";
constexpr const char *removeRow = "Take back the last car made yours";
constexpr uint32_t newId = 900;
constexpr uint32_t addPlace = 0x400;
constexpr ScriptObject::Kind garageKind = {.id = 0x2c8cd7bd1508eaf5, .methods = 0xb9};
constexpr ScriptObject::Kind ownerKind = {.id = 0x86b3cc08ce435ca6, .methods = 7};
constexpr ScriptObject::Kind rulesKind = {.id = 0xca4027c183251116, .methods = 9};

struct ListHeader {
    const void *cars;
    uint32_t stride;
    uint32_t room;
    uint32_t count;
};
alignas(8) uint8_t carData[48][0x88];
alignas(8) uint8_t definitions[48][0x10];
ListHeader carList;
const ListHeader *carListPointer = &carList;

/* No car is on the map. */
struct MarkPool {
    const void *slots;
    uint32_t stride;
    uint32_t size;
    uint8_t unknown[0x10];
    const void *tags;
    uint32_t inUse;
};
alignas(8) uint8_t markSlot[0x150];
uint32_t markTag;
const MarkPool markPool = {.slots = markSlot, .stride = 0x150, .size = 1, .unknown = {}, .tags = &markTag, .inUse = 0xffffff};
const MarkPool *markPoolPointer = &markPool;

std::unique_ptr<FakeMissions> missions;
VehicleModel model;
Handle carHandle;
bool isInside;
bool addsIt; /* the game does what it is asked */
uint64_t answer;
uint64_t places;
uint64_t used;
uint8_t missionFlag;
std::vector<uint64_t> asked;
std::vector<uint64_t> added;
std::vector<uint64_t> removed;

/* --- The places in the script that are changed for a car that the game keeps for itself ----------- */

constexpr uint32_t checkPlace = 0x600;
constexpr uint32_t specialPlace = 0x640;
constexpr uint32_t requestPlace = 0x800;

struct Part {
    uint32_t place;
    std::vector<uint8_t> inGame;
};

/* All that is changed, as the game has it. */
const Part parts[] = {
    {specialPlace, {0xf6, 0xc2, 0x98, 0x34, 0xcf, 0x32, 0xb0, 0x17, 0xe0, 0x5e, 0x67, 0x67, 0x85, 0x57, 0x14,
                    0x1f, 0xcd, 0xd5, 0x31, 0x13, 0xe8, 0x0b, 0xb5, 0x20, 0xa6, 0xea, 0x01, 0xd9, 0x85, 0x00,
                    0xd3, 0xce, 0x11, 0xc4, 0xf7, 0xf6, 0xc2, 0x98, 0x34, 0xcf, 0x32, 0xb0, 0x17, 0xe0, 0x5e,
                    0x67, 0x67, 0x85, 0x1f, 0xcd, 0xd5, 0xc1, 0x13, 0xe8, 0xee, 0xb5, 0x20}},
    {requestPlace,
     {0x19, 0xb7, 0x95, 0x71, 0xfd, 0x20, 0xa6, 0xef, 0x93, 0xbf, 0x19, 0xb7, 0x40, 0x0f, 0xad, 0xc4, 0xee, 0x37,
      0xaa, 0x22, 0x81, 0x3e, 0x5d, 0x4d, 0x3e, 0x5d, 0xa8, 0xdd, 0x0b, 0xb1, 0xb3, 0xe0, 0xb1, 0x4a, 0xe8, 0xc1}},
    {requestPlace + 0xa1, {0x15, 0x90, 0xe2, 0x0f, 0x3c, 0x2d}},
    {requestPlace + 0xcb, {0xb1, 0xb3, 0xe0, 0xe9, 0xb2, 0x45, 0xc1}},
    {requestPlace + 0xe1, {0x3d, 0x84, 0xa4}},
    {requestPlace + 0x136, {0x3d, 0x84, 0xa4}},
    {requestPlace + 0x199, {0x3d, 0x84, 0xa4}},
};

uintptr_t scriptCode;    /* where the program begins */
bool wasChangedForIt;    /* while the script was asked to add the car */

uint8_t *codeAt(uint32_t place) {
    return reinterpret_cast<uint8_t *>(scriptCode + place);
}

bool isInGame(const Part &part) {
    return std::memcmp(codeAt(part.place), part.inGame.data(), part.inGame.size()) == 0;
}

bool isAllAsInGame() {
    return std::ranges::all_of(parts, isInGame);
}

bool isAllChanged() {
    return std::ranges::none_of(parts, isInGame);
}

/* Where a call in the script leads. */
uint32_t calledAt(uint32_t place) {
    constexpr uint32_t keys[] = {235, 216, 201};
    const uint8_t *const code = codeAt(place);
    uint32_t called = 0;
    for (uint32_t i = 0; i < 3; i++) {
        called |= ((((code[3 + i] ^ keys[i]) * 147U) + 19U) & 0xffU) << (8 * i);
    }
    return called;
}


void own(uint32_t id, uint32_t name) {
    const uint32_t i = carList.count++;
    const uint8_t *const definition = definitions[i];
    std::memcpy(definitions[i] + 0x8, &name, sizeof name);
    std::memcpy(carData[i] + 0x38, &definition, sizeof definition);
    std::memcpy(carData[i] + 0x5c, &id, sizeof id);
}

void disown(uint32_t id) {
    uint32_t last = 0;
    std::memcpy(&last, carData[carList.count - 1] + 0x5c, sizeof last);
    CHECK_EQUAL(last, id); /* the tests only take back the newest */
    carList.count--;
}

void addScripts() {
    Objects::use();
    Objects::run(Objects::owner);
    const Objects::Object &garage = Objects::add(garageKind);
    Objects::Object &owner = Objects::add(ownerKind);
    const Objects::Object &rules = Objects::add(rulesKind);
    owner.keep(0x18, rules);
    Objects::offer(0x472d68eb, garage);
    Objects::offer(0x0eb4a306, owner);
    using Arguments = std::vector<uint64_t>;
    Objects::method(garage, {.slot = 0x33, .code = menu::values::garagePlaces, .starts = 0xd93cfb087afaab37}, 0x100,
                    [](const Arguments & /*all*/) { return places; });
    Objects::method(garage, {.slot = 0x34, .code = menu::values::garageUsed, .starts = 0x0bddb6a7fee096d6}, 0x200,
                    [](const Arguments & /*all*/) { return used; });
    Objects::method(garage, {.slot = 0x9b, .code = menu::values::garageAdd, .starts = 0x21e8b6a77a0396d6}, addPlace,
                    [](const Arguments &all) {
                        added = all;
                        wasChangedForIt = scriptCode != 0 && isAllChanged();
                        if (addsIt) {
                            own(newId, infoOf(model)->textKey);
                        }
                        return uint64_t{0};
                    });
    Objects::method(garage, {.slot = 0x8e, .code = menu::values::garageRemove, .starts = 0x8cb7b6a7bfaa96d6}, 0x500,
                    [](const Arguments &all) {
                        removed = all;
                        disown(static_cast<uint32_t>(all[1]));
                        return uint64_t{1};
                    });
    Objects::method(rules, {.slot = 8, .code = menu::values::garageCheck, .starts = 0x5d3eb6a7137c96d6}, 0x600,
                    [](const Arguments &all) {
                        asked = all;
                        return answer;
                    });
}

void sitIn(VehicleModel which) {
    alignas(8) static uint8_t archetype[0x80];
    model = which;
    const auto hash = static_cast<uint64_t>(which);
    std::memcpy(archetype + 0x60, &hash, sizeof hash);
    Entities::use(EntityKind::Vehicle);
    Entities::set(0, fake::kindField, EntityKind::Vehicle);
    Entities::set(0, 0x20, static_cast<const uint8_t *>(archetype));
    test::put(values::entityKind, fake::kindField);
    test::put(values::entityArchetype, 0x20);
    test::put(values::archetypeModel, 0x60);
    carHandle = Entities::handle(0);
    isInside = true;
    test::put(natives::pedVehicle, +[](NativeContext *context) {
        const Handle now = isInside ? carHandle : Handle{};
        std::memcpy(context->result, &now, sizeof now);
    });
}

void start(const char *settings = nullptr) {
    test::start(settings);
    missions = std::make_unique<FakeMissions>();
    addScripts();
    sitIn(VehicleModel::Granger);
    std::memset(carData, 0, sizeof carData);
    carList = {.cars = carData, .stride = 0x88, .room = 0x28, .count = 0};
    test::put(menu::addresses::ownedVehicles, &carListPointer);
    test::put(menu::addresses::mapMarks, &markPoolPointer);
    test::put(menu::addresses::missionFlag, &missionFlag);
    own(11, 0x1111);
    own(12, 0x2222);
    Wanted::use();
    CarItem::use();
    CarItem::result = 5;
    Variant::use();
    Variant::result = 6;
    answer = 0;
    places = 8;
    used = 2;
    missionFlag = 0;
    addsIt = true;
    asked.clear();
    added.clear();
    removed.clear();
    scriptCode = 0;
    wasChangedForIt = false;
    test::putRest(needs<ownForGoodNeeds, owned::listNeeds>);
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Cars that Jason and Lucia own"));
}

/* A car that the game keeps for itself, in the version of the game where the menu knows how to take it. */
void startWithStandout(const char *settings = nullptr) {
    constexpr ScriptObject::Method check = {.slot = 8, .code = menu::values::garageCheck, .starts = 0x5d3eb6a7137c96d6};
    start(settings);
    answer = 9;
    scriptCode = ScriptObject::service(0x0eb4a306, ownerKind).member(0x18, rulesKind).codeAddress(check) - checkPlace;
    test::put(menu::values::garageCheckSpecial, specialPlace);
    test::put(menu::values::garageRequest, requestPlace);
    for (const Part &part : parts) {
        std::memcpy(codeAt(part.place), part.inGame.data(), part.inGame.size());
    }
}

/* Frames as in the game: the tick, then the script. */
void play(int32_t frames) {
    for (int32_t i = 0; i < frames; i++) {
        test::frame();
        Objects::runOwner();
    }
}

void pressTwice(const char *row) {
    CHECK(test::select(row));
    test::press(buttons::cross);
    play(3);
    CHECK_EQUAL(Objects::calls, 0);
    test::press(buttons::cross);
    play(40);
}

bool isTold(const char *text) {
    return test::game.help.find(text) != std::string::npos;
}

/* Tries to add it, and checks that the script was not asked to. */
bool isRefusedWith(const char *text) {
    CHECK(test::select(addRow));
    test::press(buttons::cross);
    play(3);
    test::press(buttons::cross);
    play(100);
    const bool isRight = isTold(text) && added.empty() && carList.count == 2;
    if (!isRight) {
        std::printf("help: %s\n", test::game.help.c_str());
    }
    return isRight;
}

} // namespace

TEST(onePressChangesNothing) {
    start();
    CHECK(test::select(addRow));
    test::press(buttons::cross);
    CHECK(isTold("Make a save by hand first"));
    play(300);
    CHECK_EQUAL(Objects::calls, 0);
    CHECK(added.empty());
}

TEST(theScriptMakesTheCarTheirs) {
    start();
    pressTwice(addRow);
    CHECK(asked == (std::vector<uint64_t>{asked[0], carHandle.lo, carHandle.hi, 0x2a9, 0}));
    CHECK(added == (std::vector<uint64_t>{added[0], carHandle.lo, carHandle.hi, 0, 0, 0, 1, 0, 1, 1, 1, 0, 0, 0x59f0b5b9}));
    CHECK(Objects::isPutBack());
    CHECK(isTold("is yours now"));
    CHECK_EQUAL(Objects::calls, 4);
    play(400);
    CHECK_EQUAL(Objects::calls, 4); /* once */
}

TEST(tellsWhenTheScriptDidNotAddIt) {
    start();
    addsIt = false;
    pressTwice(addRow);
    play(400);
    CHECK(!added.empty());
    CHECK(isTold("did not add it"));
    own(newId, infoOf(model)->textKey); /* bought later */
    isInside = false;
    CHECK(test::select(removeRow));
    test::press(buttons::cross);
    CHECK(isTold("no car that this menu added"));
}

TEST(theRulesOfTheGameCount) {
    struct Case {
        uint64_t answer;
        const char *text;
    };
    for (const Case &each : {Case{1, "too broken"}, Case{2, "theirs already"}, Case{3, "does not let"}, Case{5, "a tracker"},
                             Case{9, "does not let"}}) {
        start();
        answer = each.answer;
        CHECK(isRefusedWith(each.text));
    }
}

TEST(needsTwoFreePlaces) {
    for (const uint64_t all : {uint64_t{2}, uint64_t{3}}) {
        start();
        places = all;
        CHECK(isRefusedWith("two free places"));
    }
    start();
    places = 4;
    pressTwice(addRow);
    CHECK(!added.empty());
}

TEST(notAtTheWrongTimeForACar) {
    start();
    Wanted::result = 2;
    CHECK(isRefusedWith("Lose the police"));
    Wanted::result = 0;
    missionFlag = 1;
    CHECK(isRefusedWith("Not during a mission"));
    missionFlag = 0;
    missions->setState(missions->add("First Things First", FakeMissions::story, FakeMissions::open), 1);
    CHECK(isRefusedWith("Not during a mission"));
    start();
    isInside = false;
    CHECK(isRefusedWith("Get in the car first"));
    CHECK_EQUAL(Objects::calls, 0);
}

TEST(nothingIsAskedOfAGameThatIsNotAsExpected) {
    start();
    Objects::changeCode(addPlace);
    CHECK(isRefusedWith("not as expected"));
    CHECK_EQUAL(Objects::calls, 0);
    start();
    CHECK(test::select(addRow));
    test::press(buttons::cross);
    test::press(buttons::cross);
    carList.stride = 0x90;
    play(100);
    CHECK(isTold("not as expected"));
    CHECK_EQUAL(Objects::calls, 0);
    for (const uint64_t wrong : {uint64_t{0}, uint64_t{41}, ~uint64_t{0}}) {
        start();
        places = wrong;
        CHECK(isRefusedWith("not as expected"));
    }
    start();
    used = 3; /* more than there are */
    CHECK(isRefusedWith("not as expected"));
    start();
    Objects::comesToAnEnd = false;
    CHECK(isRefusedWith("not as expected"));
    CHECK_EQUAL(Objects::calls, 1);
    start();
    Variant::result = 0;
    CHECK(isRefusedWith("cannot save the look"));
}

TEST(givesUpWhenNoScriptCanBeAsked) {
    start();
    Objects::runNone();
    CHECK(isRefusedWith("cannot be asked now"));
    start();
    CHECK(test::select(addRow));
    test::press(buttons::cross);
    test::press(buttons::cross);
    test::frames(100); /* the script stands still */
    CHECK(isTold("cannot be asked now"));
    CHECK_EQUAL(Objects::calls, 0);
}

TEST(takesBackOnlyWhatItAdded) {
    start();
    isInside = false;
    CHECK(test::select(removeRow));
    test::press(buttons::cross);
    CHECK(isTold("no car that this menu added"));
    isInside = true;
    pressTwice(addRow);
    CHECK_EQUAL(carList.count, 3U);
    CHECK(test::select(removeRow));
    test::press(buttons::cross);
    CHECK(isTold("Get out"));
    isInside = false;
    test::press(buttons::cross);
    CHECK(isTold("Make a save by hand first"));
    play(3);
    CHECK(removed.empty());
    test::press(buttons::cross);
    play(40);
    CHECK(removed == (std::vector<uint64_t>{removed[0], newId, 2}));
    CHECK(isTold("not yours any more"));
    CHECK_EQUAL(carList.count, 2U);
}

TEST(remembersWhatItAdded) {
    start();
    pressTwice(addRow);
    test::press(test::openCombo);
    play(5);
    const std::string saved = test::game.saved;
    start(saved.c_str());
    isInside = false;
    CHECK(test::select(removeRow));
    test::press(buttons::cross);
    CHECK(isTold("no car that this menu added")); /* another save */
    own(newId, infoOf(model)->textKey);
    test::press(buttons::cross);
    CHECK(isTold("Make a save by hand first"));
}

TEST(aLoadingSaveEndsTheWork) {
    start();
    CHECK(test::select(addRow));
    test::press(buttons::cross);
    test::press(buttons::cross);
    test::game.loading = 1;
    play(3);
    test::game.loading = 0;
    play(200);
    CHECK(added.empty());
    CHECK_EQUAL(Objects::calls, 0);
}

TEST(aCarThatTheGameKeepsIsOnlyTakenWhenAskedAgain) {
    startWithStandout();
    CHECK(isRefusedWith("keeps this car for itself"));
    CHECK(isAllAsInGame());
    CHECK(test::select(addRow));
    test::press(buttons::cross);
    CHECK(isTold("One of a kind"));
    play(3);
    CHECK(added.empty());
    test::press(buttons::cross);
    play(40);
    CHECK(added == (std::vector<uint64_t>{added[0], carHandle.lo, carHandle.hi, 0, 0, 0, 1, 0, 1, 1, 1, 0, 0, 0x59f0b5b9}));
    CHECK(wasChangedForIt);
    CHECK(isTold("is yours now"));
    CHECK(isAllAsInGame());
    CHECK(Objects::isPutBack());
}

TEST(aUsualCarNeverChangesTheScript) {
    startWithStandout();
    answer = 0;
    pressTwice(addRow);
    CHECK(!added.empty());
    CHECK(!wasChangedForIt);
    CHECK(isAllAsInGame());
}

namespace {

/* Up to the moment when the script was asked, and the car is not there yet. */
void askForStandout() {
    startWithStandout();
    addsIt = false;
    CHECK(isRefusedWith("keeps this car for itself"));
    test::press(buttons::cross);
    play(3);
    test::press(buttons::cross);
    play(5);
    CHECK(wasChangedForIt);
    CHECK(isAllChanged()); /* the game may answer the script later */
}

} // namespace

TEST(theAddedFunctionsAreCalled) {
    askForStandout();
    constexpr uint8_t function[] = {0x37, 0xab, 0x15};
    for (const uint32_t call : {requestPlace + 21, requestPlace + 0xcb}) {
        const uint32_t called = calledAt(call);
        CHECK(called > specialPlace && called < specialPlace + parts[0].inGame.size());
        CHECK(std::memcmp(codeAt(called), function, sizeof function) == 0);
    }
}

TEST(theScriptIsPutBackHoweverItEnds) {
    askForStandout();
    play(400);
    CHECK(isTold("did not add it"));
    CHECK(isAllAsInGame());

    askForStandout();
    ownForGoodFeature.stop();
    CHECK(isAllAsInGame());

    askForStandout();
    test::game.loading = 1; /* the script stays the same one */
    play(3);
    test::game.loading = 0;
    play(100);
    CHECK(isAllAsInGame());
    CHECK_EQUAL(carList.count, 2U);
}

TEST(aScriptThatIsNotAsExpectedIsNotChanged) {
    for (const Part &part : parts) {
        startWithStandout();
        codeAt(part.place)[1] ^= 1U;
        const std::vector<uint8_t> before(codeAt(specialPlace), codeAt(0x1000));
        CHECK(isRefusedWith("keeps this car for itself"));
        CHECK(isRefusedWith("not as expected"));
        CHECK(std::memcmp(codeAt(specialPlace), before.data(), before.size()) == 0);
    }
}

TEST(anotherCarHasToBeAskedForAnew) {
    startWithStandout();
    CHECK(isRefusedWith("keeps this car for itself"));
    test::game.loading = 1;
    play(3);
    test::game.loading = 0;
    play(3);
    if (!test::select(addRow)) {
        test::openMenu(); /* on the same page */
    }
    CHECK(isRefusedWith("keeps this car for itself"));
}

TEST(whatAnotherMenuLeftChangedIsPutBack) {
    askForStandout();
    std::vector<uint8_t> left(codeAt(specialPlace), codeAt(0x1000));
    ownForGoodFeature.stop();
    askForStandout(); /* so that the menu looks after the script again */
    std::memcpy(codeAt(specialPlace), left.data(), left.size());
    ownForGoodFeature.stop();
    CHECK(isAllAsInGame());
}
