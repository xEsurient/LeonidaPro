#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"

#include "common/water.hpp"
#include "player/powers.hpp"

#include "ol/ol.hpp"

/* Hulk, the forcefield and walking under water. Partly from the tests of OpenLeonidaMenu (MIT). */

using namespace ol;

namespace {

using Things = test::FakeEntities<2>;
using Push = test::Recorded<natives::entitySetVelocity>;
using Move = test::Recorded<natives::entityMove>;
using Blast = test::Recorded<natives::explosion>;
using VehicleBlast = test::Recorded<natives::vehicleExplode>;
using Invincible = test::Recorded<natives::entityInvincible>;
using Breath = test::Recorded<menu::natives::pedMaxBreath>;
using InVehicle = test::Recorded<natives::pedVehicle>;

constexpr size_t kindField = 0x30;
constexpr size_t placeField = 0x70;
constexpr size_t cellField = 0x7c;
constexpr size_t originField = 0xa0;

Water water;
float height;
bool isJumping;
bool isSwimming;
int32_t health;
Vec3 north;

void putAt(int32_t slot, EntityKind kind, const Vec3 &place) {
    const float raw[3] = {place.x, place.y, place.z};
    Things::set(slot, kindField, kind);
    Things::set(slot, placeField, raw);
}

Vec3 places[2];

void openPowers(EntityKind kind) {
    north = {.y = 1.0F};
    height = 1.0F;
    isJumping = isSwimming = false;
    health = 200;
    water = {};
    test::start();
    Things::use(kind);
    Push::use();
    Move::use();
    Blast::use();
    VehicleBlast::use();
    Invincible::use();
    Breath::use();
    InVehicle::use();
    test::put(values::entityKind, kindField);
    test::put(values::entityPlace, placeField);
    test::put(values::entityCell, cellField);
    test::put(values::entityId, 0x9c);
    test::put(addresses::cameraForward, &north);
    test::put(natives::entityHeight, +[](NativeContext *context) { context->result[0].f = height; });
    test::put(natives::entityHealth, +[](NativeContext *context) { context->result[0].i = health; });
    test::put(natives::rayResult, +[](NativeContext *context) { context->result[0].u = 2; }); /* nothing in the way */
    test::put(natives::entityPosition, +[](NativeContext *context) {
        const uint64_t slot = context->args[0].u - Things::firstHandle;
        const Vec3 place = slot < 2 ? places[slot] : fake::playerPosition;
        __builtin_memcpy(context->result, &place, sizeof place);
    });
    test::put(menu::natives::pedJumping, +[](NativeContext *context) { context->result[0].u = isJumping; });
    test::put(menu::natives::pedSwimming, +[](NativeContext *context) {
        context->result[0].u = isSwimming && water.flags == 0;
    });
    test::put(menu::natives::pedMeleeTarget, +[](NativeContext *context) {
        context->result[0].u = Things::handle(0).lo;
        context->result[1].u = Things::handle(0).hi;
    });
    test::put(menu::addresses::entityWater, +[](uint32_t /*number*/) { return reinterpret_cast<uintptr_t>(&water); });
    test::putRest(needs<Entity::moveNeeds, Entity::velocityNeeds, natives::surfaceHeight, natives::entitySpin,
                        menu::natives::pedMaxBreath, Entity::invincibleNeeds, nearbyNeeds, natives::entitySetHealth,
                        menu::natives::pedCanRagdoll>);
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Special powers"));
}

/* From the page of the powers, or nothing when it is open. */
void openMoves() {
    if (!test::shows("Sink to the sea floor")) {
        test::press(buttons::circle);
        CHECK(test::choose("Moves"));
    }
}

/* The sounds of the game's scripts, and a camera. */
namespace sounds {

using OpenSet = test::Recorded<menu::natives::soundSetOpen>;
using CloseSet = test::Recorded<menu::natives::soundSetClose>;
using Create = test::Recorded<menu::natives::soundCreate>;
using Start = test::Recorded<menu::natives::soundStart>;
using Stop = test::Recorded<menu::natives::soundStop>;
using Free = test::Recorded<menu::natives::soundFree>;

bool isCameraUnderWater;
bool areKept; /* by the game, until another save loads */

void use() {
    OpenSet::use();
    CloseSet::use();
    Create::use();
    Start::use();
    Stop::use();
    Free::use();
    OpenSet::result = 3;
    Create::result = 7;
    isCameraUnderWater = true;
    areKept = true;
    test::put(menu::natives::soundSetHas, +[](NativeContext *context) { context->result[0].u = areKept ? 1 : 0; });
    test::put(menu::addresses::cameraUnderWater, +[] { return isCameraUnderWater; });
    test::put(addresses::objectNumber, +[](uint32_t *number) { *number = 1; });
}

} // namespace sounds

void turnEverythingOff() {
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
}

} // namespace

