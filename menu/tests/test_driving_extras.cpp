#include "check.hpp"
#include "fake_traffic.hpp"

#include "common/water.hpp"
#include "vehicle/engine_data.hpp"
#include "vehicle/nitro.hpp"
#include "vehicle/vehicle.hpp"
#include "vehicle/water_drive.hpp"

#include <cmath>
#include <cstring>

/* Nitro, the speed limiter, the flying car, water, stunts and no dents. */

using namespace ol;

namespace {

using Entities = FakeTraffic::Entities;
using Seat = test::Recorded<menu::natives::pedSeat>;
using Health = test::Recorded<natives::entityHealth>;
using Spin = test::Recorded<natives::entitySpin>;
using HasNitrous = test::Recorded<menu::natives::vehicleHasNitrous>;
using SetNitrous = test::Recorded<menu::natives::vehicleSetNitrous>;
using Dents = test::Recorded<menu::natives::vehicleDents>;
using Solid = test::Recorded<menu::natives::vehicleSolid>;
using Breakable = test::Recorded<menu::natives::vehicleBreakable>;
using SolidParts = test::Recorded<menu::natives::vehicleSolidParts>;
using Soft = test::Recorded<menu::natives::vehicleSoft>;
using Breath = test::Recorded<menu::natives::pedMaxBreath>;
using DriveAim = test::Recorded<menu::natives::cameraAim>;

constexpr float step = 1.0F / 60.0F; /* seconds */
constexpr float standing = 0.6F;     /* the middle of the car above the ground */
constexpr size_t rightField = 0x40;
constexpr size_t engineStride = 0x120;
constexpr size_t brokenField = 0xed;

/* The world around the car: how high it is, and whether the car falls. */
float ground;
float water; /* below the ground for none */
bool isBridge;
Vec3 nose;
Vec3 side;
Vec3 look; /* of the camera */
int32_t spins;
alignas(16) uint8_t engineData[0x200];
alignas(16) uint8_t engineList[engineStride * 2];
alignas(16) uint8_t waterData[0x80];
alignas(16) uint8_t riders[0x80];
uint8_t mission;

/* Why the vehicle does not drive, as in the memory of the game. */
struct StoppedData {
    uint32_t reasons, asked, main;
    uint8_t isReady, hasChanged;
};

StoppedData &stopped() {
    return *reinterpret_cast<StoppedData *>(riders + 0x40);
}
alignas(8) uint8_t otherKind[0x80];

Vec3 &speed() {
    return FakeTraffic::speeds[0];
}

Vec3 &place() {
    return FakeTraffic::places[0];
}

Vec3 cross(const Vec3 &a, const Vec3 &b) {
    return {.x = (a.y * b.z) - (a.z * b.y), .y = (a.z * b.x) - (a.x * b.z), .z = (a.x * b.y) - (a.y * b.x)};
}

void writeAxes() {
    Entities::set(0, fake::forwardField, nose);
    Entities::set(0, rightField, side);
}

float roofUp() {
    return cross(side, nose).z;
}

void answerSurface(NativeContext *context) {
    float height = 0.0F;
    std::memcpy(&height, &context->args[1], sizeof height);
    int32_t found = 0;
    float result = -1000.0F;
    if (height >= ground) {
        found = 2;
        result = ground;
    }
    if (water > ground && height >= water) {
        found = isBridge ? 2 : 1;
        result = water;
    }
    std::memcpy(reinterpret_cast<void *>(context->args[3].u), &result, sizeof result);
    context->result[0].i = found;
}

void begin(const char *settings) {
    test::start(settings);
    FakeTraffic::use();
    FakeTraffic::addCar(0, 100);
    FakeTraffic::addCar(1, 101);
    FakeTraffic::rides[FakeTraffic::player] = Entities::handle(0);
    test::put(values::entityRight, rightField);
    test::put(addresses::cameraForward, &look);
    ground = 0.0F;
    water = -100.0F;
    isBridge = false;
    nose = {.y = 1.0F};
    side = {.x = 1.0F};
    look = {.y = 1.0F};
    writeAxes();
    place() = {.z = standing};
    speed() = {};
    spins = 0;
    std::memset(engineData, 0, sizeof engineData);
    std::memset(engineList, 0, sizeof engineList);
    std::memset(waterData, 0, sizeof waterData);
    mission = 0;
    Seat::use();
    Seat::result = static_cast<uint32_t>(-1);
    Health::use();
    Health::result = 200;
    HasNitrous::use();
    SetNitrous::use();
    Dents::use();
    Solid::use();
    Breakable::use();
    SolidParts::use();
    Soft::use();
    Breath::use();
    DriveAim::use();
    test::put(menu::addresses::missionFlag, &mission);
    test::put(
        natives::frameTime, +[](NativeContext *context) { std::memcpy(context->result, &step, sizeof step); });
    test::put(natives::surfaceHeight, answerSurface);
    test::put(
        natives::entityHeight, +[](NativeContext *context) {
            const float height = place().z - ground;
            std::memcpy(context->result, &height, sizeof height);
        });
    test::put(
        natives::entitySpin, +[](NativeContext *context) {
            Vec3 spin;
            std::memcpy(&spin, &context->args[2], sizeof spin);
            spins++;
            nose = (nose + (cross(spin, nose) * step)).normalized();
            side = side + (cross(spin, side) * step);
            side = (side - (nose * side.dot(nose))).normalized();
            writeAxes();
        });
    test::put(menu::addresses::vehicleEngines, +[](uint32_t /*id*/) { return reinterpret_cast<uintptr_t>(engineData); });
    test::put(menu::addresses::entityWater, +[](uint32_t /*id*/) { return reinterpret_cast<uintptr_t>(waterData); });
    test::put(addresses::vehicleRiders, +[](uint32_t /*id*/) { return reinterpret_cast<uintptr_t>(riders); });
    test::put(menu::values::vehicleStopped, 0x40);
    std::memset(riders, 0, sizeof riders);
    stopped() = {.reasons = 0, .asked = 0, .main = 11, .isReady = 1, .hasChanged = 0};
    test::put(
        menu::natives::vehicleNitrousRoom, +[](NativeContext *context) {
            std::memcpy(engineData + offsetof(EngineData, nitroRoom), &context->args[2], sizeof(float));
            HasNitrous::result = engineData[offsetof(EngineData, nitroRoom) + 3] != 0 ? 1 : 0;
        });
}

/* A frame of the menu, and then one of the world. Returns the buttons that the game did not see. */
uint32_t live(uint32_t buttons = 0) {
    const uint32_t hidden = test::frame(buttons);
    speed().z -= gravity * step;
    place() = place() + (speed() * step);
    const float floor = std::fmax(ground, isBridge ? water : ground) + standing;
    if (place().z < floor) {
        place().z = floor;
        speed().z = std::fmax(speed().z, 0.0F);
    }
    return hidden;
}

void live(int32_t frames, uint32_t buttons) {
    for (int32_t i = 0; i < frames; i++) {
        live(buttons);
    }
}

constexpr int8_t pulled = 110;

void takeOff() {
    speed() = {.y = 30.0F};
    test::game.leftStick = {.x = 0, .y = pulled};
    live(60, buttons::r2);
    test::game.leftStick = {};
}

float roomLeft() {
    float room = 0.0F;
    std::memcpy(&room, engineData + offsetof(EngineData, nitroRoom), sizeof room);
    return room;
}

void setTank(float level, float room) {
    std::memcpy(engineData + offsetof(EngineData, nitro), &level, sizeof level);
    std::memcpy(engineData + offsetof(EngineData, nitroRoom), &room, sizeof room);
    HasNitrous::result = room > 0.0F ? 1 : 0;
}

void setModel(VehicleModel model) {
    const auto number = static_cast<uint64_t>(model);
    std::memcpy(otherKind + 0x60, &number, sizeof number);
    Entities::set(0, 0x20, static_cast<const uint8_t *>(otherKind));
}

/* Lies on its roof or side. */
void lay(const Vec3 &toTheRight) {
    nose = {.y = 1.0F};
    side = toTheRight;
    writeAxes();
}

} // namespace

