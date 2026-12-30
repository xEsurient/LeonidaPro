#include "check.hpp"
#include "common/sound_loop.hpp"
#include "common/sound_volume.hpp"
#include "fake_entities.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"
#include "vehicle/ufo.hpp"

#include "ol/ol.hpp"

#include <cmath>
#include <cstring>

/* The saucer around a hidden helicopter. From the tests of OpenLeonidaMenu (MIT). */

using namespace ol;

namespace {

using ModelLoaded = test::Recorded<natives::modelLoaded>;
using IntoVehicle = test::Recorded<natives::pedSeat>;
using PedVehicle = test::Recorded<natives::pedVehicle>;
using Visible = test::Recorded<natives::entityVisible>;
using Attach = test::Recorded<menu::natives::entityAttach>;
using Things = test::FakeEntities<2>;

constexpr int32_t helicopter = 0;
constexpr int32_t saucer = 1;
constexpr int32_t queued = 5;

constexpr size_t archetypeField = 0x20;
constexpr size_t placeField = 0x70;
constexpr size_t cellField = 0x7c;
constexpr size_t idField = 0x9c;
constexpr size_t modelField = 0x60;
constexpr size_t modelInProp = 0x60; /* in the options for a new one */
constexpr size_t placeInProp = 0x40;

alignas(8) uint8_t archetypes[2][0x80];
using Freeze = test::Recorded<natives::entityFreeze>;
using Detach = test::Recorded<menu::natives::entityDetach>;
using Light = test::Recorded<menu::natives::light>;
using Passable = test::Recorded<menu::natives::entityCollision>;

Vec3 place;    /* of the helicopter */
Vec3 saucerPlace;
bool staysPut; /* the saucer, whoever moves it */
Vec3 look;     /* of the camera */
float height;  /* of the helicopter */
bool isBlocked;
int32_t vehiclesDeleted;
int32_t objectsDeleted;
const uint32_t objectQueue[8] = {0, 0, 0, 0, 0, 0, 0, 4};
const void *queuePointer = objectQueue;

/* Of the saucer. */
void setSize(const Vec3 &from, const Vec3 &to) {
    std::memcpy(archetypes[saucer] + 0x30, &from, sizeof(float) * 3);
    std::memcpy(archetypes[saucer] + 0x40, &to, sizeof(float) * 3);
}

/* Where it is, seen from the helicopter. */
Vec3 offsetGiven() {
    return saucerPlace - place;
}

void appear(int32_t slot, EntityKind kind, const void *model) {
    const void *const archetype = archetypes[slot];
    std::memcpy(archetypes[slot] + modelField, model, sizeof(uint64_t));
    Things::set(slot, archetypeField, archetype);
    Things::set(slot, fake::kindField, kind);
    Things::set(slot, idField, 100 + slot);
}

int32_t createVehicle(const void *options, const void * /*extras*/, int32_t *answer) {
    appear(helicopter, EntityKind::Vehicle, options);
    constexpr float north[4] = {0.0F, 1.0F, 0.0F, 0.0F};
    Things::set(helicopter, fake::forwardField, north);
    *answer = queued;
    return 9;
}

/* Passed by value. */
struct Unused {
    uint64_t zero[16];
};

int32_t createObject(uintptr_t /*queue*/, const void *request, const void *, const void *, void *, Unused) {
    const auto *options = static_cast<const uint8_t *>(request);
    float start[3];
    std::memcpy(start, options + placeInProp, sizeof start);
    std::memcpy(&saucerPlace, start, sizeof start);
    appear(saucer, EntityKind::Object, options + modelInProp);
    Things::set(saucer, placeField, start);
    return 0;
}

void openVehicles() {
    test::start();
    ModelLoaded::use();
    IntoVehicle::use();
    PedVehicle::use();
    Visible::use();
    Attach::use();
    Things::use(EntityKind::Vehicle);
    auto *const lists = reinterpret_cast<const void **>(addresses::entityLists.get());
    lists[static_cast<int32_t>(EntityKind::Object)] = lists[static_cast<int32_t>(EntityKind::Vehicle)];
    test::put(addresses::vehicleCreate, createVehicle);
    test::put(addresses::vehicleRiders, +[](uint32_t) -> uintptr_t { return 0; });
    test::put(addresses::objectCreate, createObject);
    test::put(addresses::objectQueue, &queuePointer);
    test::put(addresses::objectNumber, +[](uint32_t *number) { *number = 1; });
    test::put(addresses::vehicleDelete, +[](uintptr_t /*object*/) { vehiclesDeleted++; });
    test::put(addresses::entityDelete, +[](uintptr_t /*object*/) { objectsDeleted++; });
    test::put(values::entityArchetype, archetypeField);
    test::put(values::entityKind, fake::kindField);
    test::put(values::entityForward, fake::forwardField);
    test::put(values::entityPlace, placeField);
    test::put(values::entityCell, cellField);
    test::put(values::entityId, idField);
    test::put(values::archetypeModel, modelField);
    test::putRest(needs<vehicleNeeds, propNeeds, Player::enterNeeds, Vehicle::seatNeeds, menu::natives::entityHold,
                        menu::natives::entityCollision, menu::addresses::entityShow>);
    test::put(natives::entityHealth, +[](NativeContext *context) { context->result[0].i = 200; }); /* alive */
    Freeze::use();
    Passable::use();
    Detach::use();
    Light::use();
    setSize({.x = -6.0F, .y = -5.0F, .z = -1.0F}, {.x = 6.0F, .y = 7.0F, .z = 2.0F});
    place = {.x = 10.0F, .y = 10.0F, .z = 2.0F};
    look = {.y = 1.0F};
    height = 2.0F;
    isBlocked = false;
    staysPut = false;
    saucerPlace = {.z = -500.0F};
    test::put(addresses::cameraForward, &look);
    test::put(natives::entityHeight, +[](NativeContext *context) { context->result[0].f = height; });
    test::put(natives::entityPosition, +[](NativeContext *context) {
        const uint64_t who = context->args[0].u;
        const Vec3 at = who == Things::handle(helicopter).lo ? place
                        : who == Things::handle(saucer).lo   ? saucerPlace
                                                             : fake::playerPosition;
        std::memcpy(context->result, &at, sizeof(float) * 3);
    });
    test::put(natives::entityMove, +[](NativeContext *context) {
        const bool isSaucer = context->args[0].u == Things::handle(saucer).lo;
        CHECK(isSaucer || context->args[0].u == Things::handle(helicopter).lo);
        if (isSaucer && staysPut) {
            return;
        }
        std::memcpy(isSaucer ? &saucerPlace : &place, &context->args[2], sizeof(float) * 3);
    });
    test::put(natives::rayResult, +[](NativeContext *context) {
        const int32_t hit = isBlocked ? 1 : 0;
        std::memcpy(context->args[1].p, &hit, sizeof hit);
        context->result[0].u = 2;
    });
    test::put(natives::pedVehicle, +[](NativeContext *context) {
        context->result[0].u = PedVehicle::result;
        context->result[1].u = PedVehicle::result != 0 ? 1 : 0;
    });
    /* The player sits where they are put. */
    test::put(natives::pedSeat, +[](NativeContext *) {
        IntoVehicle::count++;
        PedVehicle::result = Things::handle(helicopter).lo;
    });
    test::putRest(needs<ufoNeeds, menu::natives::entityPassThrough, menu::natives::entityPassThroughNone>);
    ModelLoaded::result = 1;
    vehiclesDeleted = 0;
    objectsDeleted = 0;
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("UFO"));
}

} // namespace