TEST(hulkIsNotHurtAndLeapsForward) {
    openPowers(EntityKind::Person);
    CHECK(test::choose("Hulk"));
    test::frames(2);
    CHECK_EQUAL(Invincible::args[2].u, 1);
    test::press(buttons::circle);
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(!isMenuOpen());

    Move::count = 0;
    test::frames(20);
    test::press(buttons::cross); /* what they jump with */
    isJumping = true;
    test::frame(0, {.y = -127});
    height = 3.0F;
    test::frames(5);
    CHECK(Move::count >= 5);
    CHECK(Move::argument<Vec3>(2).z > fake::playerPosition.z || Move::argument<Vec3>(2).y > fake::playerPosition.y);

    height = 1.0F; /* lands */
    isJumping = false;
    test::frames(60);
    Move::count = 0;
    test::frames(5);
    CHECK_EQUAL(Move::count, 0);
}

TEST(hulkThrowsBackWhoIsHit) {
    openPowers(EntityKind::Person);
    places[0] = fake::playerPosition + Vec3{.y = 1.0F};
    putAt(0, EntityKind::Person, places[0]);
    CHECK(test::choose("Hulk"));
    test::frames(3);
    CHECK_EQUAL(Push::count, 0);
    health = 150;
    test::frames(3);
    CHECK(Push::count > 0);
    CHECK_EQUAL(Push::args[0].u, Things::handle(0).lo);
    CHECK(Push::argument<Vec3>(2).y > 20.0F);
    CHECK_EQUAL(Blast::count, 1);
    test::frames(20);
    const int32_t before = Push::count;
    test::frames(20);
    CHECK_EQUAL(Push::count, before);
}

TEST(theForcefieldReachesAsFarAsItIsSet) {
    openPowers(EntityKind::Vehicle);
    test::put(values::entityOrigin, originField);
    places[0] = fake::playerPosition + Vec3{.y = 15.0F};
    places[1] = fake::playerPosition + Vec3{.y = 40.0F};
    putAt(0, EntityKind::Vehicle, places[0]);
    putAt(1, EntityKind::Vehicle, places[1]);
    CHECK(test::select("Forcefield"));
    test::press(buttons::padRight);
    test::frames(60);
    CHECK(Push::count > 0);
    CHECK_EQUAL(Push::args[0].u, Things::handle(0).lo);
    CHECK(Push::argument<Vec3>(2).y > 19.0F);
    CHECK_EQUAL(VehicleBlast::count, 0);

    test::press(buttons::padRight); /* destroy */
    Push::count = 0;
    test::frames(60);
    CHECK_EQUAL(Push::count, 0);
    CHECK(VehicleBlast::count > 0);
    CHECK_EQUAL(VehicleBlast::args[0].u, Things::handle(0).lo);

    turnEverythingOff();
    VehicleBlast::count = 0;
    test::frames(60);
    CHECK_EQUAL(VehicleBlast::count + Push::count, 0);
}

