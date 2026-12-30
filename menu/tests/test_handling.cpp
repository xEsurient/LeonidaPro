#include "check.hpp"
#include "fake_entities.hpp"
#include "recorded.hpp"

#include "vehicle/handling.hpp"

#include "ol/ol.hpp"

#include <string>

/* Handling and drift, with two cars of one model and one of another. */

using namespace ol;

namespace {

using Cars = test::FakeEntities<3>;
using PedVehicle = test::Recorded<natives::pedVehicle>;
using TopSpeed = test::Recorded<menu::natives::vehicleTopSpeed>;

constexpr size_t idField = 0x9c;
constexpr size_t physicsField = 0x38;
constexpr size_t axleNumbers = 0xd;
constexpr size_t grip = 0x24 / sizeof(float); /* in the numbers of an axle */
constexpr size_t slideGrip = 0x28 / sizeof(float);
constexpr size_t brakes = (0xb4 - 0x10) / sizeof(float); /* in the numbers of the section */

/* Only what stands for the kind of section, since the menu compares nothing but the address. */
int wheelsKind;
int engineKind;
int bodyKind;

struct WheelSection {
    const void *kind = &wheelsKind;
    float steering = 0.5F;
    float steeringInverse = 2.0F;
    float numbers[0x7a] = {};
    const void *axles = nullptr;
    uint16_t axleCount = 2;
};

static_assert(offsetof(WheelSection, axles) == 0x1f8);

struct EngineSection {
    const void *kind = &engineKind;
    uint8_t unknown[0x18] = {};
    float power = 400.0F;
};

struct BodySection {
    const void *kind = &bodyKind;
    float mass = 1800.0F;
};

struct Handling {
    uint8_t unknown[0x24] = {};
    uint32_t count = 3;
    const void *sections = nullptr;
};

struct Model {
    float axles[2][axleNumbers] = {};
    WheelSection wheels;
    EngineSection engine;
    BodySection body;
    const void *sections[3] = {&body, &wheels, &engine};
    Handling handling;
};

struct Physics {
    void *unknown = nullptr;
    void *handling = nullptr;
    uint8_t unknown2[0x1c0] = {};
    float own[0x40] = {};
};

static_assert(offsetof(Physics, own) == 0x1d0);
constexpr size_t cap = 0x64 / sizeof(float);

Model models[2];
Physics physics[3];
int32_t asked; /* how often the game was asked for a handling */

int32_t modelOf(uint32_t car) {
    return car == 2 ? 1 : 0;
}

void drive(int32_t car) {
    PedVehicle::result = Cars::handle(car).lo;
    test::frames(25);
}

void walk() {
    PedVehicle::result = 0;
    test::frames(2);
}

void start(const char *settings = nullptr) {
    test::start(settings);
    PedVehicle::use();
    TopSpeed::use();
    Cars::use(EntityKind::Vehicle);
    test::put(values::entityId, idField);
    test::put(menu::addresses::handlingWheels, &wheelsKind);
    test::put(menu::addresses::handlingEngine, &engineKind);
    test::put(menu::addresses::handlingBody, &bodyKind);
    test::put(menu::values::vehiclePhysics, physicsField);
    test::put(menu::values::physicsOwnHandling, 0x1d0);
    test::put(menu::values::handlingTopSpeed, 0x64);
    test::put(
        menu::addresses::vehicleHandling, +[](uint32_t number) {
            asked++;
            return reinterpret_cast<uintptr_t>(&models[modelOf(number)].handling);
        });
    asked = 0;
    for (Model &model : models) {
        model = {};
        model.wheels.numbers[brakes] = 0.4F;
        model.wheels.axles = static_cast<const void *>(model.axles);
        model.sections[0] = &model.body;
        model.sections[1] = &model.wheels;
        model.sections[2] = &model.engine;
        model.handling.sections = static_cast<const void *>(model.sections);
        for (float(&axle)[axleNumbers] : model.axles) {
            axle[grip] = 1.6F;
            axle[slideGrip] = 1.4F;
        }
    }
    for (uint32_t i = 0; i < 3; i++) {
        physics[i] = {};
        physics[i].handling = physics[i].own;
        physics[i].own[cap] = 150.0F;
        Cars::set(static_cast<int32_t>(i), idField, i);
        Cars::set(static_cast<int32_t>(i), physicsField, &physics[i]);
    }
}

void openHandling(const char *settings = nullptr) {
    start(settings);
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Handling and drift"));
    drive(0);
}

void turnUp(const char *row, int32_t steps) {
    CHECK(test::select(row));
    for (int32_t i = 0; i < steps; i++) {
        test::press(buttons::padRight);
    }
    test::frames(25);
}

void checkNormal(const Model &model) {
    CHECK_EQUAL(model.wheels.steering, 0.5F);
    CHECK_EQUAL(model.wheels.steeringInverse, 2.0F);
    CHECK_EQUAL(model.wheels.numbers[brakes], 0.4F);
    CHECK_EQUAL(model.engine.power, 400.0F);
    CHECK_EQUAL(model.body.mass, 1800.0F);
    for (const float(&axle)[axleNumbers] : model.axles) {
        CHECK_EQUAL(axle[grip], 1.6F);
        CHECK_EQUAL(axle[slideGrip], 1.4F);
    }
}

constexpr const char *allChanged = "handling_on=1\nhandling_engine=200\nhandling_brakes=150\nhandling_grip=200\n"
                                   "handling_slide_grip=50\nhandling_steering=150\nhandling_mass=50\n";

} // namespace