/* --- Nitro ------------------------------------------------------------------------------------- */

TEST(fillsOnlyATankThatIsThere) {
    begin("nitro_full=1\n");
    test::frames(20);
    CHECK_EQUAL(SetNitrous::count, 0);
    CHECK(roomLeft() == 0.0F);
    setTank(1.0F, 4.0F);
    test::frames(20);
    CHECK(SetNitrous::count > 0);
    CHECK(SetNitrous::argument<float>(2) == 1.0F);
    CHECK(roomLeft() == 4.0F);
}

TEST(givesATankAndTakesItBack) {
    begin("nitro_for_all=1\n");
    test::frames(20);
    CHECK(roomLeft() == 5.0F);
    FakeTraffic::rides[FakeTraffic::player] = {}; /* gets out, and in again */
    test::frames(20);
    CHECK(roomLeft() == 5.0F);
    FakeTraffic::rides[FakeTraffic::player] = Entities::handle(0);
    test::frames(20);
    turnSwitchesOff(false);
    test::frames(5);
    CHECK(roomLeft() == 0.0F);
}

TEST(aRealTankIsNotTakenAway) {
    begin("nitro_for_all=1\n");
    setTank(1.0F, 4.0F); /* one from the workshop */
    test::frames(20);
    turnFeaturesOff();
    test::frames(5);
    CHECK(roomLeft() == 4.0F);

    begin("nitro_for_all=1\n");
    test::frames(20);
    setTank(1.0F, 9.0F); /* the workshop put one in meanwhile */
    turnFeaturesOff();
    test::frames(5);
    CHECK(roomLeft() == 9.0F);
}

