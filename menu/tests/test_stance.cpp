#include "check.hpp"
#include "fake_car.hpp"
#include "recorded.hpp"

/* Stance and wheels, which are parts of the car. */

using namespace ol;

namespace {

using Wake = test::Recorded<menu::natives::entityWake>;

constexpr uint32_t higher1 = textKeyOf("cmn_statmod_suspension_raise_01");
constexpr uint32_t higher2 = textKeyOf("cmn_statmod_suspension_raise_02");
constexpr uint32_t lower1 = textKeyOf("cmn_statmod_suspension_lower_01");
constexpr uint32_t frontWidth3 = textKeyOf("cmn_statmod_wheel_width_front_increase_03");
constexpr uint32_t frontWidth4 = textKeyOf("cmn_statmod_wheel_width_front_increase04");
constexpr uint32_t greyTyres = 0x0f52db0c;
constexpr uint32_t whiteTyres = 0xfdd197a6;
constexpr uint32_t rims = 5;

constexpr auto frontWidth = PartSlot{textKeyOf("wheel_width_front")};

const std::vector<VehiclePart> known = {
    {.id = higher1, .slot = PartSlot::Suspension},
    {.id = higher2, .slot = PartSlot::Suspension},
    {.id = lower1, .slot = PartSlot::Suspension},
    {.id = frontWidth3, .slot = frontWidth},
    {.id = frontWidth4, .slot = frontWidth},
    {.id = greyTyres, .slot = PartSlot{0xf3bd038d}},
    {.id = whiteTyres, .slot = PartSlot{0xf3bd038d}},
    {.id = rims, .slot = PartSlot::Rims},
};

void openVehicleMenu(const std::vector<uint32_t> &worn, const char *settings = nullptr) {
    test::start(settings);
    FakeCar::use(known, worn);
    Wake::use();
    test::putRest(needs<Vehicle::partNeeds>);
    test::openMenu();
    CHECK(test::choose("Vehicles"));
}

} // namespace

TEST(startsWithTheStanceOfTheCar) {
    openVehicleMenu({higher1, rims});
    CHECK(test::choose("Stance and wheels"));
    test::select("Ride height");
    test::press(buttons::padRight);
    CHECK(FakeCar::wears(higher2));
    CHECK(!FakeCar::wears(higher1));
    CHECK(FakeCar::wears(rims));
    test::frames(20);
    CHECK(Wake::count > 0);
}

TEST(resetsTheStanceToWhatTheCarHad) {
    openVehicleMenu({higher1});
    CHECK(test::choose("Stance and wheels"));
    test::select("Ride height");
    test::press(buttons::padLeft);
    CHECK_EQUAL(FakeCar::wornParts(), 0U);
    test::press(buttons::padLeft);
    CHECK(FakeCar::wears(lower1));
    test::select("Colour of the tyres");
    test::press(buttons::padRight);
    test::press(buttons::padRight);
    CHECK(FakeCar::wears(whiteTyres));

    CHECK(test::choose("As it was before"));
    CHECK(FakeCar::wears(higher1));
    CHECK_EQUAL(FakeCar::wornParts(), 1U);
}

TEST(changesOneAxle) {
    openVehicleMenu({frontWidth3});
    CHECK(test::choose("Stance and wheels"));
    test::select("Wheels");
    test::press(buttons::padRight);
    test::select("Width of the wheels");
    test::press(buttons::padRight);
    CHECK(FakeCar::wears(frontWidth4));
    CHECK(!FakeCar::wears(frontWidth3));
}

TEST(stanceTellsWhenTheGameHasNoSuchPart) {
    openVehicleMenu({higher2});
    CHECK(test::choose("Stance and wheels"));
    test::select("Ride height");
    test::press(buttons::padRight); /* there is no third one here */
    CHECK_EQUAL(test::game.help, "The game does not have this part.");
    CHECK(FakeCar::wears(higher2));
    test::press(buttons::padLeft); /* the row went back to 2 */
    CHECK(FakeCar::wears(higher1));
}

TEST(stanceForgetsTheCarsOfAnotherSave) {
    openVehicleMenu({higher1});
    CHECK(test::choose("Stance and wheels"));
    test::select("Ride height");
    test::press(buttons::padRight);
    CHECK(FakeCar::wears(higher2));
    test::press(test::openCombo);
    test::game.loading = 1;
    test::frames(5);
    test::game.loading = 0;
    test::frames(200);
    test::openMenu(); /* still on this page */
    CHECK(test::choose("As it was before"));
    CHECK_EQUAL(test::game.help, "You changed nothing on it here.");
    CHECK(FakeCar::wears(higher2));
}

TEST(garageKeepsTheStance) {
    openVehicleMenu({});
    CHECK(test::choose("Stance and wheels"));
    test::select("Ride height");
    test::press(buttons::padRight);
    test::press(buttons::circle);
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Save my vehicle in this slot"));
    test::press(test::openCombo);
    const size_t at = test::game.saved.find("garage0=000007000000");
    CHECK(at != std::string::npos);
    CHECK(test::game.saved[at + 20] != '\n'); /* the part of the stance */
}