namespace {

constexpr int32_t enoughFrames = 30;

bool isAround() {
    return offsetGiven().length() < 5.0F;
}

void openUfo() {
    openVehicles();
    CHECK(test::choose("Fly a UFO"));
    test::frames(enoughFrames);
    CHECK(isAround());
}

void shutMenu() {
    test::press(test::openCombo);
    CHECK(!isMenuOpen());
    test::frames(60); /* it has risen by now */
}

} // namespace

TEST(fliesAUfo) {
    openUfo();
    CHECK(IntoVehicle::count > 0);
    CHECK(isAround());
    CHECK_EQUAL(Visible::args[0].u, Things::handle(saucer).lo); /* after the helicopter was hidden */
    CHECK_EQUAL(Visible::args[2].u, 1);
    CHECK_EQUAL(Passable::args[0].u, Things::handle(saucer).lo);
    CHECK_EQUAL(Passable::args[2].u, 0);
    CHECK_EQUAL(Freeze::args[2].u, 1);

    CHECK(test::choose("Fly a UFO")); /* no switch: it stays */
    test::frames(enoughFrames);
    CHECK_EQUAL(objectsDeleted, 0);
    CHECK(isAround());

    CHECK(test::choose("Leave the UFO"));
    CHECK_EQUAL(objectsDeleted, 1);
    CHECK_EQUAL(Visible::args[0].u, Things::handle(helicopter).lo); /* seen again */
    CHECK_EQUAL(Visible::args[2].u, 1);
    CHECK_EQUAL(Freeze::args[2].u, 0);
    CHECK_EQUAL(vehiclesDeleted, 0); /* they sit in it */
    PedVehicle::result = 0;
    test::frames(600);
    CHECK_EQUAL(vehiclesDeleted, 1);
    CHECK(isAround());
}