TEST(handlingIsNotTouchedAtFirst) {
    openHandling();
    turnUp("Engine strength", 3); /* only a wish while the switch is off */
    CHECK_EQUAL(asked, 0);
    checkNormal(models[0]);
}

TEST(handlingChangesEveryNumber) {
    openHandling(allChanged);
    CHECK_EQUAL(models[0].engine.power, 800.0F);
    CHECK_EQUAL(models[0].wheels.numbers[brakes], 0.4F * 1.5F);
    CHECK_EQUAL(models[0].axles[0][grip], 3.2F);
    CHECK_EQUAL(models[0].axles[1][grip], 3.2F);
    CHECK_EQUAL(models[0].axles[1][slideGrip], 0.7F);
    CHECK_EQUAL(models[0].wheels.steering, 0.75F);
    CHECK_EQUAL(models[0].wheels.steeringInverse, 1.0F / 0.75F);
    CHECK_EQUAL(models[0].body.mass, 900.0F);
    checkNormal(models[1]);
    test::frames(100); /* it does not add up */
    CHECK_EQUAL(models[0].engine.power, 800.0F);
}

TEST(handlingGoesBackWhenThePlayerGetsOut) {
    openHandling(allChanged);
    walk();
    checkNormal(models[0]);
    drive(2);
    CHECK_EQUAL(models[1].engine.power, 800.0F);
    checkNormal(models[0]);
}

/* The game has the numbers once for both. */
TEST(handlingGoesBackAlsoWhenTheCarIsGone) {
    openHandling(allChanged);
    Cars::use(EntityKind::Vehicle); /* no car is there any more */
    walk();
    checkNormal(models[0]);
}

TEST(anotherCarOfTheSameModelIsNotChangedTwice) {
    openHandling(allChanged);
    drive(1);
    CHECK_EQUAL(models[0].engine.power, 800.0F);
    walk();
    checkNormal(models[0]);
}

TEST(handlingGoesBackInALoadingScreen) {
    openHandling(allChanged);
    test::game.loading = 1;
    test::frames(3);
    checkNormal(models[0]);
    test::game.loading = 0;
    test::frames(200);
    CHECK_EQUAL(models[0].engine.power, 800.0F);
}

