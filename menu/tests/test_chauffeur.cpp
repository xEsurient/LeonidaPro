#include "check.hpp"
#include "fake_traffic.hpp"

#include "common/fight.hpp"

#include <algorithm>
#include <cstring>

/* Somebody else drives the player to the waypoint. */

using namespace ol;

namespace {

using Around = test::Recorded<menu::natives::pedDriveAround>;
using To = test::Recorded<menu::natives::pedDriveTo>;
using Speed = test::Recorded<menu::natives::pedDriveSpeed>;
using ForgetOrders = test::Recorded<menu::natives::vehicleForgetOrders>;
using FreeControls = test::Recorded<menu::natives::vehicleFreeControls>;
using ClearTasks = test::Recorded<natives::pedClearTasks>;
using IsSet = test::Recorded<menu::natives::waypointIsSet>;
using Mark = test::Recorded<menu::natives::waypointPlace>;
using Skill = test::Recorded<menu::natives::pedDriverSkill>;
using Ignore = test::Recorded<menu::natives::pedIgnoreEvents>;
using Flag = test::Recorded<natives::pedSetFlag>;
using Lock = test::Recorded<menu::natives::vehicleLock>;
using OnlyDriver = test::Recorded<menu::natives::vehicleOnlyDriver>;
using Group = test::Recorded<natives::pedSetGroup>;
using WalkTo = test::Recorded<natives::pedWalkTo>;
using Invincible = test::Recorded<natives::entityInvincible>;
using ModelLoaded = test::Recorded<natives::modelLoaded>;
using OutfitLoaded = test::Recorded<natives::outfitLoaded>;

constexpr int32_t driver = 3; /* the slot of who comes */
constexpr int32_t me = FakeTraffic::player;
constexpr int32_t nobody = -5;

int32_t seatOf[FakeTraffic::size + 1];
uint32_t riders[8]; /* who sits where, from the driver's seat on */
int32_t made;
int32_t removed;
int32_t left;
bool canSit;
int32_t warps; /* of the player, by Player::enter() */
bool isDriverDead;

const uint64_t clerk = hashOf("s_m_x_aa_officeworkermid_00");
const uint32_t place = 11;
uint32_t outside;

/* The game's hash table of models: one bucket with one model. */
struct ModelTable {
    uint32_t unknown1 = 0;
    uint32_t buckets = 1; /* the table starts here */
    uint32_t unknown2 = 0;
    uint32_t count = 1;
    const uint64_t *models = &clerk;
    uint64_t unknown3 = 0;
    const uint32_t *places = &place;
    uint8_t unknown4[0x38] = {};
} table;

void sit(int32_t who, int32_t seat) {
    seatOf[who] = seat;
    for (uint32_t &rider : riders) {
        rider = 0x1ffff;
    }
    for (int32_t i = 0; i <= FakeTraffic::size; i++) {
        if (seatOf[i] != nobody) {
            riders[seatOf[i] + 1] = static_cast<uint32_t>(i);
        }
    }
    FakeTraffic::rides[who] = seat == nobody ? Handle{} : FakeTraffic::Entities::handle(0);
}

void mark(float x) {
    IsSet::result = 1;
    Mark::result = __builtin_bit_cast(uint32_t, x);
}

void begin() {
    alignas(8) static uint8_t data[0x40];
    static const uint8_t *layout = data + 0x20;
    test::start();
    FakeTraffic::use();
    FakeTraffic::addCar(0, 100);
    for (int32_t &seat : seatOf) {
        seat = nobody;
    }
    made = removed = left = warps = 0;
    canSit = true;
    sit(me, seats::driver);
    Around::use();
    To::use();
    Speed::use();
    ForgetOrders::use();
    FreeControls::use();
    ClearTasks::use();
    IsSet::use();
    Mark::use();
    isDriverDead = false;
    test::put(natives::entityHealth, +[](NativeContext *context) {
        context->result[0].u = isDriverDead && FakeTraffic::slotOf(context) == driver ? 0 : 200;
    });
    Lock::use();
    OnlyDriver::use();
    Group::use();
    Invincible::use();
    Skill::use();
    Ignore::use();
    Flag::use();
    WalkTo::use();
    ModelLoaded::use();
    ModelLoaded::result = 1;
    OutfitLoaded::use();
    OutfitLoaded::result = 1;
    test::put(menu::natives::pedSeat, +[](NativeContext *context) {
        context->result[0].i = seatOf[FakeTraffic::slotOf(context)];
    });
    test::put(natives::pedIntoVehicle, +[](NativeContext *context) {
        if (canSit && riders[context->args[4].i + 1] == 0x1ffff) {
            sit(FakeTraffic::slotOf(context), static_cast<int32_t>(context->args[4].i));
        }
    });
    test::put(natives::pedSeat, +[](NativeContext *context) {
        warps++;
        if (riders[context->args[4].i + 1] == 0x1ffff) {
            sit(me, static_cast<int32_t>(context->args[4].i));
        }
    });
    test::put(menu::natives::pedLeaveVehicle, +[](NativeContext *context) {
        left++;
        sit(FakeTraffic::slotOf(context), nobody);
    });
    /* A car with four seats. */
    std::memcpy(data, &layout, sizeof layout);
    data[0x20] = 4;
    test::put(addresses::vehicleData, +[](uint32_t) { return reinterpret_cast<uintptr_t>(data); });
    test::put(values::vehicleLayout, 0);
    test::put(values::layoutSeats, 0);
    test::put(addresses::vehicleRiders, +[](uint32_t) { return reinterpret_cast<uintptr_t>(riders); });
    test::put(values::vehicleSeats, 0);
    /* People come out of nowhere, and go there again. */
    test::put(addresses::outfitFind, +[](uint64_t, uint32_t look) { return Outfit{.id = 1, .variant = look}; });
    test::put(addresses::outfitLoad, +[](const Outfit *) {});
    test::put(addresses::outfitRelease, +[](const Outfit *) {});
    test::put(addresses::personCreate, +[](const uint8_t *) {
        made++;
        isDriverDead = false;
        FakeTraffic::addPerson(driver);
        return FakeTraffic::Entities::object(driver);
    });
    test::put(addresses::personAdd, +[](uintptr_t) {});
    test::put(addresses::entityDelete, +[](uintptr_t object) {
        if (object == FakeTraffic::Entities::object(driver)) {
            removed++;
            sit(driver, nobody);
        }
    });
    test::put(addresses::modelTable, &table.buckets);
    test::put(addresses::outside, &outside);
    test::putRest(needs<personNeeds, Entity::removeNeeds, Person::enterNeeds, menu::natives::pedGroup,
                        Entity::invincibleNeeds, Player::enterNeeds>);
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Drive to the waypoint"));
}

void go() {
    mark(1000.0F);
    CHECK(test::choose("Get a driver"));
    test::frames(120);
    CHECK_EQUAL(test::game.help, "Your driver takes you to the waypoint.");
    FakeTraffic::speeds[0] = {.x = 20.0F};
}

} // namespace