TEST(theUfoGoesWhereTheStickPoints) {
    openUfo();
    const float start = place.z;
    shutMenu();
    CHECK(place.z > start - 0.1F);
    const Vec3 before = place;
    test::frames(30);
    CHECK(place.distance(before) < 0.2F); /* it hangs still */

    test::game.leftStick = {.y = -127};
    test::frames(60);
    CHECK(place.y > before.y + 40.0F);
    look = {.x = 1.0F};
    test::game.leftStick = {.y = -127};
    test::frames(60);
    CHECK(place.x > before.x + 30.0F);
    test::game.leftStick = {};
    test::frames(60);
    const Vec3 after = place;
    for (int32_t i = 0; i < 30; i++) {
        CHECK_EQUAL(test::frame(buttons::r2), buttons::r2); /* the game does not see it */
    }
    CHECK(place.z > after.z + 5.0F);
    PedVehicle::result = 0;
}

TEST(theUfoStopsAtWalls) {
    openUfo();
    shutMenu();
    isBlocked = true;
    const Vec3 before = place;
    test::game.leftStick = {.y = -127};
    for (int32_t i = 0; i < 30; i++) {
        test::frame(buttons::l2);
    }
    CHECK(place.distance(before) < 0.01F);
    PedVehicle::result = 0;
}

TEST(triangleLeavesTheUfoNearTheGround) {
    openUfo();
    shutMenu();
    height = 50.0F;
    test::frames(2);
    CHECK_EQUAL(test::frame(buttons::triangle), buttons::triangle);
    test::frame();
    CHECK_EQUAL(objectsDeleted, 0);
    height = 3.0F;
    test::frames(2);
    CHECK_EQUAL(test::frame(buttons::triangle), 0);
    CHECK_EQUAL(objectsDeleted, 1);
    CHECK_EQUAL(Freeze::args[2].u, 0);
    PedVehicle::result = 0;
}

TEST(theUfoEndsWhenThePlayerIsNotInItAnyMore) {
    openUfo();
    PedVehicle::result = 0;
    test::frames(2);
    CHECK_EQUAL(objectsDeleted, 1);
    CHECK_EQUAL(vehiclesDeleted, 1);
    CHECK_EQUAL(Freeze::args[2].u, 0);
}

TEST(noUfoForAPlayerWhoDoesNotGetIn) {
    openVehicles();
    test::put(natives::pedSeat, +[](NativeContext *) {});
    CHECK(test::choose("Fly a UFO"));
    test::frames(250);
    CHECK(!isAround());
    CHECK_EQUAL(Visible::count, 0); /* the helicopter was never hidden */
    CHECK_EQUAL(vehiclesDeleted, 1);
}

TEST(putsTheUfoAroundTheHelicopterOfThePlayer) {
    constexpr auto model = VehicleModel::Buzzard;
    openVehicles();
    appear(helicopter, EntityKind::Vehicle, &model);
    PedVehicle::result = Things::handle(helicopter).lo;
    CHECK(test::choose("Fly a UFO"));
    test::frames(enoughFrames);
    CHECK_EQUAL(IntoVehicle::count, 0); /* no other one came */
    CHECK(isAround());

    CHECK(test::choose("Leave the UFO"));
    CHECK_EQUAL(objectsDeleted, 1);
    PedVehicle::result = 0;
    test::frames(600);
    CHECK_EQUAL(vehiclesDeleted, 0);
}