TEST(turningEverythingOffPutsTheHandlingBackAtOnce) {
    openHandling((std::string(allChanged) + "drift_mode=1\nno_speed_cap=1\nhandling_top_speed=150\n").c_str());
    CHECK_EQUAL(physics[0].own[cap], 1000.0F);
    CHECK_EQUAL(TopSpeed::args[2].f, 50.0F);
    stopHandling(); /* also what the main menu calls; no frame after it is needed */
    checkNormal(models[0]);
    CHECK_EQUAL(physics[0].own[cap], 150.0F);
    CHECK_EQUAL(TopSpeed::args[2].f, 0.0F);

    openHandling("drift_mode=1\n");
    CHECK(models[0].axles[0][grip] < 1.0F);
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
    checkNormal(models[0]);
    test::frames(30);
    checkNormal(models[0]);
}

TEST(everythingOffAtTheStartLeavesTheHandlingAlone) {
    openHandling((std::string(allChanged) + "start_all_off=1\ndrift_mode=1\nno_speed_cap=1\nhandling_top_speed=150\n").c_str());
    checkNormal(models[0]);
    CHECK_EQUAL(asked, 0);
    CHECK_EQUAL(TopSpeed::count, 0);
    CHECK_EQUAL(physics[0].own[cap], 150.0F);
}

TEST(driftModeLowersTheGripAndBringsItBack) {
    openHandling();
    CHECK(test::choose("Drift mode"));
    test::frames(25);
    CHECK_EQUAL(models[0].axles[0][grip], 1.6F * 0.6F);
    CHECK_EQUAL(models[0].axles[1][slideGrip], 1.4F * 0.4F);
    CHECK_EQUAL(models[0].engine.power, 400.0F);
    CHECK(test::choose("Drift mode"));
    test::frames(25);
    checkNormal(models[0]);
}

TEST(numbersThatCannotBeRightAreLeftAlone) {
    start(allChanged);
    models[0].engine.power = -5.0F;
    models[0].body.mass = __builtin_nanf("");
    models[0].axles[0][grip] = 687.0F;
    models[0].wheels.steeringInverse = 7.0F; /* not 1 divided by it */
    models[0].wheels.numbers[brakes] = 0.0F;
    drive(0);
    CHECK_EQUAL(models[0].engine.power, -5.0F);
    CHECK(models[0].body.mass != models[0].body.mass);
    CHECK_EQUAL(models[0].axles[0][grip], 687.0F);
    CHECK_EQUAL(models[0].axles[1][grip], 3.2F);
    CHECK_EQUAL(models[0].wheels.steering, 0.5F);
    CHECK_EQUAL(models[0].wheels.steeringInverse, 7.0F);
    CHECK_EQUAL(models[0].wheels.numbers[brakes], 0.0F);
    walk();
    CHECK_EQUAL(models[0].axles[1][grip], 1.6F);
}

TEST(sectionsOfAnotherKindAreLeftAlone) {
    start(allChanged);
    models[0].engine.kind = &wheelsKind + 1;
    models[0].handling.count = 5000; /* no list of sections */
    drive(0);
    checkNormal(models[0]);
    models[0].handling.count = 3;
    test::frames(25);
    CHECK_EQUAL(models[0].engine.power, 400.0F);
    CHECK_EQUAL(models[0].body.mass, 900.0F);
}

TEST(whatTheGameWritesItselfIsTheNewNormal) {
    openHandling("handling_on=1\nhandling_engine=200\n");
    models[0].engine.power = 500.0F; /* a better engine was fitted */
    test::frames(25);
    CHECK_EQUAL(models[0].engine.power, 1000.0F);
    models[0].engine.power = 600.0F;
    walk();
    CHECK_EQUAL(models[0].engine.power, 600.0F); /* nothing old is written over it */
}

TEST(theOldNumbersAreNotWrittenOverSomethingElse) {
    openHandling(allChanged);
    models[0].wheels.kind = nullptr; /* the game used the place for something else */
    models[0].wheels.steering = 0.75F;
    walk();
    CHECK_EQUAL(models[0].wheels.steering, 0.75F);
    CHECK_EQUAL(models[0].engine.power, 400.0F);
}