TEST(readsHowMuchNitroIsLeft) {
    begin("");
    float level = -1.0F;
    CHECK(!nitro::readLevel(Vehicle(Entities::handle(0)), level));
    setTank(1.0F, 4.0F);
    CHECK(nitro::readLevel(Vehicle(Entities::handle(0)), level));
    CHECK(level == 0.25F);
    setTank(9.0F, 4.0F); /* no level */
    CHECK(!nitro::readLevel(Vehicle(Entities::handle(0)), level));
    setTank(NAN, 4.0F);
    CHECK(!nitro::readLevel(Vehicle(Entities::handle(0)), level));
    CHECK(!nitro::readLevel(Vehicle(), level));
}

/* --- Speed limiter ----------------------------------------------------------------------------- */

TEST(limitsOnlyTheSpeedOnTheGround) {
    begin("speed_limiter=1\nspeed_limit=100\n");
    speed() = {.x = 30.0F, .y = 40.0F, .z = -20.0F};
    test::frames(2);
    CHECK(std::fabs(std::hypot(speed().x, speed().y) - (100.0F / 3.6F)) < 0.1F);
    CHECK(speed().z == -20.0F);
    CHECK(std::fabs((speed().y / speed().x) - (40.0F / 30.0F)) < 0.01F);
    speed() = {.y = 20.0F};
    test::frames(2);
    CHECK(speed().y == 20.0F);
    Seat::result = 0; /* somebody else drives */
    speed() = {.y = 60.0F};
    test::frames(2);
    CHECK(speed().y == 60.0F);
}

/* --- Flying car -------------------------------------------------------------------------------- */

TEST(aCarTakesOffFliesAndLands) {
    begin("flying_car=1\n");
    speed() = {.y = 30.0F};
    live(60, buttons::r2);
    CHECK(place().z < 1.0F); /* the stick is not pulled */
    takeOff();
    CHECK(place().z > 3.0F);
    const float before = place().z;
    live(240, buttons::r2);
    CHECK(place().z > before - 1.0F); /* it does not fall */
    CHECK(roofUp() > 0.9F);
    CHECK(speed().length() > 30.0F);
    CHECK(speed().length() <= (200.0F / 3.6F) + 1.0F);
    CHECK(live(buttons::l1) & buttons::l1);
    CHECK(live(buttons::r1) & buttons::r1);
    CHECK(!(live(buttons::r2) & buttons::r2));

    test::game.leftStick = {.x = 0, .y = -60};
    for (int32_t i = 0; i < 2000 && place().z > standing + 0.1F; i++) {
        live(buttons::l2);
    }
    test::game.leftStick = {};
    live(30, 0);
    CHECK(place().z < 1.0F);
    const int32_t turned = spins;
    CHECK(!(live(buttons::r1) & buttons::r1)); /* the handbrake again */
    live(30, 0);
    CHECK_EQUAL(spins, turned);
}