TEST(silencesTheHelicopterInTheUfo) {
    static menu::detail::SoundControl controls[2];
    static int32_t added;
    static int32_t removed;
    static int32_t manager;
    static void *pointer = &manager;
    added = 0;
    removed = 0;
    controls[0].volume = 1.0F;
    controls[1].volume = 1.0F;
    openVehicles();
    test::put(menu::addresses::soundCategories, &pointer);
    test::put(
        menu::addresses::soundControlAdd, +[](uintptr_t, uint32_t kind) {
            constexpr uint32_t helicopters = 0xd48b614d;
            constexpr uint32_t rotors = 0x3eb27392;
            CHECK_EQUAL(kind, added == 0 ? helicopters : rotors);
            return &controls[added++];
        });
    test::put(menu::addresses::soundControlRemove, +[](uintptr_t, menu::detail::SoundControl *) { removed++; });
    CHECK(test::choose("Fly a UFO"));
    test::frames(enoughFrames);
    CHECK_EQUAL(added, 2);
    CHECK_EQUAL(controls[0].volume, 0.0F);
    CHECK_EQUAL(controls[1].volume, 0.0F);
    CHECK_EQUAL(removed, 0);
    CHECK(test::choose("Leave the UFO"));
    CHECK_EQUAL(removed, 2);
    PedVehicle::result = 0;
}

TEST(stopsTheUfoWhileItLoads) {
    openVehicles();
    ModelLoaded::result = 0;
    CHECK(test::choose("Fly a UFO"));
    CHECK(test::choose("Leave the UFO"));
    ModelLoaded::result = 1;
    test::frames(enoughFrames);
    CHECK_EQUAL(IntoVehicle::count, 0);
    CHECK(!isAround());
    CHECK_EQUAL(vehiclesDeleted, 1);
}

TEST(turnEverythingOffEndsTheUfo) {
    openVehicles();
    CHECK(test::choose("Fly a UFO"));
    test::frames(enoughFrames);
    CHECK(isAround());
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
    CHECK_EQUAL(objectsDeleted, 1);
    PedVehicle::result = 0;
    test::frames(600);
    CHECK_EQUAL(vehiclesDeleted, 1);
}

TEST(theBodyOfTheUfoIsAroundTheHelicopter) {
    openUfo(); /* flat, so its middle */
    CHECK(std::fabs(offsetGiven().x - (0.0F)) < 0.01F);
    CHECK(std::fabs(offsetGiven().y - (-1.0F)) < 0.01F);
    CHECK(std::fabs(offsetGiven().z - (-0.5F)) < 0.01F);
    CHECK(test::choose("Leave the UFO"));
    PedVehicle::result = 0;

    openVehicles(); /* light that reaches 60 m down counts as its size, but the body is at the top */
    setSize({.x = -10.0F, .y = -10.0F, .z = -60.0F}, {.x = 10.0F, .y = 10.0F, .z = 1.0F});
    CHECK(test::choose("Fly a UFO"));
    test::frames(enoughFrames);
    CHECK(offsetGiven().z > 2.0F && offsetGiven().z < 3.0F);
    CHECK(test::choose("Leave the UFO"));
    PedVehicle::result = 0;
}

TEST(theHeightOfTheUfoChangesWhileItFlies) {
    openUfo();
    CHECK(test::select("Height of the saucer"));
    test::press(buttons::padLeft);
    test::frames(2);
    CHECK(std::fabs(offsetGiven().z + 1.5F) < 0.01F);
    test::frames(100);
    CHECK_EQUAL(Attach::count, 0);
    test::press(test::openCombo);
    CHECK(test::game.saved.find("ufo_height=-1\n") != std::string::npos);
    PedVehicle::result = 0;
}

