#include "check.hpp"
#include "fake_traffic.hpp"

#include "people/people.hpp"

#include <vector>

/* Bodyguards who drive behind the player. */

using namespace ol;

namespace {

using Follow = test::Recorded<menu::natives::pedFollowVehicle>;
using Leave = test::Recorded<menu::natives::pedLeaveVehicle>;
using Skill = test::Recorded<menu::natives::pedDriverSkill>;
using LeaveCrew = test::Recorded<natives::pedLeaveCrew>;
using JoinCrew = test::Recorded<natives::pedJoinCrew>;
using Crew = test::Recorded<natives::playerCrew>;
using ModelLoaded = test::Recorded<natives::modelLoaded>;

constexpr int32_t firstGuard = 1;
constexpr int32_t firstCar = 6;
constexpr int32_t queued = 5;

Person guards[3];
int32_t requests;
uint64_t askedModel; /* the model of the last car the game was asked for */
int32_t removed;
int32_t health[FakeTraffic::size];
uint32_t riders[8];

int32_t create(const void *options, const void * /*extras*/, int32_t *answer) {
    requests++;
    askedModel = *static_cast<const uint64_t *>(options);
    *answer = queued;
    return 9;
}

/* The tick calls it too, for the bodyguards of the page. */
void frames(int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        test::frame();
        updateConvoy(guards);
    }
}

/* The player drives north, and everybody else stays where they are. */
void drive(float metres) {
    for (float driven = 0.0F; driven < metres; driven += 2.0F) {
        FakeTraffic::places[0].y += 2.0F;
        frames(5);
    }
}

void begin(int32_t guardCount) {
    test::start();
    test::putRest(needs<convoyNeeds>);
    FakeTraffic::use();
    FakeTraffic::addCar(0, 100);
    FakeTraffic::rides[FakeTraffic::player] = FakeTraffic::Entities::handle(0);
    Follow::use();
    Leave::use();
    Skill::use();
    LeaveCrew::use();
    JoinCrew::use();
    Crew::use();
    Crew::result = 7;
    ModelLoaded::use();
    ModelLoaded::result = 1;
    requests = removed = 0;
    askedModel = 0;
    convoyCar = 0; /* Granger, the first of the names */
    for (uint32_t &rider : riders) {
        rider = 0xffffffff;
    }
    test::put(addresses::vehicleCreate, create);
    test::put(addresses::vehicleRiders, +[](uint32_t) { return reinterpret_cast<uintptr_t>(riders); });
    test::put(values::vehicleSeats, 0);
    test::put(natives::entityHealth, +[](NativeContext *context) {
        const int32_t slot = FakeTraffic::slotOf(context);
        context->result[0].i = slot == FakeTraffic::player ? 200 : health[slot];
    });
    for (int32_t i = 0; i < 3; i++) {
        guards[i] = i < guardCount ? FakeTraffic::addPerson(firstGuard + i) : Person();
    }
    for (int32_t &points : health) {
        points = 200;
    }
    hasConvoy = true;
    changeConvoy();
}

/* The next car comes. */
void appear(int32_t slot) {
    drive(60.0F);
    FakeTraffic::addCar(slot, static_cast<uint32_t>(100 + slot));
    FakeTraffic::places[slot] = FakeTraffic::places[0] - Vec3{.y = 20.0F};
    frames(70);
}

bool isIn(int32_t guard, int32_t car) {
    return FakeTraffic::rides[firstGuard + guard] == FakeTraffic::Entities::handle(car);
}

void end() {
    hasConvoy = false;
    changeConvoy();
    frames(700);
}

} // namespace

TEST(guardsDriveBehindThePlayer) {
    begin(3);
    frames(70);
    CHECK_EQUAL(requests, 0); /* nowhere to put a car yet */
    appear(firstCar);
    CHECK(isIn(0, firstCar) && isIn(1, firstCar));
    CHECK(Follow::count >= 1);
    CHECK_EQUAL(Follow::args[0].u, FakeTraffic::Entities::handle(firstGuard).lo);
    CHECK_EQUAL(Follow::args[2].u, FakeTraffic::Entities::handle(firstCar).lo);
    CHECK_EQUAL(Follow::args[4].u, FakeTraffic::Entities::handle(0).lo);
    CHECK_EQUAL(Follow::args[8].i, 10);
    appear(firstCar + 1);
    CHECK(isIn(2, firstCar + 1));
    CHECK_EQUAL(requests, 2);
    const int32_t orders = Follow::count;
    FakeTraffic::places[firstCar] = FakeTraffic::places[firstCar + 1] = FakeTraffic::places[0];
    frames(200);
    CHECK_EQUAL(requests, 2);
    CHECK_EQUAL(Follow::count, orders); /* one order is enough */
    end();
}

TEST(guardsGetOutWithThePlayerAndInAgain) {
    begin(2);
    appear(firstCar);
    CHECK_EQUAL(Leave::count, 0);
    FakeTraffic::rides[FakeTraffic::player] = {};
    JoinCrew::use();
    frames(200);
    CHECK_EQUAL(Leave::count, 2); /* once for each */
    CHECK_EQUAL(JoinCrew::count, 2);
    FakeTraffic::rides[firstGuard] = FakeTraffic::rides[firstGuard + 1] = {};
    FakeTraffic::rides[FakeTraffic::player] = FakeTraffic::Entities::handle(0);
    LeaveCrew::use();
    frames(70);
    CHECK_EQUAL(LeaveCrew::count, 2);
    CHECK(isIn(0, firstCar) && isIn(1, firstCar));
    CHECK_EQUAL(requests, 1);
    end();
}