TEST(aCarStaysInTheAirOnlyWhileItIsFlown) {
    const auto isLeftAlone = [] {
        const int32_t turned = spins;
        live(10, buttons::r2);
        return spins == turned;
    };
    begin("flying_car=1\n");
    takeOff();
    CHECK(!isLeftAlone());
    turnSwitchesOff(false);
    CHECK(isLeftAlone());

    begin("flying_car=1\n");
    takeOff();
    Health::result = 0;
    CHECK(isLeftAlone());

    begin("flying_car=1\n");
    takeOff();
    FakeTraffic::rides[FakeTraffic::player] = {};
    CHECK(isLeftAlone());

    begin("flying_car=1\n");
    takeOff();
    Seat::result = 0;
    CHECK(isLeftAlone());

    begin("flying_car=1\n");
    takeOff();
    test::game.loading = 1;
    CHECK(isLeftAlone());
}

TEST(aircraftAndBoatsAreNoFlyingCars) {
    begin("flying_car=1\ndrive_on_water=1\nhydraulics=1\ntwo_wheels=1\n");
    setModel(VehicleModel::Buzzard); /* the UFO too */
    takeOff();
    CHECK_EQUAL(spins, 0);
    CHECK(!(live(buttons::l1 | buttons::r1) & (buttons::l1 | buttons::r1)));
}

TEST(fliesWhereTheCameraLooks) {
    begin("flying_car=1\nflying_car_style=1\n");
    look = {.x = 1.0F};
    live(30, 0);
    CHECK(place().z < 1.0F);
    CHECK(live(buttons::r1) & buttons::r1);
    live(60, buttons::r1);
    CHECK(place().z > 2.0F);
    CHECK(speed().x > 20.0F);
    CHECK(!(live() & buttons::r1));
}

TEST(theLimiterDoesNotHoldAFlyingCar) {
    begin("flying_car=1\nspeed_limiter=1\nspeed_limit=80\n");
    takeOff();
    live(120, buttons::r2);
    CHECK(place().z > 3.0F);
    CHECK(speed().length() * 3.6F > 90.0F);
}

/* --- Water ------------------------------------------------------------------------------------- */

TEST(aCarDrivesOnTheWater) {
    begin("drive_on_water=1\n");
    ground = -20.0F;
    water = 0.0F;
    place() = {.z = -1.0F}; /* it has just fallen in */
    live(240, buttons::r2);
    CHECK(std::fabs(place().z - 0.6F) < 0.2F);
    CHECK(speed().y > 20.0F);
    test::game.leftStick = {.x = 100, .y = 0};
    live(60, buttons::r2);
    test::game.leftStick = {};
    CHECK(nose.x > 0.3F); /* to the right */
    live(300, buttons::l2);
    CHECK(speed().dot(nose) < 0.0F); /* backwards */
}

TEST(landAndBridgesAreNoWater) {
    begin("drive_on_water=1\n");
    live(30, buttons::r2);
    CHECK_EQUAL(spins, 0);
    ground = -20.0F;
    water = 0.0F;
    isBridge = true;
    place() = {.z = standing};
    live(30, buttons::r2);
    CHECK_EQUAL(spins, 0);
    isBridge = false;
    ground = -0.3F; /* a puddle */
    place() = {.z = 0.3F};
    live(30, buttons::r2);
    CHECK_EQUAL(spins, 0);
    ground = -20.0F;
    place() = {.z = 8.0F}; /* high above the sea */
    speed() = {};
    live(5, buttons::r2);
    CHECK_EQUAL(spins, 0);
}