TEST(theSaucerStaysAroundWhileItMoves) {
    openUfo();
    shutMenu();
    const Vec3 start = place;
    for (int32_t i = 0; i < 60; i++) {
        test::frame(buttons::r2 | buttons::r1);
        CHECK(isAround());
    }
    CHECK(place.z > start.z + 5.0F);
    CHECK_EQUAL(Attach::count, 0); /* it worked, so nothing else is tried */
    PedVehicle::result = 0;
}

/* On a system where the game does not let the menu move it. */
TEST(theGameCarriesASaucerThatCannotBeMoved) {
    openVehicles();
    staysPut = true;
    CHECK(test::choose("Fly a UFO"));
    test::frames(50);
    CHECK_EQUAL(Attach::count, 0);
    test::frames(100);
    CHECK_EQUAL(Attach::count, 1); /* once, also when that does not help */
    CHECK_EQUAL(Attach::args[0].u, Things::handle(saucer).lo);
    CHECK_EQUAL(Attach::args[2].u, Things::handle(helicopter).lo);
    test::frames(300);
    CHECK_EQUAL(Attach::count, 1);
    CHECK(test::select("Height of the saucer"));
    test::press(buttons::padLeft);
    test::frames(2);
    CHECK_EQUAL(Detach::count, 1);
    CHECK_EQUAL(Attach::count, 2);
    PedVehicle::result = 0;
}

TEST(theUfoIsLitOnlyWhileItFlies) {
    openVehicles();
    test::frames(5);
    CHECK_EQUAL(Light::count, 0);
    CHECK(test::choose("Fly a UFO"));
    test::frames(enoughFrames);
    CHECK(Light::count > 0);
    Light::count = 0;
    test::frame();
    CHECK_EQUAL(Light::count, 6);
    CHECK_EQUAL(Light::args[2].u, 255);

    CHECK(test::select("Light on the saucer"));
    test::press(buttons::padLeft); /* off */
    Light::count = 0;
    test::frames(5);
    CHECK_EQUAL(Light::count, 0);
    test::press(buttons::padRight);
    CHECK(Light::count > 0);
    CHECK(test::choose("Leave the UFO"));
    Light::count = 0;
    test::frames(5);
    CHECK_EQUAL(Light::count, 0);
    PedVehicle::result = 0;
}

TEST(theUfoHums) {
    using OpenSet = test::Recorded<menu::natives::soundSetOpen>;
    using Create = test::Recorded<menu::natives::soundCreate>;
    using Start = test::Recorded<menu::natives::soundStart>;
    using Stop = test::Recorded<menu::natives::soundStop>;
    using Free = test::Recorded<menu::natives::soundFree>;
    openVehicles();
    OpenSet::use();
    Create::use();
    Start::use();
    Stop::use();
    Free::use();
    OpenSet::result = 3;
    Create::result = 7;
    test::put(menu::natives::soundSetHas, +[](NativeContext *context) { context->result[0].u = 1; });
    test::putRest(needs<SoundLoop::needs>);
    test::frames(5);
    CHECK_EQUAL(Start::count, 0);
    CHECK(test::choose("Fly a UFO"));
    test::frames(enoughFrames);
    CHECK_EQUAL(Start::count, 1);
    CHECK_EQUAL(Start::args[0].i, 7);

    CHECK(test::select("Sound"));
    test::press(buttons::padRight); /* the helicopter */
    test::frames(2);
    CHECK_EQUAL(Stop::count, 1);
    test::press(buttons::padRight); /* off */
    test::frames(2);
    CHECK_EQUAL(Start::count, 1);
    test::press(buttons::padRight);
    test::frames(2);
    CHECK_EQUAL(Start::count, 2);

    CHECK(test::choose("Leave the UFO"));
    test::frames(2);
    CHECK_EQUAL(Stop::count, 2);
    CHECK_EQUAL(Free::count, 2);
    test::frames(60);
    CHECK_EQUAL(Start::count, 2);
    PedVehicle::result = 0;
}