/* Hulk in front of a car, with the menu shut and Square as the button that punches. */
namespace grip {

using PassThrough = test::Recorded<menu::natives::entityPassThrough>;
using PassNone = test::Recorded<menu::natives::entityPassThroughNone>;

void openWithCar() {
    openPowers(EntityKind::Vehicle);
    test::put(values::entityOrigin, originField);
    PassThrough::use();
    PassNone::use();
    places[0] = fake::playerPosition + Vec3{.y = 3.0F};
    places[1] = fake::playerPosition + Vec3{.y = 40.0F};
    putAt(0, EntityKind::Vehicle, places[0]);
    putAt(1, EntityKind::Vehicle, places[1]);
    CHECK(test::choose("Hulk"));
    test::press(test::openCombo);
    CHECK(!isMenuOpen());
    test::frames(3);
    Push::count = 0;
}

void lift() {
    for (int32_t i = 0; i < 20; i++) {
        test::frame(buttons::square);
    }
    CHECK_EQUAL(PassThrough::count, 1);
    CHECK_EQUAL(PassThrough::args[0].u, Things::handle(0).lo);
    CHECK(Push::count > 0);
}

/* That nothing happens any more, also when the button is let go. */
void checkDropped() {
    test::frames(3);
    Push::count = 0;
    test::frames(120);
    CHECK_EQUAL(Push::count, 0);
}

} // namespace grip

TEST(hulkPunchesACarWithAShortPress) {
    grip::openWithCar();
    test::frame(buttons::square);
    test::frame(buttons::square);
    CHECK_EQUAL(Push::count, 0);
    test::frames(2);
    CHECK(Push::count > 0);
    CHECK(Push::argument<Vec3>(2).y > 20.0F);
    CHECK_EQUAL(grip::PassThrough::count, 0);
}

TEST(hulkLiftsACarAndThrowsItWhereTheCameraLooks) {
    grip::openWithCar();
    grip::lift();
    CHECK_EQUAL(Push::args[0].u, Things::handle(0).lo);
    CHECK(Push::argument<Vec3>(2).z > 1.0F);  /* up */
    CHECK(Push::argument<Vec3>(2).y < -1.0F); /* and to the player */
    CHECK_EQUAL(test::frame(buttons::square), buttons::square); /* the game does not see it */

    north = {.x = 1.0F}; /* the camera */
    Push::count = 0;
    test::frame();
    test::frame();
    CHECK(Push::argument<Vec3>(2).x > 30.0F);
    CHECK(Push::argument<Vec3>(2).z > 0.0F);
    CHECK_EQUAL(grip::PassNone::count, 0); /* not while it touches the player */
    places[0].x += 20.0F;
    test::frames(3);
    CHECK_EQUAL(grip::PassNone::count, 1);
    CHECK_EQUAL(grip::PassNone::args[0].u, Things::handle(0).lo);
    grip::checkDropped();
}

TEST(hulkLeavesTheCarOfAMissionOnTheGround) {
    constexpr uint32_t mission = 7U << 18U;
    grip::openWithCar();
    Things::set(0, originField, mission);
    for (int32_t i = 0; i < 20; i++) {
        test::frame(buttons::square);
    }
    CHECK_EQUAL(grip::PassThrough::count, 0);
    test::frames(30);
}

TEST(hulkDropsTheCarWhenSomethingComesBetween) {
    grip::openWithCar();
    grip::lift();
    health = 0; /* a death */
    test::frame(buttons::square);
    health = 200;
    grip::checkDropped();
    CHECK_EQUAL(grip::PassNone::count, 1);

    grip::openWithCar();
    grip::lift();
    InVehicle::result = Things::handle(1).lo; /* they got into a car */
    test::frame(buttons::square);
    grip::checkDropped();
    InVehicle::result = 0;

    grip::openWithCar();
    grip::lift();
    test::game.loading = 1; /* a save */
    test::frames(3);
    test::game.loading = 0;
    grip::checkDropped();

    grip::openWithCar();
    grip::lift();
    places[0].y += 30.0F; /* it got stuck, or something took it away */
    test::frame(buttons::square);
    grip::checkDropped();

    grip::openWithCar();
    grip::lift();
    test::put(addresses::entityObject, +[](const Handle *entity) { return fake::entityObject(entity); }); /* gone */
    test::frame(buttons::square);
    grip::checkDropped();
    CHECK_EQUAL(grip::PassNone::count, 0); /* and nothing is asked of it */
}