TEST(aLostCarCatchesUp) {
    begin(1);
    appear(firstCar);
    const Vec3 before = FakeTraffic::places[firstCar];
    drive(260.0F);
    frames(400);
    const float distance = FakeTraffic::places[firstCar].distance(FakeTraffic::places[0]);
    CHECK(FakeTraffic::places[firstCar].distance(before) > 100.0F);
    CHECK(distance >= 50.0F && distance < 80.0F);
    end();
}

TEST(aCarWithoutItsDriverIsGivenUp) {
    begin(2);
    appear(firstCar);
    health[firstGuard] = 0;
    JoinCrew::use();
    frames(40);
    CHECK_EQUAL(JoinCrew::count, 1); /* the other one */
    end();
}

TEST(everybodyComesAlongWhenItIsOff) {
    begin(2);
    appear(firstCar);
    hasConvoy = false;
    JoinCrew::use();
    changeConvoy();
    CHECK_EQUAL(JoinCrew::count, 2);
    CHECK_EQUAL(Leave::count, 2);
    frames(100);
    const int32_t orders = Follow::count;
    drive(60.0F);
    CHECK_EQUAL(Follow::count, orders);
    CHECK_EQUAL(requests, 1);
}

TEST(newCarsAreTheChosenKind) {
    begin(1);
    convoyCar = 1; /* Bison, the second of the names */
    CHECK_EQUAL(convoyCarNames[convoyCar], infoOf(VehicleModel::Bison)->englishName);
    drive(60.0F);
    CHECK_EQUAL(requests, 1);
    CHECK_EQUAL(askedModel, static_cast<uint64_t>(VehicleModel::Bison));
    end();
}

TEST(carsAlreadyDrivingKeepGoingWhenTheKindChanges) {
    begin(2);
    appear(firstCar);
    convoyCar = 1; /* for the cars made from now on */
    drive(260.0F);
    frames(400);
    const float distance = FakeTraffic::places[firstCar].distance(FakeTraffic::places[0]);
    CHECK(distance >= 50.0F && distance < 80.0F); /* it still comes along behind the player */
    CHECK(isIn(0, firstCar) && isIn(1, firstCar));
    CHECK_EQUAL(requests, 1); /* the old car is kept, not replaced */
    end();
}

TEST(theConvoyCarChoiceSavesAndLoads) {
    test::start("people_role=1\npeople_convoy_car=2\n"); /* the old keys still load, and so does the new one */
    CHECK_EQUAL(convoyCar, 2);
    CHECK_EQUAL(convoyCarNames[convoyCar], infoOf(VehicleModel::Stanier98)->englishName);
    test::putRest(needs<convoyNeeds>);
    test::openMenu();
    CHECK(test::choose("People"));
    CHECK(test::choose("Bodyguards"));
    CHECK(test::select("Bodyguards drive behind me"));
    test::press(buttons::padDown); /* the row right below the switch */
    CHECK(test::shows("Convoy car"));
    test::press(buttons::padRight);
    CHECK_EQUAL(convoyCar, 3);
    CHECK_EQUAL(convoyCarNames[convoyCar], infoOf(VehicleModel::Buffalo19)->englishName);
    test::press(test::openCombo); /* saves */
    CHECK(test::game.saved.find("people_convoy_car=3\n") != std::string::npos);
}

namespace {

std::vector<uintptr_t> carsRemoved;

/* Two cars, with the player in one of them, and then a loading screen. */
void loadWithTwoCars(bool isOtherSave) {
    using Invincible = test::Recorded<natives::entityInvincible>;
    begin(3);
    carsRemoved.clear();
    test::put(addresses::vehicleDelete, +[](uintptr_t object) { carsRemoved.push_back(object); });
    test::put(addresses::entityDelete, +[](uintptr_t /*object*/) {});
    Invincible::use();
    appear(firstCar);
    appear(firstCar + 1);
    CHECK(isConvoyThere());
    test::game.loading = 1;
    test::frames(5);
    CHECK(carsRemoved.empty());
    FakeTraffic::rides[FakeTraffic::player] = FakeTraffic::Entities::handle(firstCar);
    for (Person &guard : guards) {
        guard = {};
    }
    if (isOtherSave) {
        test::put(addresses::entityObject, fake::entityObject);
    }
    const int32_t before = Invincible::count;
    test::game.loading = 0;
    test::frames(60);
    CHECK(!isConvoyThere());
    CHECK_EQUAL(Invincible::count - before, isOtherSave ? 0 : 2);
}

} // namespace

TEST(aDeathWithALoadingScreenTakesTheConvoyAway) {
    loadWithTwoCars(false);
    CHECK((carsRemoved == std::vector<uintptr_t>{FakeTraffic::Entities::object(firstCar + 1)})); /* not from under them */
    end();
}

TEST(anotherSaveForgetsTheConvoy) {
    loadWithTwoCars(true);
    CHECK(carsRemoved.empty());
    end();
}