TEST(aDriverTakesThePlayerThereAndLeaves) {
    begin();
    go();
    CHECK_EQUAL(made, 1);
    CHECK_EQUAL(seatOf[me], seats::passenger);
    CHECK_EQUAL(seatOf[driver], seats::driver);
    CHECK_EQUAL(Around::count, 1);
    CHECK_EQUAL(Around::args[0].u, FakeTraffic::Entities::handle(driver).lo);
    CHECK_EQUAL(Ignore::args[2].i, 1);
    test::press(test::openCombo);
    test::frame(buttons::r2); /* a passenger may shoot */
    test::frames(100);
    CHECK_EQUAL(ClearTasks::count, 0);
    CHECK_EQUAL(left, 0);
    FakeTraffic::places[0] = {.x = 990.0F};
    test::frames(35);
    CHECK_EQUAL(test::game.help, "You have arrived.");
    CHECK_EQUAL(left, 0); /* not before it stands */
    test::frames(100);
    CHECK_EQUAL(left, 1);
    CHECK_EQUAL(ClearTasks::args[0].u, FakeTraffic::Entities::handle(driver).lo);
    CHECK_EQUAL(Flag::args[3].i, 0); /* the player may take the wheel again */
    CHECK_EQUAL(removed, 0);
    test::frames(700);
    CHECK_EQUAL(removed, 1);
    test::frames(700);
    CHECK_EQUAL(removed, 1);
}

TEST(saysWhyNoDriverComes) {
    begin();
    CHECK(test::choose("Get a driver"));
    CHECK_EQUAL(test::game.help, "Set a waypoint on the map first.");
    mark(1000.0F);
    sit(4, 0);
    sit(5, 1);
    sit(6, 2);
    CHECK(test::choose("Get a driver"));
    CHECK_EQUAL(test::game.help, "There is no free seat for you beside a driver.");
    sit(me, nobody);
    CHECK(test::choose("Get a driver"));
    CHECK_EQUAL(test::game.help, "Get in a vehicle first.");
    sit(6, seats::driver);
    sit(me, 2);
    CHECK(test::choose("Get a driver"));
    CHECK_EQUAL(test::game.help, "Somebody else is at the wheel.");
    CHECK_EQUAL(made, 0);
}

TEST(aDriverComesToNoMission) {
    static uint8_t mission;
    mission = 1;
    begin();
    test::put(menu::addresses::missionFlag, &mission);
    mark(1000.0F);
    CHECK(test::choose("Get a driver"));
    CHECK_EQUAL(test::game.help, "Not during a mission.");
    mission = 0;
    go();
    mission = 1;
    test::frames(20);
    CHECK_EQUAL(test::game.help, "The driver stops for the mission.");
    test::frames(300);
    CHECK_EQUAL(left, 1);
    mission = 0;
}

TEST(aCompanionKeepsTheSeatBesideTheDriver) {
    begin();
    sit(4, seats::passenger);
    go();
    CHECK_EQUAL(seatOf[4], seats::passenger);
    CHECK_EQUAL(seatOf[me], 1);
}

TEST(aDriverStopsWhenThePlayerWants) {
    begin();
    go();
    CHECK(test::choose("Stop"));
    CHECK_EQUAL(test::game.help, "The driver stops and gets out.");
    test::frames(300);
    CHECK(FakeTraffic::speeds[0].x < 1.0F);
    CHECK_EQUAL(left, 1);
    test::frames(700);
    CHECK_EQUAL(removed, 1);
}

TEST(aDriverWhoCannotSitGoesAgain) {
    begin();
    canSit = false;
    mark(1000.0F);
    CHECK(test::choose("Get a driver"));
    test::frames(400);
    CHECK_EQUAL(test::game.help, "The driver could not take the wheel.");
    CHECK_EQUAL(removed, 1);
    CHECK_EQUAL(seatOf[me], seats::driver);
    CHECK_EQUAL(Around::count, 0);
}

TEST(everythingOffTakesTheDriverAwayAtOnce) {
    begin();
    go();
    for (int32_t i = 0; i < 2; i++) {
        test::press(buttons::circle);
    }
    CHECK(test::choose("Turn everything off"));
    CHECK_EQUAL(removed, 1);
    test::frames(300);
    CHECK_EQUAL(left, 0);
    CHECK_EQUAL(ForgetOrders::count, FreeControls::count);
    CHECK(ForgetOrders::count > 0);
}

