#include "check.hpp"
#include "fake_traffic.hpp"
#include "recorded.hpp"
#include "vehicle/parked_doors.hpp"

#include "ol/ol.hpp"

/* The doors of the vehicles that stand nearby. */

using namespace ol;

namespace {

using Open = test::Recorded<menu::natives::vehicleOpenDoor>;
using Shut = test::Recorded<menu::natives::vehicleShutDoors>;

void begin() {
    test::start("");
    FakeTraffic::use();
    test::put(values::entityPlace, 0x70);
    test::put(values::entityCell, 0x90);
    FakeTraffic::addCar(0, 100);
    FakeTraffic::rides[FakeTraffic::player] = FakeTraffic::Entities::handle(0);
    FakeTraffic::addCar(1, 101); /* it stands */
    FakeTraffic::addCar(2, 102);
    FakeTraffic::speeds[2] = {.x = 10.0F};
    Open::use();
    Shut::use();
    test::putRest(needs<parkedDoorNeeds>);
    test::frames(1); /* the first one sets the features up */
}

} // namespace

TEST(parkedVehiclesOpenTheirDoorsAndShutThemOnce) {
    begin();
    opensParkedDoors = true;
    test::frames(12);
    CHECK(Open::count >= 6);
    CHECK_EQUAL(Open::count % 6, 0);
    CHECK_EQUAL(Shut::count, 0);
    CHECK_EQUAL(Open::args[0].u, FakeTraffic::Entities::handle(1).lo); /* neither the own one nor one that drives */
    opensParkedDoors = false;
    test::frames(3);
    const int32_t opened = Open::count;
    const int32_t shut = Shut::count;
    CHECK(shut > 0);
    test::frames(40);
    CHECK_EQUAL(Open::count, opened);
    CHECK_EQUAL(Shut::count, shut);
}

TEST(everythingOffShutsTheDoorsOfParkedVehicles) {
    begin();
    opensParkedDoors = true;
    test::frames(12);
    parkedDoorsFeature.stop();
    CHECK(!opensParkedDoors);
    CHECK(Shut::count > 0);
}
