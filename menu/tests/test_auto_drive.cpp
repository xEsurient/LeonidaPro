#include "check.hpp"
#include "fake_traffic.hpp"

/* The vehicle that drives itself to the waypoint. */

using namespace ol;

namespace {

using Around = test::Recorded<menu::natives::pedDriveAround>;
using To = test::Recorded<menu::natives::pedDriveTo>;
using Speed = test::Recorded<menu::natives::pedDriveSpeed>;
using ForgetOrders = test::Recorded<menu::natives::vehicleForgetOrders>;
using FreeControls = test::Recorded<menu::natives::vehicleFreeControls>;
using ClearTasks = test::Recorded<natives::pedClearTasks>;
using Seat = test::Recorded<menu::natives::pedSeat>;
using IsSet = test::Recorded<menu::natives::waypointIsSet>;
using Mark = test::Recorded<menu::natives::waypointPlace>;
using Health = test::Recorded<natives::entityHealth>;

uint64_t bitsOf(float number) {
    return __builtin_bit_cast(uint32_t, number);
}

void mark(float x, float y) {
    IsSet::result = 1;
    Mark::result = bitsOf(x) | (bitsOf(y) << 32U);
}

void begin() {
    test::start();
    FakeTraffic::use();
    FakeTraffic::addCar(0, 100);
    FakeTraffic::rides[FakeTraffic::player] = FakeTraffic::Entities::handle(0);
    Around::use();
    To::use();
    Speed::use();
    ForgetOrders::use();
    FreeControls::use();
    ClearTasks::use();
    Seat::use();
    IsSet::use();
    Mark::use();
    Health::use();
    Health::result = 200;
    Seat::result = static_cast<uint32_t>(-1);
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Driving"));
    CHECK(test::choose("Drive to the waypoint"));
}

void go() {
    mark(1000.0F, 0.0F);
    CHECK(test::choose("Drive me there"));
    test::press(test::openCombo); /* closes the menu */
    FakeTraffic::speeds[0] = {.x = 20.0F};
    test::frames(40);
}

/* Whether the player has the wheel, and the vehicle no orders. */
bool isFree() {
    return ClearTasks::count == 1 && ForgetOrders::count >= 1 && FreeControls::count == ForgetOrders::count;
}

} // namespace

TEST(saysWhyItCannotDrive) {
    begin();
    CHECK(test::choose("Drive me there"));
    CHECK_EQUAL(test::game.help, "Set a waypoint on the map first.");
    mark(1000.0F, 0.0F);
    Seat::result = 0;
    test::frames(5);
    CHECK(test::choose("Drive me there"));
    CHECK_EQUAL(test::game.help, "Sit at the wheel of a vehicle first.");
    FakeTraffic::rides[FakeTraffic::player] = {};
    CHECK(test::choose("Drive me there"));
    CHECK_EQUAL(Around::count + To::count, 0);
}

TEST(drivesThereAndStops) {
    begin();
    go();
    CHECK_EQUAL(Around::count, 1);
    CHECK_EQUAL(Around::args[2].u, FakeTraffic::Entities::handle(0).lo);
    CHECK(Around::argument<float>(4) == 22.0F);
    CHECK_EQUAL(Around::args[5].i, 786603 | 0x4000000);
    CHECK_EQUAL(Around::args[6].i, 1);
    CHECK_EQUAL(ClearTasks::count, 0);

    FakeTraffic::places[0] = {.x = 950.0F};
    test::frames(40);
    CHECK(Speed::argument<float>(2) == 11.0F); /* slower at the end */
    FakeTraffic::places[0] = {.x = 990.0F};
    test::frames(40);
    CHECK_EQUAL(test::game.help, "You have arrived.");
    CHECK(isFree());
    test::frames(200);
    CHECK(FakeTraffic::speeds[0].x < 1.0F);
    CHECK_EQUAL(ForgetOrders::count, 2); /* once more, and then never again */
    CHECK_EQUAL(Around::count, 1);
}

TEST(thePlayerTakesTheWheel) {
    for (const uint32_t button : {buttons::l2, buttons::r2, buttons::r1, buttons::triangle}) {
        begin();
        go();
        test::frame(button);
        CHECK_EQUAL(test::game.help, "You drive again.");
        CHECK(isFree());
        test::frames(60);
        CHECK(FakeTraffic::speeds[0].x == 20.0F); /* no brakes */
    }
}

