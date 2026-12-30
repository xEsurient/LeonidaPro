#include "check.hpp"
#include "fake_traffic.hpp"

/* Trailers on the player's vehicle, and the walk of a drunk player. */

using namespace ol;

namespace {

using Detach = test::Recorded<menu::natives::vehicleDetachTrailer>;
using Drunk = test::Recorded<menu::natives::pedDrunk>;

bool hasTrailer;
bool fits;
int32_t attached;
uint64_t pulledBy;
uint64_t pulled;

void addTrailer(int32_t slot, float distance) {
    alignas(8) static uint8_t archetype[0x80];
    const auto model = static_cast<uint64_t>(vehiclesOf(VehicleKind::Trailer)[0].model);
    std::memcpy(archetype + 0x60, &model, sizeof model);
    FakeTraffic::addCar(slot, 200 + static_cast<uint32_t>(slot));
    FakeTraffic::Entities::set(slot, 0x20, static_cast<const uint8_t *>(archetype));
    FakeTraffic::Entities::set(slot, 0x70, Vec3{.x = distance});
    FakeTraffic::places[slot] = {.x = distance};
}

void begin() {
    test::start();
    FakeTraffic::use();
    test::put(values::entityPlace, 0x70);
    test::put(values::entityCell, 0x7c);
    FakeTraffic::addCar(0, 100);
    FakeTraffic::rides[FakeTraffic::player] = FakeTraffic::Entities::handle(0);
    hasTrailer = false;
    fits = true;
    attached = 0;
    Detach::use();
    test::put(menu::natives::vehicleHasTrailer, +[](NativeContext *context) { context->result[0].u = hasTrailer; });
    test::put(menu::natives::vehicleAttachTrailer, +[](NativeContext *context) {
        attached++;
        pulledBy = context->args[0].u;
        pulled = context->args[2].u;
        hasTrailer = fits;
    });
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Driving"));
}

} // namespace

TEST(putsTheNearestTrailerOnAndTakesItOff) {
    begin();
    CHECK(test::choose("Attach the nearest trailer"));
    CHECK_EQUAL(test::game.help, "There is no trailer within 30 metres.");
    addTrailer(1, 25.0F);
    addTrailer(2, 12.0F);
    addTrailer(4, 60.0F);
    CHECK(test::choose("Attach the nearest trailer"));
    test::frames(80);
    CHECK_EQUAL(test::game.help, "The trailer is on.");
    CHECK_EQUAL(pulledBy, FakeTraffic::Entities::handle(0).lo);
    CHECK_EQUAL(pulled, FakeTraffic::Entities::handle(2).lo);
    CHECK(test::choose("Attach the nearest trailer"));
    CHECK_EQUAL(test::game.help, "Your vehicle has a trailer already.");
    CHECK_EQUAL(attached, 1);
    CHECK(test::choose("Release the trailer"));
    CHECK_EQUAL(Detach::count, 1);
    hasTrailer = false;
    CHECK(test::choose("Release the trailer"));
    CHECK_EQUAL(test::game.help, "Your vehicle has no trailer.");
    CHECK_EQUAL(Detach::count, 1);
}

TEST(tellsWhenATrailerDoesNotFitButNotAfterALoad) {
    begin();
    fits = false;
    addTrailer(1, 10.0F);
    CHECK(test::choose("Attach the nearest trailer"));
    test::frames(80);
    CHECK_EQUAL(test::game.help, "This trailer does not fit on your vehicle.");
    CHECK(test::choose("Attach the nearest trailer"));
    test::game.help.clear();
    test::game.loading = 1;
    test::frames(5);
    test::game.loading = 0;
    test::frames(100);
    CHECK_EQUAL(test::game.help, "");
}

TEST(theDrunkWalkStartsOnceAndEnds) {
    test::start("player_drunk=1\n");
    Drunk::use();
    test::frames(200);
    CHECK_EQUAL(Drunk::count, 1);
    CHECK_EQUAL(Drunk::args[2].i, 1);
    CHECK_EQUAL(Drunk::argument<float>(3), 1.0F);
    test::openMenu();
    CHECK(test::choose("Turn everything off"));
    test::frames(100);
    CHECK_EQUAL(Drunk::count, 2);
    CHECK_EQUAL(Drunk::args[2].i, 0);
}