TEST(aLoadingScreenForgetsTheDriver) {
    begin();
    go();
    test::game.loading = 1;
    test::frames(5);
    const int32_t orders = ForgetOrders::count + ClearTasks::count;
    test::frames(50);
    test::game.loading = 0;
    test::frames(300);
    CHECK_EQUAL(ForgetOrders::count + ClearTasks::count, orders);
    CHECK_EQUAL(removed + left, 0); /* the game takes everybody away itself */
}

TEST(oneWhoComesTooLateIsSentAway) {
    begin();
    ModelLoaded::result = 0;
    mark(1000.0F);
    CHECK(test::choose("Get a driver"));
    test::frames(10);
    CHECK(test::choose("Stop"));
    ModelLoaded::result = 1;
    test::frames(60);
    CHECK_EQUAL(made, removed);
    CHECK_EQUAL(seatOf[me], seats::driver);
}

TEST(aDriverIsOneOfThePlayersPeopleBehindLockedDoors) {
    begin();
    go();
    CHECK_EQUAL(Group::args[2].u, static_cast<uint64_t>(PersonGroup::Player));
    CHECK_EQUAL(Invincible::args[2].i, 1);
    CHECK_EQUAL(Lock::count, 0); /* not while others may still get in */
    test::frames(70);
    CHECK_EQUAL(Lock::count, 1);
    CHECK_EQUAL(Lock::args[2].i, 2);
    const int32_t flags = Flag::count;
    test::frames(30);
    CHECK(Flag::count > flags); /* the player stays beside the driver, also when the game forgets it */
    CHECK_EQUAL(Flag::args[3].i, 1);
    CHECK(test::choose("Stop"));
    test::frames(300);
    CHECK_EQUAL(Lock::args[2].i, 1);
}

TEST(aDriverWhoIsThrownOutGetsBackInOnce) {
    begin();
    go();
    test::frames(100);
    sit(driver, nobody);
    test::frames(6);
    CHECK_EQUAL(test::game.help, "Your driver gets back in.");
    test::frames(15);
    CHECK_EQUAL(seatOf[driver], seats::driver);
    CHECK_EQUAL(Around::count, 2);
    CHECK_EQUAL(made, 1);
    test::frames(100);
    sit(driver, nobody);
    test::frames(6);
    CHECK_EQUAL(test::game.help, "Your driver was thrown out again, so the ride ends.");
    test::frames(1000);
    CHECK_EQUAL(seatOf[driver], nobody);
    CHECK_EQUAL(removed, 1);
    CHECK_EQUAL(Lock::args[2].i, 1);
    CHECK_EQUAL(Flag::args[3].i, 0);
}

TEST(whoStealsTheWheelHasToGetOut) {
    constexpr int32_t thief = 5;
    begin();
    go();
    FakeTraffic::addPerson(thief);
    FakeTraffic::Entities::set(thief, 0x9c, static_cast<uint32_t>(thief));
    sit(driver, nobody);
    sit(thief, seats::driver);
    test::frames(30);
    CHECK_EQUAL(left, 1);
    CHECK_EQUAL(seatOf[thief], nobody);
    CHECK_EQUAL(seatOf[driver], seats::driver);
}

TEST(thePlayerWhoTookTheWheelMovesBackOnce) {
    begin();
    go();
    sit(driver, nobody);
    sit(me, seats::driver);
    test::frames(30);
    CHECK_EQUAL(seatOf[me], seats::passenger);
    CHECK_EQUAL(seatOf[driver], seats::driver);
    sit(driver, nobody);
    sit(me, seats::driver);
    test::frames(6);
    CHECK_EQUAL(test::game.help, "You have the wheel now.");
    test::frames(1000);
    CHECK_EQUAL(seatOf[me], seats::driver);
}

TEST(anotherOneComesForADeadDriver) {
    begin();
    go();
    isDriverDead = true;
    test::frames(6);
    CHECK_EQUAL(test::game.help, "Your driver is gone. Another one comes.");
    test::frames(120);
    CHECK_EQUAL(made, 2);
    CHECK_EQUAL(removed, 1);
    CHECK_EQUAL(seatOf[driver], seats::driver);
    CHECK_EQUAL(Around::count, 2);
    isDriverDead = true;
    test::frames(6);
    CHECK_EQUAL(made, 2);
    CHECK_EQUAL(test::game.help, "Your driver was thrown out again, so the ride ends.");
}

/* The game may put somebody back among the strangers. */
TEST(aDriverStaysAFriend) {
    begin();
    static uint64_t group;
    group = 0;
    test::put(menu::natives::pedGroup, +[](NativeContext *context) { context->result[0].u = group; });
    go();
    CHECK(Group::count > 0);
    CHECK_EQUAL(Group::args[2].u, static_cast<uint64_t>(PersonGroup::Player));
    group = static_cast<uint64_t>(PersonGroup::Player);
    test::frames(150);
    const int32_t before = Group::count;
    test::frames(300);
    CHECK_EQUAL(Group::count, before); /* not again and again */
    group = 0;
    test::frames(150);
    CHECK(Group::count > before);
}

/* --- The player gets out on the way ---------------------------------------------------------------- */

namespace {

/* A car that goes on for as long as its driver has something to do. */
struct Road {
    int32_t orders;
    int32_t clears;
    int32_t stubborn; /* so many times the driver goes on after what they do was cleared */
    bool drives;

    static constexpr int32_t forever = 1000000;

    void start(int32_t refusals = 0) {
        *this = {.orders = Around::count, .clears = ClearTasks::count, .stubborn = refusals, .drives = true};
    }