/* R1 also belongs to the hotkeys. */
TEST(aHotkeyDoesNotTakeTheWheel) {
    begin();
    offerHotkey(buttons::padUp, "settings/theme");
    go();
    test::frame(buttons::r3);
    test::frame(buttons::r3 | buttons::r1);
    test::frame(buttons::r3 | buttons::r1 | buttons::padUp);
    test::frame(buttons::r3 | buttons::r1);
    test::frame(buttons::r1);
    test::frame();
    CHECK(!isFree());
    test::frame(buttons::r1);
    CHECK(isFree());
    test::frame();
}

TEST(aButtonHeldFromBeforeDoesNotCount) {
    begin();
    mark(1000.0F, 0.0F);
    CHECK(test::select("Drive me there"));
    test::frame(buttons::r2);
    test::frame(buttons::r2 | buttons::cross);
    for (int32_t i = 0; i < 10; i++) {
        test::frame(buttons::r2);
    }
    CHECK_EQUAL(Around::count, 1);
    CHECK_EQUAL(ClearTasks::count, 0);
    test::frames(3);
    test::frame(buttons::r2);
    CHECK(isFree());
}

TEST(triesAnotherWayWhenItIsStuckAndThenGivesUp) {
    begin();
    go();
    FakeTraffic::speeds[0] = {};
    test::frames(700); /* a red light */
    CHECK_EQUAL(To::count, 0);
    test::frames(1000);
    CHECK_EQUAL(To::count, 1);
    CHECK(To::argument<Vec3>(4).x == 1000.0F);
    test::frames(800);
    CHECK_EQUAL(test::game.help, "It cannot get through. You drive again.");
    CHECK(isFree());
}

TEST(followsAWaypointThatMovesAndStopsWithoutOne) {
    begin();
    go();
    mark(1000.0F, 500.0F);
    test::frames(40);
    CHECK_EQUAL(Around::count, 2);
    IsSet::result = 0;
    test::frames(40);
    CHECK_EQUAL(test::game.help, "The waypoint is gone. You drive again.");
    CHECK(isFree());
}

TEST(endsWhenThePlayerLeavesTheCar) {
    begin();
    go();
    FakeTraffic::rides[FakeTraffic::player] = {};
    test::frames(40);
    CHECK_EQUAL(ClearTasks::count, 0); /* the player does something else already */
    CHECK_EQUAL(ForgetOrders::count, 2);
    CHECK(FakeTraffic::speeds[0].x == 20.0F);
}

TEST(everythingOffAlsoStopsTheDrive) {
    begin();
    go();
    test::openMenu();
    test::press(buttons::circle);
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
    CHECK(isFree());
}

TEST(everythingOffAlsoEndsTheAlarmAndTheLights) {
    using Lights = test::Recorded<menu::natives::vehicleSetLights>;
    using Indicator = test::Recorded<menu::natives::vehicleIndicator>;
    using SetAlarm = test::Recorded<menu::natives::vehicleSetAlarm>;
    using AlarmOn = test::Recorded<menu::natives::vehicleAlarmOn>;
    using StartAlarm = test::Recorded<menu::natives::vehicleStartAlarm>;
    begin();
    Lights::use();
    Indicator::use();
    SetAlarm::use();
    AlarmOn::use();
    StartAlarm::use();
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Doors, lights and windows"));
    CHECK(test::choose("Alarm"));
    CHECK(test::select("Lights"));
    test::press(buttons::padRight);
    CHECK(test::select("Indicators"));
    test::press(buttons::padRight);
    test::frames(20);
    CHECK(StartAlarm::count > 0);
    CHECK_EQUAL(Lights::args[2].i, 1);
    CHECK_EQUAL(Indicator::args[3].i, 1);
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
    test::frames(2);
    CHECK(SetAlarm::count > 0);
    CHECK_EQUAL(SetAlarm::args[2].i, 0);
    CHECK_EQUAL(Lights::args[2].i, 0);
    CHECK_EQUAL(Indicator::args[3].i, 0);
    const int32_t alarms = StartAlarm::count;
    test::frames(40);
    CHECK_EQUAL(StartAlarm::count, alarms);
}

TEST(anotherSaveDoesNotInheritThePreviousRoute) {
    begin();
    go();
    test::game.loading = 1;
    test::frame();
    FakeTraffic::places[0] = {.x = 990.0F};
    test::game.loading = 0;
    test::frames(80);
    CHECK_EQUAL(ClearTasks::count, 0);
    CHECK_EQUAL(ForgetOrders::count, 0);
    CHECK(FakeTraffic::speeds[0].x == 20.0F);
}