/* The strengths that the game gives its own lamps are 100 to 700. With 10, nothing was to be seen on the console. */
TEST(theUfosOwnLampsShine) {
    using Color = test::Recorded<menu::natives::lampsColor>;
    using Strength = test::Recorded<menu::natives::lampsStrength>;
    using Reach = test::Recorded<menu::natives::lampsReach>;
    openVehicles();
    Color::use();
    Strength::use();
    Reach::use();
    CHECK(test::choose("Fly a UFO"));
    test::frames(enoughFrames);
    CHECK_EQUAL(Color::args[0].u, Things::handle(saucer).lo);
    CHECK_EQUAL(Color::args[2].i, 255);
    CHECK_EQUAL(Color::args[4].i, 225);
    CHECK(Reach::args[2].f > 1.0F);
    CHECK_EQUAL(Strength::args[2].f, 1000.0F);
    CHECK_EQUAL(Light::args[6].f, 1000.0F);
    CHECK(test::select("Light on the saucer"));
    test::press(buttons::padLeft); /* off */
    test::frames(20);
    CHECK_EQUAL(Strength::args[2].f, 0.0F);
    test::press(buttons::padRight);
    PedVehicle::result = 0;
}

TEST(theUfoFliesWithoutTheLight) {
    openVehicles();
    test::remove(menu::natives::light);
    CHECK(test::choose("Fly a UFO"));
    test::frames(enoughFrames);
    CHECK(isAround());
    CHECK_EQUAL(Light::count, 0);
    PedVehicle::result = 0;
}

TEST(theUfoGoesWhenAnotherVersionTakesOver) {
    constexpr int32_t enoughFrames = 200;
    const LeaveBox &box = test::game.host.shared->leave;
    openVehicles();
    CHECK(test::choose("Fly a UFO"));
    test::frames(30);
    CHECK(isAround());
    test::game.host.shared->leave.isAsked = 1;
    test::frames(enoughFrames);
    CHECK(box.stage == LeaveBox::Stage::Gone);
    CHECK_EQUAL(box.pointersLeft, 0U);
    CHECK_EQUAL(objectsDeleted, 1);
    CHECK_EQUAL(vehiclesDeleted, 0); /* the player sits in it, maybe high up */
}

/* It comes only to go again, but must not stay behind. */
TEST(aUfoThatStillLoadsIsWaitedFor) {
    constexpr int32_t enoughFrames = 200;
    const LeaveBox &box = test::game.host.shared->leave;
    openVehicles();
    ModelLoaded::result = 0;
    CHECK(test::choose("Fly a UFO"));
    test::frame();
    test::game.host.shared->leave.isAsked = 1;
    test::frames(100);
    CHECK(box.stage == LeaveBox::Stage::Leaving);
    ModelLoaded::result = 1;
    test::frames(enoughFrames);
    CHECK(box.stage == LeaveBox::Stage::Gone);
    CHECK_EQUAL(box.pointersLeft, 0U);
    CHECK(!isAround());
    CHECK_EQUAL(vehiclesDeleted, 1);
}

TEST(loadingWhileWaitingForTheUfoLeavesTheNewPlayerAlone) {
    openVehicles();
    ModelLoaded::result = 0;
    CHECK(test::choose("Fly a UFO"));
    test::game.loading = 1;
    test::frame();
    ModelLoaded::result = 1;
    test::game.loading = 0;
    test::frames(80);
    CHECK_EQUAL(IntoVehicle::count, 0);
    CHECK(!isAround());
    CHECK(!ufoFeature.isBusy());
}

TEST(loadingDuringFlightReleasesTheHelicopter) {
    openUfo();
    CHECK_EQUAL(Freeze::args[2].u, 1);
    test::game.loading = 1;
    test::frame();
    CHECK_EQUAL(Freeze::args[2].u, 0);
    CHECK_EQUAL(Visible::args[0].u, Things::handle(helicopter).lo);
    CHECK_EQUAL(Visible::args[2].u, 1);
    test::game.loading = 0;
    test::frames(300);
    CHECK_EQUAL(vehiclesDeleted, 0);
}

/* Nobody sits in it any more when they are back, so it would stand there for ever. */
TEST(aDeathWithALoadingScreenTakesTheHelicopterAway) {
    openUfo();
    test::game.loading = 1;
    test::frame();
    PedVehicle::result = 0;
    test::game.loading = 0;
    test::frame();
    CHECK_EQUAL(vehiclesDeleted, 0);
    test::frames(60);
    CHECK_EQUAL(vehiclesDeleted, 1);
    CHECK(!ufoFeature.isBusy());
}