TEST(topSpeedFollowsTheSliderAndGoesBack) {
    openHandling();
    CHECK(test::choose("Use the numbers below"));
    turnUp("Top speed", 1);
    CHECK_EQUAL(TopSpeed::args[2].f, 10.0F);
    turnUp("Top speed", 2);
    CHECK_EQUAL(TopSpeed::args[2].f, 30.0F);
    walk();
    CHECK_EQUAL(TopSpeed::args[2].f, 0.0F);
    CHECK_EQUAL(TopSpeed::args[0].u, Cars::handle(0).lo);
}

TEST(resetBringsEveryRowBackToNormal) {
    openHandling((std::string(allChanged) + "drift_mode=1\nhandling_top_speed=150\n").c_str());
    CHECK(test::choose("Everything back to 100%"));
    test::frames(25);
    checkNormal(models[0]);
    CHECK_EQUAL(TopSpeed::args[2].f, 0.0F);
}

TEST(speedCapIsLiftedAndPutBack) {
    openHandling();
    CHECK(test::choose("No speed cap"));
    test::frames(25);
    CHECK_EQUAL(physics[0].own[cap], 1000.0F);
    physics[0].own[cap] = 80.0F; /* the game wrote it again */
    test::frames(25);
    CHECK_EQUAL(physics[0].own[cap], 1000.0F);
    drive(1);
    CHECK_EQUAL(physics[0].own[cap], 80.0F);
    CHECK_EQUAL(physics[1].own[cap], 1000.0F);
    CHECK(test::choose("No speed cap"));
    test::frames(25);
    CHECK_EQUAL(physics[1].own[cap], 150.0F);
}

TEST(sharedOrOddSpeedCapsAreLeftAlone) {
    start("no_speed_cap=1\n");
    physics[0].handling = &physics[1];
    physics[1].own[cap] = 0.07F;
    drive(0);
    CHECK_EQUAL(physics[0].own[cap], 150.0F);
    drive(1);
    CHECK_EQUAL(physics[1].own[cap], 0.07F);
}

TEST(handlingIsGrayWhenItsPlaceIsNotKnown) {
    start(allChanged);
    test::remove(menu::addresses::vehicleHandling);
    test::remove(menu::natives::vehicleTopSpeed);
    drive(0);
    checkNormal(models[0]);
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Handling and drift"));
    CHECK(test::choose("Drift mode"));
    test::frames(25);
    checkNormal(models[0]);
    CHECK_EQUAL(TopSpeed::count, 0);
    test::press(test::openCombo);
    CHECK(test::game.saved.find("drift_mode=0\n") != std::string::npos);
}

TEST(garageHandlingOnlyChangesTheCarBeingDriven) {
    start(allChanged);
    drive(0);
    const HandlingPreset saved = captureHandling(Player::current().vehicle());
    walk();
    start();
    drive(0);
    useHandling(Player::current().vehicle(), saved);
    drive(0);
    CHECK_EQUAL(models[0].engine.power, 800.0F);
    drive(2);
    checkNormal(models[0]);
    checkNormal(models[1]);
    HandlingPreset other = saved;
    other.data[1] = 150;
    useHandling(Player::current().vehicle(), other);
    test::frames(25);
    CHECK_EQUAL(models[1].engine.power, 600.0F);
    drive(0);
    CHECK_EQUAL(models[0].engine.power, 800.0F);
    checkNormal(models[1]);
    HandlingPreset unchanged = saved;
    unchanged.data[0] = 8;
    useHandling(Player::current().vehicle(), unchanged);
    CHECK_EQUAL(captureHandling(Player::current().vehicle()).data[1], 100U); /* what the page has */
    HandlingPreset invalid = saved;
    invalid.data[1] = 99999;
    useHandling(Player::current().vehicle(), invalid);
    test::frames(25);
    checkNormal(models[0]);
}