TEST(aCarDrivesOnTheBottom) {
    begin("drive_under_water=1\n");
    const uint32_t engines = 2;
    const uint8_t *const first = engineList;
    std::memcpy(engineData + offsetof(EngineData, engines), &engines, sizeof engines);
    std::memcpy(engineData + offsetof(EngineData, firstEngine), &first, sizeof first);
    test::frames(20);
    CHECK_EQUAL(Breath::count, 0);
    stopped() = {.reasons = 0x24, .asked = 0, .main = 5, .isReady = 1, .hasChanged = 0};
    test::frames(3);
    CHECK_EQUAL(stopped().reasons, 0x24U); /* not in the water */

    const float deep = 1.0F;
    std::memcpy(waterData + offsetof(Water, depth), &deep, sizeof deep);
    waterData[offsetof(Water, flags)] = Water::isFloating | 0x10;
    engineList[engineStride + brokenField] = 1;
    test::frames(20);
    CHECK_EQUAL(waterData[offsetof(Water, flags)], 0x10);
    CHECK_EQUAL(engineList[engineStride + brokenField], 0);
    CHECK_EQUAL(stopped().reasons, 0U);
    CHECK_EQUAL(stopped().main, 11U);
    CHECK_EQUAL(stopped().hasChanged, 1);
    stopped() = {.reasons = 0x21, .asked = 0, .main = 0, .isReady = 1, .hasChanged = 0}; /* every frame anew */
    test::frame();
    CHECK_EQUAL(stopped().reasons, 1U); /* the other reason is not the menu's */
    CHECK_EQUAL(stopped().main, 0U);
    stopped() = {.reasons = 0x20, .asked = 0, .main = 77, .isReady = 1, .hasChanged = 0}; /* something else is there */
    test::frame();
    CHECK_EQUAL(stopped().reasons, 0x20U);
    CHECK(Breath::count > 1); /* again and again, as the game may forget it */
    CHECK(Breath::argument<float>(2) > 1000.0F);

    /* Endless breath is another reason for the same, so its end does not take the air away. */
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Endless breath"));
    test::frames(3);
    CHECK(test::choose("Endless breath"));
    test::frames(3);
    CHECK(Breath::argument<float>(2) > 1000.0F);

    test::press(test::openCombo);
    FakeTraffic::rides[FakeTraffic::player] = {}; /* gets out and swims */
    test::frames(3);
    CHECK(Breath::argument<float>(2) == -1.0F);
    CHECK_EQUAL(waterData[offsetof(Water, flags)], Water::isFloating | 0x10);
}

TEST(onTheWaterOrUnderIt) {
    begin("");
    test::putRest(needs<waterDrive::topNeeds, waterDrive::belowNeeds>);
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Flying car, water and stunts"));
    CHECK(test::choose("Drive on water"));
    CHECK(test::choose("Drive under water"));
    test::press(test::openCombo);
    test::frames(200);
    CHECK(test::game.saved.find("drive_under_water=1") != std::string::npos);
    CHECK(test::game.saved.find("drive_on_water=1") == std::string::npos);
}

/* --- Stunts ------------------------------------------------------------------------------------ */

TEST(l1MakesTheCarHop) {
    begin("hydraulics=1\n");
    test::frames(3);
    test::game.leftStick = {.x = 100, .y = 0};
    CHECK(live(buttons::l1) & buttons::l1);
    test::game.leftStick = {};
    CHECK(side.z < 0.0F); /* leans to the right */
    turnSwitchesOff(false);
    test::frames(3);
    CHECK(!(live(buttons::l1) & buttons::l1));
}

TEST(drivesOnTwoWheelsWhileR1IsHeld) {
    const struct {
        const char *settings;
        bool isSide;
        float lean;
    } ways[] = {
        {"two_wheels=1\ntwo_wheels_which=0\n", true, 0.5F},
        {"two_wheels=1\ntwo_wheels_which=1\n", true, -0.5F},
        {"two_wheels=1\ntwo_wheels_which=2\n", false, 0.5F},
        {"two_wheels=1\ntwo_wheels_which=3\n", false, -0.5F},
    };
    for (const auto &way : ways) {
        begin(way.settings);
        live(10, 0);
        CHECK_EQUAL(spins, 0);
        CHECK(live(buttons::r1) & buttons::r1);
        live(120, buttons::r1);
        CHECK(std::fabs((way.isSide ? side.z : nose.z) - way.lean) < 0.05F);
        const int32_t turned = spins;
        live(10, 0);
        CHECK_EQUAL(spins, turned);
    }
}

