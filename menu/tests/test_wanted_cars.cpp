#include "check.hpp"
#include "fake_natives.hpp"
#include "game.hpp"
#include "missions/wanted_cars.hpp"
#include "recorded.hpp"
#include "vehicle/looks.hpp"

#include "ol/ol.hpp"

#include <set>
#include <string>
#include <string_view>

/* The cars that Moses, Randy and Wyman ask for. */

using namespace ol;

namespace {

/* What the game's table of looks calls the one for each of them. */
std::string_view lookFor(std::string_view buyer) {
    return buyer == "Moses" ? "Mechanic Order List" : buyer == "Wyman" ? "Project Cars" : "Export List Stage0";
}

const VehicleLook *lookNamed(VehicleModel model, std::string_view name) {
    for (const VehicleLook &look : looksOf(static_cast<uint64_t>(model))) {
        if (name == look.name()) {
            return &look;
        }
    }
    return nullptr;
}

} // namespace

TEST(theCarsPeopleWantHaveTheLookOfTheGame) {
    int32_t without = 0;
    for (const CarBuyer &buyer : carBuyers) {
        for (const WantedCar &car : buyer.cars) {
            const VehicleInfo *const info = infoOf(car.model);
            CHECK(info != nullptr);
            if (info == nullptr) {
                continue;
            }
            CHECK(std::string_view(car.name).find(info->englishName) != std::string_view::npos);
            const VehicleLook *const look = lookNamed(car.model, lookFor(buyer.name));
            if (look == nullptr) {
                without++;
                const std::string name = info->englishName;
                CHECK(name == "Yosemite 1500" || name == "Thrax");
                CHECK_EQUAL(car.look.variant, 0U);
                continue;
            }
            CHECK_EQUAL(car.look.variant, look->variant().variant);
            CHECK_EQUAL(car.look.detail, look->variant().detail);
        }
    }
    CHECK_EQUAL(without, 2);
}

/* The game has an export look for each car that Randy buys, and for no other. Only the Thrax has none. */
TEST(noCarOfRandyIsMissing) {
    std::set<uint64_t> wanted;
    int32_t rows = 0;
    for (const CarBuyer &buyer : carBuyers) {
        if (std::string_view(buyer.name).starts_with("Randy")) {
            for (const WantedCar &car : buyer.cars) {
                wanted.insert(static_cast<uint64_t>(car.model));
                rows++;
            }
        }
    }
    CHECK_EQUAL(rows, 22);
    std::set<uint64_t> known = {hashOf("thrax")};
    for (const VehicleInfo &info : allVehicles()) {
        if (lookNamed(info.model, "Export List Stage0") != nullptr) {
            known.insert(static_cast<uint64_t>(info.model));
        }
    }
    CHECK(wanted == known);
}

TEST(theCarsPeopleWantAreUnderMissions) {
    test::start();
    test::putRest(needs<vehicleNeeds>);
    test::putRest(needs<Player::teleportNeeds>);
    test::openMenu();
    CHECK(test::choose("Missions"));
    CHECK(test::choose("Cars for Moses, Randy and Wyman"));
    CHECK(test::choose("Spots of Randy's wish list"));
    CHECK(test::select("N1N Club"));
    test::press(buttons::circle);
    CHECK(test::choose("Spots of Moses' cars"));
    CHECK(test::select("Karin '85 Futo"));
    CHECK(!test::select("N1N Club"));
    test::press(buttons::circle);
    using ModelLoaded = test::Recorded<natives::modelLoaded>;
    ModelLoaded::use();
    CHECK(test::choose("Cars for Moses"));
    CHECK(test::choose("Get the '85 Futo"));
    test::frames(3);
    CHECK(ModelLoaded::count > 0);
    CHECK_EQUAL(ModelLoaded::args[0].u, hashOf("futo"));
}