TEST(endingADiveKeepsEndlessBreath) {
    openPowers(EntityKind::Person);
    test::press(buttons::circle);
    CHECK(test::choose("Endless breath"));
    CHECK(test::choose("Moves"));
    CHECK(test::choose("Sink to the sea floor"));
    test::frames(7);
    CHECK(test::choose("Sink to the sea floor"));
    CHECK(Breath::argument<float>(2) > 1000.0F);
    test::press(buttons::circle);
    CHECK(test::choose("Endless breath"));
    test::frame();
    CHECK_EQUAL(Breath::argument<float>(2), -1.0F);
}

TEST(sinksToTheBottomAndWalksThere) {
    using Speed = test::Recorded<natives::entityVelocity>;
    openPowers(EntityKind::Person);
    Speed::use();
    isSwimming = true;
    height = 20.0F;
    openMoves();
    CHECK(test::choose("Sink to the sea floor"));
    test::frame();
    CHECK(Move::count > 0);
    CHECK_EQUAL(water.flags, Water::isIgnored); /* from the start, or the camera stays above the water */
    CHECK_EQUAL(Invincible::args[2].u, 1);
    CHECK(Breath::argument<float>(2) > 1000.0F);

    const Vec3 fast = {.z = -30.0F};
    test::put(natives::entityVelocity, +[](NativeContext *context) {
        const Vec3 falling = {.z = -30.0F};
        __builtin_memcpy(context->result, &falling, sizeof falling);
    });
    Push::count = 0;
    test::frame();
    CHECK_EQUAL(Push::count, 1);
    CHECK(Push::argument<Vec3>(2).z > fast.z);
    Speed::use();

    height = 1.0F;
    test::frames(2);
    CHECK_EQUAL(water.flags, Water::isIgnored);
    Move::count = 0;
    test::frames(5);
    CHECK_EQUAL(Move::count, 0);
    test::frames(60);
    CHECK_EQUAL(Invincible::args[2].u, 0);

    height = 10.0F; /* over an edge */
    test::frames(3);
    CHECK_EQUAL(water.flags, Water::isIgnored);
    CHECK(Move::count > 0);

    height = 1.0F;
    test::frames(2);
    openMoves();
    CHECK(test::choose("Sink to the sea floor"));
    test::frame();
    CHECK_EQUAL(water.flags, 0);
    CHECK_EQUAL(Breath::argument<float>(2), -1.0F);
}

namespace {

float depth; /* of the player below the place they are at first */

void openDive() {
    openPowers(EntityKind::Person);
    depth = 0.0F;
    test::put(natives::entityPosition, +[](NativeContext *context) {
        const Vec3 place = fake::playerPosition - Vec3{.z = depth};
        __builtin_memcpy(context->result, &place, sizeof place);
    });
    isSwimming = true;
    height = 20.0F;
    openMoves();
    CHECK(test::choose("Sink to the sea floor"));
    test::frames(2);
    CHECK_EQUAL(water.flags, Water::isIgnored);
}

} // namespace

TEST(sinkingEndsOnLandAndStartsAgainInTheWater) {
    openDive();
    depth = 10.0F;
    height = 1.0F;
    isSwimming = false;
    test::frames(5);
    CHECK_EQUAL(water.flags, Water::isIgnored);
    depth = -2.0F; /* up the shore */
    test::frames(2);
    CHECK_EQUAL(water.flags, 0);
    depth = 0.0F;
    test::frames(2);
    CHECK_EQUAL(water.flags, 0); /* only wading */
    isSwimming = true;
    test::frames(2);
    CHECK_EQUAL(water.flags, Water::isIgnored);
    turnEverythingOff();
    test::frame();
}

TEST(takesACameraThatStayedAboveDownOnce) {
    using View = test::Recorded<menu::natives::firstPersonSet>;
    using IsFirst = test::Recorded<menu::natives::firstPersonOn>;
    openDive();
    sounds::use();
    View::use();
    IsFirst::use();
    sounds::isCameraUnderWater = false;
    test::frames(60);
    CHECK_EQUAL(View::count, 0); /* still on the way down */
    depth = 20.0F;
    height = 1.0F;
    test::frames(48);
    CHECK_EQUAL(View::count, 1);
    CHECK_EQUAL(View::args[0].u, 1);
    test::frames(12);
    CHECK_EQUAL(View::count, 2);
    CHECK_EQUAL(View::args[0].u, 0);
    test::frames(120);
    CHECK_EQUAL(View::count, 2);
    turnEverythingOff();
    test::frame();
}