    /* Returns how far the car went. */
    float frames(int32_t count) {
        float way = 0.0F;
        for (int32_t i = 0; i < count; i++) {
            test::frame();
            if (ClearTasks::count > clears) {
                drives = stubborn > 0;
                stubborn -= drives ? 1 : 0;
            }
            drives = drives || Around::count > orders;
            clears = ClearTasks::count;
            orders = Around::count;
            Vec3 &speed = FakeTraffic::speeds[0];
            if (drives && seatOf[driver] == seats::driver && speed.x < 20.0F) {
                speed.x += 0.2F; /* 6 metres per second, each second */
            }
            FakeTraffic::places[0].x += speed.x / 30.0F;
            way += speed.x / 30.0F;
        }
        return way;
    }
} road;

void getOut(int32_t refusals = 0) {
    begin();
    go();
    road.start(refusals);
    road.frames(70);
    CHECK_EQUAL(Lock::args[2].i, 2);
    FakeTraffic::places[0] = {};
    sit(me, nobody);
}

/* All that was changed is as before. */
void checkEnd() {
    road.frames(900);
    CHECK_EQUAL(removed, 1);
    CHECK_EQUAL(seatOf[driver], nobody);
    CHECK_EQUAL(Lock::args[2].i, 1);
    CHECK_EQUAL(Flag::args[3].i, 0);
    CHECK_EQUAL(ForgetOrders::count, FreeControls::count);
    CHECK(FakeTraffic::speeds[0].x < 0.6F);
    const int32_t orders = ForgetOrders::count + ClearTasks::count;
    road.frames(200);
    CHECK_EQUAL(ForgetOrders::count + ClearTasks::count, orders); /* and is left alone */
}

} // namespace

TEST(theDriverWaitsAndDrivesOn) {
    getOut();
    CHECK(road.frames(60) < 10.0F);
    CHECK_EQUAL(test::game.help, "Your driver waits. Get back in to drive on.");
    CHECK_EQUAL(Lock::args[2].i, 1);
    CHECK_EQUAL(Flag::args[3].i, 0);
    CHECK(road.frames(1500) < 0.5F);
    CHECK_EQUAL(left + removed, 0);
    CHECK_EQUAL(seatOf[driver], seats::driver);
    CHECK_EQUAL(ClearTasks::count, 1); /* once is enough here */
    mark(1500.0F); /* another place meanwhile */
    sit(me, 1);
    road.frames(10);
    CHECK_EQUAL(test::game.help, "Your driver drives on.");
    CHECK_EQUAL(Around::count, 2);
    CHECK(road.frames(120) > 30.0F);
    CHECK_EQUAL(Lock::args[2].i, 2);
    CHECK_EQUAL(Flag::args[3].i, 1);
    /* As often as the player likes. */
    sit(me, nobody);
    road.frames(200);
    sit(me, 1);
    road.frames(10);
    CHECK_EQUAL(Around::count, 3);
    FakeTraffic::places[0] = {.x = 1495.0F};
    road.frames(30);
    CHECK_EQUAL(test::game.help, "You have arrived.");
    checkEnd();
}

/* It brakes first, and only then takes the order away. */
TEST(theDriverStandsBeforeTheOrderIsCleared) {
    getOut();
    int32_t frames = 0;
    for (; ClearTasks::count == 0 && frames < 200; frames++) {
        CHECK(Speed::count > 0);
        road.frames(1);
    }
    CHECK(frames > 10);
    CHECK(FakeTraffic::speeds[0].x < 2.0F); /* this one goes on against the brakes */
    CHECK(Speed::argument<float>(2) == 0.0F);
}

/* As in test 9: what the driver has to do is not over yet when it is cleared. */
TEST(aDriverWhoGoesOnIsStoppedAgain) {
    getOut(3);
    road.frames(200);
    CHECK(road.frames(600) < 1.0F);
    CHECK_EQUAL(ClearTasks::count, 4);
    CHECK_EQUAL(seatOf[driver], seats::driver);
    sit(me, 1);
    road.frames(10);
    CHECK_EQUAL(test::game.help, "Your driver drives on.");
}

TEST(aDriverWhoNeverStopsIsTakenAway) {
    getOut(Road::forever);
    CHECK(road.frames(400) < 20.0F);
    CHECK_EQUAL(test::game.help, "The driver could not stop, so the ride ends.");
    CHECK_EQUAL(removed, 1);
    CHECK_EQUAL(left, 0);
    checkEnd();
}

TEST(theDriverDoesNotWaitForever) {
    getOut();
    road.frames(5000);
    CHECK_EQUAL(left, 0);
    road.frames(600);
    CHECK_EQUAL(test::game.help, "Your driver does not wait any longer.");
    CHECK_EQUAL(left, 1);
    checkEnd();
    /* The player is at 0, 0. */
    getOut();
    road.frames(100);
    FakeTraffic::places[0] = {.x = 100.0F};
    road.frames(10);
    CHECK_EQUAL(test::game.help, "Your driver does not wait any longer.");
    checkEnd();
}

TEST(stopAlsoEndsTheWait) {
    for (const int32_t after : {3, 200}) { /* while it brakes, and later */
        getOut();
        road.frames(6);
        road.frames(after);
        CHECK(test::choose("Stop"));
        CHECK_EQUAL(test::game.help, "The driver gets out.");
        road.frames(150);
        CHECK_EQUAL(left, 1);
        CHECK_EQUAL(seatOf[driver], nobody);
        checkEnd();
        CHECK_EQUAL(left, 1);
    }
}

