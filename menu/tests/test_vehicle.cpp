#include "check.hpp"
#include "fake_car.hpp"
#include "fake_entities.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cstring>
#include <vector>

/* The Vehicles page: cars that the player made theirs, and jumping with R3. */

using namespace ol;

namespace {

/* Slots that no other test has a car in, as the menu remembers the ones that it made and those made the player's. */
using Cars = test::FakeEntities<8>;

constexpr size_t kindField = 0x30;
constexpr size_t idField = 0x9c;
constexpr size_t archetypeField = 0x20;
constexpr size_t modelField = 0x60;

alignas(8) uint8_t archetype[0x80];
std::vector<uintptr_t> removed;
int32_t last; /* the slot of the player's last vehicle */

void putCar(int32_t slot) {
    const void *const type = archetype;
    Cars::set(slot, archetypeField, type);
    Cars::set(slot, kindField, EntityKind::Vehicle);
    Cars::set(slot, idField, static_cast<uint32_t>(200 + slot));
}

void seconds(float time) {
    constexpr uint64_t step = 200'000; /* microseconds */
    for (auto left = static_cast<int64_t>(time * 1'000'000.0F); left > 0; left -= step) {
        test::game.clock += step;
        test::frame();
    }
}

void spawnAs(int32_t slot) {
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Get the vehicle in this slot"));
    test::frames(5);
    putCar(slot);
    test::frames(3);
    test::press(buttons::circle);
}

void loadASave() {
    test::game.loading = 1;
    test::frames(3);
    test::game.loading = 0;
    while (!isInPlay()) {
        test::frame();
    }
}

bool isRemoved(int32_t slot) {
    return std::ranges::find(removed, Cars::object(slot)) != removed.end();
}

} // namespace

TEST(aCarMadeTheirsIsNeverRemovedForANewOne) {
    test::start("garage0=000007000000\n");
    using ModelLoaded = test::Recorded<natives::modelLoaded>;
    ModelLoaded::use();
    ModelLoaded::result = 1;
    Cars::use(EntityKind::Vehicle);
    test::put(values::entityKind, kindField);
    test::put(values::entityId, idField);
    test::put(values::entityArchetype, archetypeField);
    test::put(values::archetypeModel, modelField);
    constexpr uint64_t model = 7;
    std::memcpy(archetype + modelField, &model, sizeof model);
    test::put(
        addresses::vehicleCreate, +[](const void * /*options*/, const void * /*extras*/, int32_t *answer) {
            constexpr int32_t queued = 5;
            *answer = queued;
            return 9;
        });
    test::put(addresses::vehicleDelete, +[](uintptr_t object) { removed.push_back(object); });
    test::put(
        natives::lastVehicle, +[](NativeContext *context) {
            const Handle car = Cars::handle(last);
            std::memcpy(context->result, &car, sizeof car);
        });
    test::putRest(needs<vehicleNeeds, Vehicle::partNeeds, menu::natives::vehicleTracker, menu::natives::vehicleSetAlarm,
                        menu::natives::vehicleLock, menu::natives::vehicleOwner, menu::natives::playerAddVehicle>);
    removed.clear();
    test::openMenu();
    CHECK(test::choose("Vehicles"));

    spawnAs(1);
    seconds(5);
    spawnAs(2);
    seconds(5);
    CHECK(isRemoved(1)); /* the usual way */

    last = 2;
    CHECK(test::choose("New vehicles and trackers"));
    CHECK(test::choose("Make it mine"));
    test::press(buttons::circle);
    spawnAs(3);
    seconds(5);
    CHECK(!isRemoved(2));

    spawnAs(4); /* the one before it now waits to be removed */
    last = 3;
    CHECK(test::choose("New vehicles and trackers"));
    CHECK(test::choose("Make it mine"));
    test::press(buttons::circle);
    test::press(test::openCombo);
    loadASave(); /* such as after a death: the removal goes on after it */
    seconds(5);
    CHECK(!isRemoved(3));
}

namespace {

int32_t jumps;

void drive(const char *settings = "vehicle_jumps=1\n") {
    test::start(settings);
    FakeCar::use({}, {});
    test::put(natives::entitySetVelocity, +[](NativeContext * /*context*/) { jumps++; });
    test::putRest(needs<Entity::velocityNeeds>);
    test::frames(2);
    jumps = 0;
}

/* Holds these, one after the other, and lets go. */
int32_t jumpsFor(std::initializer_list<uint32_t> held) {
    const int32_t before = jumps;
    for (const uint32_t down : held) {
        test::frame(down);
    }
    test::frames(3);
    return jumps - before;
}

} // namespace

/* R3 and R1 held, and one more button. */
TEST(doesNotJumpWithAHotkey) {
    drive("vehicle_jumps=1\nhotkey_r1_cross=player/god_mode\n");
    constexpr uint32_t both = buttons::r1 | buttons::r3;
    CHECK_EQUAL(jumpsFor({buttons::r1, both, both | buttons::cross, both, buttons::r1}), 0);
    CHECK_EQUAL(jumpsFor({buttons::r1, both, both | buttons::cross, buttons::r3}), 0);
    CHECK_EQUAL(jumpsFor({buttons::r3, both, both | buttons::cross, buttons::r3}), 0);
    CHECK_EQUAL(jumpsFor({buttons::r3}), 1); /* and still does on its own */
}

TEST(jumpsWhenR3IsLetGoOfAfterAShortPress) {
    drive();
    test::frame(buttons::r3);
    CHECK_EQUAL(jumps, 0);
    test::frame();
    CHECK_EQUAL(jumps, 1);
    CHECK_EQUAL(jumpsFor({buttons::r2, buttons::r2 | buttons::r3, buttons::r2}), 1); /* while driving */

    for (int32_t i = 0; i < 30; i++) {
        test::frame(buttons::r3);
    }
    CHECK_EQUAL(jumpsFor({}), 0); /* a long press */
}

TEST(doesNotJumpWithAnotherButton) {
    drive();
    CHECK_EQUAL(jumpsFor({buttons::r3, buttons::r3 | buttons::cross, buttons::r3}), 0);
    CHECK_EQUAL(jumpsFor({buttons::r3, buttons::r3 | buttons::r1, buttons::r3}), 0);
    CHECK_EQUAL(jumpsFor({buttons::padLeft, buttons::padLeft | buttons::r3}), 0); /* the quick wheel */
    CHECK_EQUAL(jumpsFor({test::openCombo}), 0);                                  /* opens the menu */
    CHECK_EQUAL(jumpsFor({buttons::r3}), 0);                                      /* and it is open */
    test::press(test::openCombo);
    CHECK_EQUAL(jumpsFor({buttons::r3, test::openCombo, buttons::r3}), 0); /* R3 first */
    test::press(test::openCombo);
    CHECK_EQUAL(jumpsFor({buttons::padRight, test::openCombo}), 0); /* D-pad Right first */
}