TEST(turnsUprightFromTheRoofAndEitherSide) {
    for (const Vec3 &way : {Vec3{.x = -1.0F}, Vec3{.x = 0.01F, .z = 1.0F}, Vec3{.x = 0.01F, .z = -1.0F}}) {
        begin("turns_upright=1\n");
        lay(way.normalized());
        live(60, 0);
        CHECK_EQUAL(spins, 0); /* it waits, as a car may still roll */
        live(200, 0);
        CHECK(roofUp() > 0.9F);
        const int32_t turned = spins;
        live(200, 0);
        CHECK_EQUAL(spins, turned);
    }
    begin("");
    lay({.x = -1.0F});
    live(260, 0);
    CHECK_EQUAL(spins, 0);
}

TEST(doesATrickOnlyFromTheGround) {
    begin("");
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Flying car, water and stunts"));
    CHECK(test::choose("Trick"));
    CHECK(speed().z > 4.0F);
    place().z = 5.0F;
    speed() = {};
    CHECK(test::choose("Trick"));
    CHECK(speed().z == 0.0F);
    CHECK_EQUAL(test::game.help, "Wait until it is on its wheels.");
    FakeTraffic::rides[FakeTraffic::player] = {};
    CHECK(test::choose("Trick"));
    CHECK_EQUAL(test::game.help, "Sit at the wheel of a car first.");
}

/* --- No dents ---------------------------------------------------------------------------------- */

namespace {

bool isAsTheGameHasIt() {
    return Dents::args[2].u == 1 && Solid::args[2].u == 0 && Breakable::args[2].u == 1 && SolidParts::args[2].u == 0 &&
           Soft::args[2].u == 1;
}

bool isHard() {
    return Dents::args[2].u == 0 && Solid::args[2].u == 1 && Breakable::args[2].u == 0 && SolidParts::args[2].u == 1 &&
           Soft::args[2].u == 0;
}

} // namespace

TEST(noDentsIsPutBack) {
    begin("");
    test::frames(20);
    CHECK_EQUAL(Dents::count, 0);

    begin("no_dents=1\n");
    test::frames(5);
    CHECK(isHard());
    FakeTraffic::rides[FakeTraffic::player] = {};
    test::frames(2);
    CHECK(isAsTheGameHasIt());
    CHECK_EQUAL(Dents::args[0].u, Entities::handle(0).lo);

    FakeTraffic::rides[FakeTraffic::player] = Entities::handle(1);
    test::frames(5);
    CHECK(isHard());
    CHECK_EQUAL(Dents::args[0].u, Entities::handle(1).lo);
    turnSwitchesOff(false);
    test::frames(2);
    CHECK(isAsTheGameHasIt());
}

/* --- With the rest ----------------------------------------------------------------------------- */

TEST(theCarThatDrivesItselfIsLeftAlone) {
    begin("flying_car=1\nspeed_limiter=1\nspeed_limit=50\nturns_upright=1\nhydraulics=1\n");
    using IsSet = test::Recorded<menu::natives::waypointIsSet>;
    using Mark = test::Recorded<menu::natives::waypointPlace>;
    IsSet::use();
    Mark::use();
    IsSet::result = 1;
    Mark::result = __builtin_bit_cast(uint32_t, 5000.0F);
    test::putRest(needs<menu::natives::pedDriveAround, menu::natives::pedDriveTo, menu::natives::pedDriveSpeed,
                        menu::natives::vehicleForgetOrders, menu::natives::vehicleFreeControls, natives::pedClearTasks>);
    CHECK(!isAutoDriving());
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Drive to the waypoint"));
    CHECK(test::choose("Drive me there"));
    test::press(test::openCombo);
    CHECK(isAutoDriving());
    speed() = {.y = 30.0F};
    CHECK(!(test::frame(buttons::l1) & buttons::l1));
    CHECK(speed().y == 30.0F);
    CHECK_EQUAL(spins, 0);
}