TEST(theWaitEndsWithTheVehicleTheDriverOrAnotherVehicle) {
    getOut();
    road.frames(200);
    FakeTraffic::addCar(1, 101);
    FakeTraffic::rides[me] = FakeTraffic::Entities::handle(1);
    road.frames(10);
    CHECK_EQUAL(test::game.help, "You took another vehicle, so the ride ends.");
    checkEnd();

    getOut();
    road.frames(200);
    isDriverDead = true;
    road.frames(10);
    CHECK_EQUAL(test::game.help, "Your driver is gone, so the ride ends.");
    checkEnd();
    CHECK_EQUAL(made, 1);

    getOut();
    road.frames(200);
    static bool isWreck;
    isWreck = true;
    test::put(natives::entityHealth, +[](NativeContext *context) {
        context->result[0].u = isWreck && FakeTraffic::slotOf(context) == 0 ? 0 : 200;
    });
    road.frames(10);
    CHECK_EQUAL(test::game.help, "The vehicle is gone, so the ride ends.");
    checkEnd();

    /* Somebody pulls the driver out, or the player does. */
    for (const bool isPlayer : {false, true}) {
        getOut();
        road.frames(200);
        sit(driver, nobody);
        if (isPlayer) {
            sit(me, seats::driver);
        }
        road.frames(10);
        CHECK_EQUAL(test::game.help, isPlayer ? "You have the wheel now." : "Your driver lost the wheel, so the ride ends.");
        if (isPlayer) {
            FakeTraffic::speeds[0] = {.x = 15.0F};
            road.frames(60);
            CHECK(FakeTraffic::speeds[0].x == 15.0F); /* no brakes for the player */
            FakeTraffic::speeds[0] = {};
        }
        checkEnd();
    }
}

TEST(withoutAWaypointTheDriverGetsOut) {
    getOut();
    IsSet::result = 0;
    road.frames(400); /* it does not matter yet */
    CHECK_EQUAL(left, 0);
    sit(me, 1);
    road.frames(10);
    CHECK_EQUAL(test::game.help, "The waypoint is gone, so the ride ends.");
    checkEnd();
}

TEST(aMissionEndsTheWait) {
    static uint8_t mission;
    mission = 0;
    getOut();
    test::put(menu::addresses::missionFlag, &mission);
    road.frames(200);
    mission = 1;
    road.frames(10);
    CHECK_EQUAL(test::game.help, "The driver stops for the mission.");
    checkEnd();
    mission = 0;
}

/* The same as when another menu takes this one's place. */
TEST(everythingOffWhileTheDriverWaits) {
    for (const int32_t after : {2, 200}) {
        getOut();
        road.frames(6);
        road.frames(after);
        for (int32_t i = 0; i < 2; i++) {
            test::press(buttons::circle);
        }
        CHECK(test::choose("Turn everything off"));
        CHECK_EQUAL(removed, 1);
        CHECK(ClearTasks::count > 0);
        CHECK_EQUAL(Lock::args[2].i, 1);
        checkEnd();
        CHECK_EQUAL(left, 0);
    }
}

TEST(aLoadingScreenEndsTheWait) {
    getOut();
    road.frames(200);
    test::game.loading = 1;
    test::frames(5);
    const int32_t orders = ForgetOrders::count + ClearTasks::count;
    test::frames(50);
    test::game.loading = 0;
    test::frames(6000);
    CHECK_EQUAL(ForgetOrders::count + ClearTasks::count, orders);
    CHECK_EQUAL(removed + left, 0);
}

/* Another car runs into it. */
TEST(aPushDoesNotEndTheWait) {
    getOut();
    road.frames(200);
    for (int32_t i = 0; i < 20; i++) {
        FakeTraffic::speeds[0] = {.x = 6.0F};
        road.frames(130);
        CHECK(FakeTraffic::speeds[0].x < 0.6F);
    }
    CHECK_EQUAL(removed + left, 0);
    CHECK_EQUAL(seatOf[driver], seats::driver);
}

/* --- Nobody else gets the wheel --------------------------------------------------------------------- */

namespace {

uint64_t handleOf(int32_t slot) {
    return FakeTraffic::Entities::handle(slot).lo;
}

/* Both ways to ask for its place. */
void park(int32_t slot, float x) {
    FakeTraffic::places[slot] = {.x = x};
    FakeTraffic::Entities::set(slot, 0x70, FakeTraffic::places[slot]);
}

/* The player stands beside the car, whose driver waits, and the menu is closed. */
void standBeside(float metres) {
    getOut();
    road.frames(200);
    test::press(test::openCombo);
    test::put(values::entityPlace, 0x70);
    test::put(values::entityCell, 0x90);
    park(driver, 500.0F); /* the lists of people and vehicles are one here */
    park(0, metres);
    CHECK_EQUAL(seatOf[driver], seats::driver);
}

} // namespace

TEST(onlyTheDriverMayTakeTheWheelUntilTheEnd) {
    begin();
    mark(1000.0F);
    CHECK(test::choose("Get a driver"));
    CHECK_EQUAL(OnlyDriver::count, 0); /* the player still has it */
    test::frames(120);
    CHECK(OnlyDriver::count > 0);
    CHECK_EQUAL(OnlyDriver::args[0].u, handleOf(0));
    CHECK_EQUAL(OnlyDriver::args[2].u, handleOf(driver));
    CHECK_EQUAL(OnlyDriver::args[4].i, 0);
    CHECK(test::choose("Stop"));
    test::frames(300);
    CHECK_EQUAL(OnlyDriver::args[0].u, handleOf(0));
    CHECK_EQUAL(OnlyDriver::args[2].u, 0); /* everybody may again */
    const int32_t count = OnlyDriver::count;
    test::frames(1000);
    CHECK_EQUAL(OnlyDriver::count, count);
}

TEST(theWheelStaysTheDriversWhileTheyWait) {
    getOut();
    road.frames(300);
    CHECK_EQUAL(OnlyDriver::args[2].u, handleOf(driver));
    CHECK(test::choose("Stop"));
    checkEnd();
    CHECK_EQUAL(OnlyDriver::args[2].u, 0);
}

TEST(everythingOffGivesTheWheelBack) {
    begin();
    go();
    for (int32_t i = 0; i < 2; i++) {
        test::press(buttons::circle);
    }
    CHECK(test::choose("Turn everything off"));
    CHECK_EQUAL(OnlyDriver::args[2].u, 0);
}

/* As in the log of test 11: the passenger moves over, which throws the driver out. The driver got in again while the player was
 * still on the way to the wheel, and that threw the player out. */