TEST(leavesACameraUnderWaterAlone) {
    using View = test::Recorded<menu::natives::firstPersonSet>;
    openDive();
    sounds::use();
    View::use();
    test::putRest(needs<menu::natives::firstPersonOn>);
    depth = 20.0F;
    height = 1.0F;
    test::frames(120);
    CHECK_EQUAL(View::count, 0);
    turnEverythingOff();
    test::frame();
}

TEST(walksUnderWaterWhileItIsOn) {
    openPowers(EntityKind::Person);
    test::frames(2);
    water.flags = 3;
    openMoves();
    CHECK(test::choose("Walk under water"));
    test::frame();
    CHECK_EQUAL(water.flags, 0x43);
    water.flags = 0; /* as when the game wrote it at the same time */
    test::frame();
    CHECK_EQUAL(water.flags, 0x40);
    turnEverythingOff();
    test::frame();
    CHECK_EQUAL(water.flags, 0);
    water.flags = 0x41; /* the game's own wish is left alone */
    test::frame();
    CHECK_EQUAL(water.flags, 0x41);
}

TEST(hearsTheWaterWhileWalkingUnderIt) {
    openPowers(EntityKind::Person);
    sounds::use();
    test::frames(2);
    CHECK_EQUAL(sounds::OpenSet::count, 0); /* the game plays it for one who swims */
    openMoves();
    CHECK(test::choose("Walk under water"));
    test::frames(5);
    CHECK_EQUAL(sounds::OpenSet::args[0].u, textKeyOf("underwater_sounds"));
    CHECK_EQUAL(sounds::Start::count, 1);
    CHECK_EQUAL(sounds::Stop::count, 0);

    sounds::isCameraUnderWater = false;
    test::frames(2);
    CHECK_EQUAL(sounds::Stop::count, 1);
    CHECK_EQUAL(sounds::Free::count, 1);
    CHECK_EQUAL(sounds::CloseSet::count, 1);

    sounds::isCameraUnderWater = true;
    test::frames(2);
    CHECK_EQUAL(sounds::Start::count, 2);
    test::game.loading = 1; /* no frames of the features now */
    test::frames(3);
    CHECK_EQUAL(sounds::Stop::count, 2);
    test::game.loading = 0;
}

TEST(startsTheWaterAgainAfterTheGameDroppedIt) {
    openPowers(EntityKind::Person);
    sounds::use();
    openMoves();
    CHECK(test::choose("Walk under water"));
    test::frames(2);
    sounds::areKept = false;
    test::frame();
    sounds::areKept = true;
    test::frames(3);
    CHECK_EQUAL(sounds::Start::count, 2);
    CHECK_EQUAL(sounds::Stop::count, 0); /* it may be somebody else's by now */
}

TEST(theWaterIsLeftWhenAnotherVersionTakesOver) {
    openPowers(EntityKind::Person);
    sounds::use();
    openMoves();
    CHECK(test::choose("Walk under water"));
    test::frames(5);
    CHECK_EQUAL(sounds::Start::count, 1);
    CHECK_EQUAL(water.flags, Water::isIgnored);
    const int32_t stopped = sounds::Stop::count; /* one of an earlier test may still have been on */
    LeaveBox &box = test::game.host.shared->leave;
    box.isAsked = 1;
    test::frames(200);
    CHECK(box.stage == LeaveBox::Stage::Gone);
    CHECK_EQUAL(box.pointersLeft, 0U);
    CHECK_EQUAL(water.flags, 0);
    CHECK_EQUAL(sounds::Stop::count, stopped + 1);
    CHECK_EQUAL(sounds::Free::count, stopped + 1);
    CHECK_EQUAL(sounds::CloseSet::count, stopped + 1);
}