TEST(aPassengerWhoMovesOverSitsStillBeforeTheDriverComesBack) {
    static bool isMoving; /* until what they do is cleared, or they are put in a seat */
    static bool isThrownOut;
    isMoving = isThrownOut = false;
    begin();
    go();
    test::put(natives::pedClearTasks, +[](NativeContext *context) {
        if (FakeTraffic::slotOf(context) == me) {
            isMoving = false;
        }
    });
    test::put(natives::pedIntoVehicle, +[](NativeContext *context) {
        const int32_t who = FakeTraffic::slotOf(context);
        if (who == driver && isMoving) {
            isThrownOut = true;
            sit(me, nobody);
        }
        if (riders[context->args[4].i + 1] == 0x1ffff) {
            sit(who, static_cast<int32_t>(context->args[4].i));
        }
    });
    test::frames(60);
    isMoving = true;
    sit(driver, nobody);
    for (int32_t i = 0; i < 40; i++) {
        test::frame();
        CHECK_EQUAL(seatOf[me], seats::passenger);
    }
    CHECK(!isThrownOut);
    CHECK_EQUAL(seatOf[driver], seats::driver);
    CHECK_EQUAL(test::game.help, "Your driver takes you to the waypoint.");
    CHECK_EQUAL(OnlyDriver::args[2].u, handleOf(driver));
}

/* --- Triangle at the waiting car --------------------------------------------------------------------- */

TEST(triangleAtTheWaitingCarPutsThePlayerBesideTheDriver) {
    standBeside(3.0F);
    test::frame(); /* it is hidden from the next frame on */
    CHECK((test::frame(buttons::triangle) & buttons::triangle) != 0); /* the game would pull the driver out */
    for (int32_t i = 0; i < 40; i++) { /* still down when they sit: not to get out again */
        CHECK((test::frame(buttons::triangle) & buttons::triangle) != 0);
    }
    CHECK_EQUAL(seatOf[me], seats::passenger);
    CHECK_EQUAL(seatOf[driver], seats::driver);
    CHECK_EQUAL(test::game.help, "Your driver drives on.");
    CHECK_EQUAL(Around::count, 2);
    CHECK_EQUAL(left + removed, 0);
    CHECK_EQUAL(warps, 1);
    test::frames(3);
    CHECK_EQUAL(test::frame(buttons::triangle) & buttons::triangle, 0); /* to get out, as ever */
}

TEST(triangleTakesAnotherSeatWhenThatOneIsTaken) {
    standBeside(3.0F);
    sit(4, seats::passenger);
    test::press(buttons::triangle);
    test::frames(20);
    CHECK_EQUAL(seatOf[me], 1);
    CHECK_EQUAL(test::game.help, "Your driver drives on.");

    standBeside(3.0F);
    sit(4, 0);
    sit(5, 1);
    sit(6, 2);
    test::press(buttons::triangle);
    test::frames(20);
    CHECK_EQUAL(test::game.help, "There is no free seat for you beside the driver.");
    CHECK_EQUAL(seatOf[me], nobody);
    CHECK_EQUAL(seatOf[driver], seats::driver);
}

TEST(triangleIsTheGamesAwayFromTheWaitingCar) {
    standBeside(12.0F); /* too far away */
    CHECK_EQUAL(test::frame(buttons::triangle) & buttons::triangle, 0);
    test::frames(20);
    CHECK_EQUAL(warps, 0);

    standBeside(5.0F); /* another car is nearer */
    FakeTraffic::addCar(1, 101);
    park(1, -2.0F);
    CHECK_EQUAL(test::frame(buttons::triangle) & buttons::triangle, 0);
    test::frames(20);
    CHECK_EQUAL(warps, 0);
    park(1, -20.0F);
    test::frame();
    CHECK((test::frame(buttons::triangle) & buttons::triangle) != 0);

    standBeside(3.0F); /* in a mission */
    static uint8_t mission;
    mission = 1;
    test::put(menu::addresses::missionFlag, &mission);
    test::frame();
    CHECK_EQUAL(test::frame(buttons::triangle) & buttons::triangle, 0);
    mission = 0;

    standBeside(3.0F); /* once the ride is over */
    test::openMenu();
    CHECK(test::choose("Stop"));
    test::press(test::openCombo);
    test::frames(10);
    CHECK_EQUAL(test::frame(buttons::triangle) & buttons::triangle, 0);
    test::frames(20);
    CHECK_EQUAL(warps, 0);

    begin(); /* and while the driver drives */
    go();
    test::press(test::openCombo);
    CHECK_EQUAL(test::frame(buttons::triangle) & buttons::triangle, 0);
}

/* --- After the ride --------------------------------------------------------------------------------- */

namespace {

bool isInLog(const char *text) {
    const SharedBlock &shared = *test::game.host.shared;
    return std::ranges::any_of(shared.logLines, [&](const char *line) { return std::strstr(line, text) != nullptr; });
}

/* The game as the owner saw it: whoever has no order goes back to the car they drove, and pulls out who sits at the
 * wheel, or whoever else is inside. Only locked doors and a wheel that is somebody else's keep them out. */
struct Street {
    enum class Mood : uint8_t { Obeys, TurnsBack, Stands, ForgetsOnce };

    static inline Vec3 camera;
    static inline Vec3 look;

    Mood mood = Mood::Obeys;
    int32_t orders = 0;
    int32_t exitFrames = -1; /* until they are out */
    int32_t outside = 0;     /* frames */
    int32_t thefts = 0;
    int32_t refusals = 0;
    float farthest = 0.0F;

    static inline int32_t exits;

    void start(Mood how = Mood::Obeys) {
        *this = {.mood = how, .orders = WalkTo::count};
        exits = 0;
        look = {.y = 1.0F};
        camera = {.y = -1000.0F}; /* sees all of it */
        test::put(menu::natives::pedLeaveVehicle, +[](NativeContext *) { exits++; });
        test::put(natives::cameraPosition,
                  +[](NativeContext *context) { std::memcpy(context->result, &camera, sizeof camera); });
        test::put(addresses::cameraForward, &look);
    }

    [[nodiscard]] static float metres() { return (FakeTraffic::places[driver] - FakeTraffic::places[0]).length(); }

    void step() {
        constexpr float pace = 0.05F; /* metres in a frame */
        const int32_t gone = removed;
        test::frame();
        if (made == 0 || removed > gone || removed >= made) {
            return;
        }
        if (seatOf[driver] != nobody) {
            FakeTraffic::places[driver] = FakeTraffic::places[0];
            if (exits > 0 && exitFrames < 0) {
                exitFrames = 45;
            }
            if (exitFrames > 0 && --exitFrames == 0) {
                putOut();
            }
            return;
        }
        outside++;
        const bool hasOrder = WalkTo::count > orders + (mood == Mood::ForgetsOnce ? 1 : 0);
        if (mood == Mood::Stands) {
            return;
        }
        const bool goesBack = !hasOrder || (mood == Mood::TurnsBack && outside > 90);
        const Vec3 place = FakeTraffic::places[driver];
        const Vec3 way = (goesBack ? FakeTraffic::places[0] : WalkTo::argument<Vec3>(2)) - place;
        if (goesBack && way.length() < 1.2F) {
            steal();
        } else {
            FakeTraffic::places[driver] = place + (way.normalized() * pace);
            farthest = std::max(farthest, metres());
        }
    }

    void frames(int32_t count) {
        for (int32_t i = 0; i < count; i++) {
            step();
        }
    }

    void putOut() {
        sit(driver, nobody);
        FakeTraffic::places[driver] = FakeTraffic::places[0] - Vec3{.x = 1.5F}; /* their door is on the left */
        exitFrames = -1;
        exits = 0;
    }

    void steal() {
        const bool isLocked = Lock::count > 0 && Lock::args[2].i == 2;
        const bool isTaken = OnlyDriver::args[2].u != 0 && OnlyDriver::args[2].u != handleOf(driver);
        if (isLocked || isTaken) {
            refusals++;
            return;
        }
        thefts++;
        if (seatOf[me] == seats::driver) {
            sit(me, nobody);
        }
        sit(driver, seats::driver);
    }
} street;

/* At the waypoint, with the player beside the driver. */
void arrive(Street::Mood mood = Street::Mood::Obeys) {
    begin();
    go();
    street.start(mood);
    FakeTraffic::places[0] = {.x = 990.0F};
    FakeTraffic::speeds[0] = {};
    street.frames(20);
    CHECK_EQUAL(test::game.help, "You have arrived.");
}

void waitUntilOut() {
    for (int32_t i = 0; i < 400 && street.outside == 0; i++) {
        street.step();
    }
    CHECK(street.outside > 0);
    street.frames(6);
}

/* Nobody took the car, and it is as it was before. */
void checkGone(const char *why) {
    CHECK_EQUAL(street.thefts, 0);
    CHECK_EQUAL(removed, made);
    CHECK_EQUAL(seatOf[driver], nobody);
    CHECK(isInLog(why));
    CHECK_EQUAL(OnlyDriver::args[2].u, 0);
    CHECK(Lock::count == 0 || Lock::args[2].i == 1);
    CHECK_EQUAL(Flag::args[3].i, 0);
    const int32_t calls = OnlyDriver::count + Lock::count + WalkTo::count;
    street.frames(300);
    CHECK_EQUAL(OnlyDriver::count + Lock::count + WalkTo::count, calls);
}

} // namespace

TEST(aDriverWhoArrivedWalksAwayAndIsGone) {
    arrive();
    waitUntilOut();
    CHECK_EQUAL(WalkTo::count, 1);
    CHECK_EQUAL(WalkTo::args[0].u, handleOf(driver));
    CHECK(WalkTo::argument<Vec3>(2).x < 990.0F - 20.0F); /* away from their door */
    CHECK(WalkTo::argument<Vec3>(2).y < 0.0F);           /* and behind the car */
    CHECK_EQUAL(OnlyDriver::args[2].u, Player::current().handle().lo);
    CHECK_EQUAL(Lock::args[2].i, 2);
    CHECK_EQUAL(Flag::args[3].i, 0); /* the player may move over */
    sit(me, seats::driver);
    street.frames(150);
    CHECK_EQUAL(removed, 0); /* not in front of the player at once */
    CHECK_EQUAL(WalkTo::count, 1);
    street.frames(150);
    CHECK(street.farthest > 10.0F);
    checkGone("driver: gone, walked long enough");
    CHECK_EQUAL(seatOf[me], seats::driver);
}

TEST(aDriverOutOfSightIsGoneSooner) {
    arrive();
    waitUntilOut();
    Street::camera = {.x = 995.0F, .y = 0.0F};
    Street::look = {.x = 1.0F};
    street.frames(20);
    CHECK_EQUAL(removed, 0); /* still at the car */
    street.frames(80);
    checkGone("driver: gone, out of sight");
}

/* As in the log of test 8: the player and the car go to the waypoint while the driver still drives there. */
TEST(aDriverWhoArrivesInATeleportWalksAwayToo) {
    begin();
    go();
    street.start();
    test::putRest(needs<Player::teleportNeeds, rayNeeds>);
    FakeTraffic::speeds[0] = {};
    CHECK(Player::current().teleport({.x = 995.0F}, Arrival::Exact));
    CHECK(Player::isTeleporting());
    FakeTraffic::places[0] = {.x = 990.0F};
    street.frames(20);
    CHECK_EQUAL(test::game.help, "You have arrived.");
    waitUntilOut();
    CHECK(WalkTo::count > 0);
    street.frames(300);
    checkGone("driver: gone, ");
}

/* The car leaves without them, far away or just past them. */
TEST(aCarThatMovesDoesNotTakeTheDriverAwayEarly) {
    arrive();
    waitUntilOut();
    street.frames(60);
    FakeTraffic::speeds[0] = {.x = -5.0F};
    for (int32_t i = 0; i < 60; i++) {
        FakeTraffic::places[0].x -= 5.0F / 30.0F;
        street.step();
    }
    CHECK_EQUAL(removed, 0);
    street.frames(200);
    checkGone("driver: gone, walked long enough");
}

TEST(aDriverWhoTurnsBackIsGoneBeforeTheyGetThere) {
    arrive(Street::Mood::TurnsBack);
    waitUntilOut();
    sit(me, seats::driver);
    street.frames(130);
    CHECK_EQUAL(street.refusals, 0); /* they did not even reach the door */
    checkGone("driver: gone, turned back to the vehicle");
    CHECK_EQUAL(seatOf[me], seats::driver);
}

TEST(aDriverWhoForgetsTheOrderGetsItAgain) {
    arrive(Street::Mood::ForgetsOnce);
    waitUntilOut();
    sit(me, seats::driver);
    street.frames(40);
    CHECK_EQUAL(street.thefts, 0);
    CHECK_EQUAL(WalkTo::count, 2);
    street.frames(300);
    checkGone("driver: gone, walked long enough");
    CHECK_EQUAL(seatOf[me], seats::driver);
}

TEST(aDriverWhoStaysAtTheDoorIsGone) {
    arrive(Street::Mood::Stands);
    waitUntilOut();
    street.frames(160);
    CHECK(WalkTo::count > 2);
    CHECK(WalkTo::count < 7);
    checkGone("driver: gone, did not walk away");
}

/* Whatever let them in. */
TEST(aDriverWhoGotBackInIsTakenOutAtOnce) {
    arrive();
    waitUntilOut();
    street.frames(30);
    sit(driver, seats::driver);
    test::frames(6);
    CHECK_EQUAL(removed, 1);
    checkGone("driver: gone, GOT BACK IN");
    CHECK_EQUAL(seatOf[me], seats::passenger);
}

/* The doors are open for the player at any time. */
TEST(theDoorsAreLockedOnlyWhileThePlayerSitsInside) {
    arrive();
    waitUntilOut();
    CHECK_EQUAL(Lock::args[2].i, 2);
    sit(me, nobody);
    street.frames(6);
    CHECK_EQUAL(Lock::args[2].i, 1);
    CHECK_EQUAL(OnlyDriver::args[2].u, Player::current().handle().lo);
    sit(me, seats::driver);
    street.frames(6);
    CHECK_EQUAL(Lock::args[2].i, 2);
    street.frames(300);
    checkGone("driver: gone, walked long enough");
}

/* Each other way in which a ride ends. */
TEST(noDriverTakesTheCarAfterAnyOtherEnd) {
    static uint8_t mission;
    enum class End : uint8_t { Stop, Mission, WaypointGone, StopInTheWait, WaitedTooLong, WheelTaken, ThrownOutInTheWait, ThrownOutTwice };
    for (const End end : {End::Stop, End::Mission, End::WaypointGone, End::StopInTheWait, End::WaitedTooLong, End::WheelTaken,
                          End::ThrownOutInTheWait, End::ThrownOutTwice}) {
        begin();
        mission = 0;
        test::put(menu::addresses::missionFlag, &mission);
        go();
        street.start();
        FakeTraffic::speeds[0] = {};
        FakeTraffic::places[0] = {};
        const bool waits = end == End::StopInTheWait || end == End::WaitedTooLong || end == End::WheelTaken ||
                           end == End::ThrownOutInTheWait;
        if (waits) {
            sit(me, nobody);
            street.frames(200);
            CHECK_EQUAL(test::game.help, "Your driver waits. Get back in to drive on.");
        }
        if (end == End::Stop || end == End::StopInTheWait) {
            CHECK(test::choose("Stop"));
        } else if (end == End::Mission) {
            mission = 1;
        } else if (end == End::WaypointGone) {
            IsSet::result = 0;
        } else if (end == End::WaitedTooLong) {
            street.frames(5400);
        } else {
            for (int32_t i = end == End::ThrownOutTwice ? 0 : 1; i < 2; i++) {
                street.putOut();
                street.thefts = 0; /* the first time they may get in again */
                if (end == End::WheelTaken) {
                    sit(me, seats::driver);
                }
                street.frames(i == 0 ? 40 : 6);
            }
        }
        waitUntilOut();
        CHECK(WalkTo::count > 0);
        if (seatOf[me] == nobody) {
            CHECK_EQUAL(Lock::count == 0 ? 1 : Lock::args[2].i, 1);
        }
        street.frames(320);
        checkGone("driver: gone, ");
        CHECK_EQUAL(made, 1);
        mission = 0;
    }
}

TEST(aLoadingScreenForgetsADriverWhoWalksAway) {
    arrive();
    waitUntilOut();
    test::game.loading = 1;
    test::frames(5);
    const int32_t calls = OnlyDriver::count + Lock::count + WalkTo::count;
    test::frames(50);
    test::game.loading = 0;
    test::frames(400);
    CHECK_EQUAL(OnlyDriver::count + Lock::count + WalkTo::count, calls);
    CHECK_EQUAL(removed, 0);
    CHECK(isInLog("driver: gone with the world"));
}

TEST(everythingOffTakesADriverAwayWhoWalks) {
    arrive();
    waitUntilOut();
    for (int32_t i = 0; i < 2; i++) {
        test::press(buttons::circle);
    }
    CHECK(test::choose("Turn everything off"));
    checkGone("driver: gone, everything is turned off");
}
