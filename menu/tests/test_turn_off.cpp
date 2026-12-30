#include "check.hpp"
#include "fake_traffic.hpp"
#include "game.hpp"

#include "clothes/clothes.hpp"
#include "core/play.hpp"
#include "core/tasks.hpp"
#include "items/ground.hpp"
#include "money/money.hpp"
#include "ol/ol.hpp"
#include "teleport/unlock.hpp"
#include "weapons/loadouts.hpp"
#include "weapons/ranges.hpp"
#include "weapons/weapons.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

/* That "Turn everything off" forgets nobody. */

using namespace ol;

namespace {

/* Which feature ends the work of a file that does something again and again. */
struct Job {
    const char *file;
    const Feature &feature;
};

const Job jobs[] = {
    {"menu/pages/clothes/body_shape.cpp", bodyShapeFeature},
    {"menu/pages/clothes/outfits.cpp", outfitsFeature},
    {"menu/pages/items/worn_bag.cpp", ground::feature},
    {"menu/pages/money/money.cpp", moneyFeature},
    {"menu/pages/teleport/find_rewards.cpp", unlockFeature},
    {"menu/pages/teleport/sale.cpp", unlockFeature},
    {"menu/pages/teleport/unlock.cpp", unlockFeature},
    {"menu/pages/weapons/loadouts.cpp", loadoutsFeature},
    {"menu/pages/weapons/ranges.cpp", rangesFeature},
    {"menu/pages/weapons/weapons.cpp", weaponsFeature},
};

bool isListed(const Feature &feature) {
    return std::ranges::any_of(menuDefinition.features, [&](const Feature *each) { return each == &feature; });
}

/* The names of its settings say which one it is. */
std::string nameOf(const Feature &feature) {
    std::ostringstream text;
    text << "feature " << (std::ranges::find(menuDefinition.features, &feature) - menuDefinition.features.begin());
    for (const Setting &setting : feature.settings) {
        text << ' ' << setting.key();
    }
    return text.str();
}

} // namespace

/* What a loading screen has to end, this button has to end too. */
TEST(whatEndsAtALoadingScreenCanBeTurnedOff) {
    for (const Feature *feature : menuDefinition.features) {
        if (feature->events && feature->events->playEnded && !feature->stop && !feature->clear) {
            CHECK_EQUAL(nameOf(*feature), "has a `stop`, or endsByItself");
        }
    }
}

TEST(eachRepeatedJobHasAFeatureThatStopsIt) {
    std::set<std::string> known;
    for (const Job &job : jobs) {
        known.insert(job.file);
        CHECK(isListed(job.feature));
        CHECK(job.feature.stop != nullptr);
    }
    int32_t found = 0;
    for (const char *folder : {"menu/pages", "menu/common"}) {
        for (const auto &entry : std::filesystem::recursive_directory_iterator(folder)) {
            std::ifstream file(entry.path());
            std::ostringstream text;
            text << file.rdbuf();
            if (entry.path().extension() == ".cpp" && text.str().find("Scheduler::every(") != std::string::npos) {
                found++;
                if (!known.contains(entry.path().generic_string())) {
                    CHECK_EQUAL(entry.path().generic_string(), "in `jobs` above, with the feature whose `stop` ends it");
                }
            }
        }
    }
    CHECK_EQUAL(found, static_cast<int32_t>(known.size()));
}

TEST(preferencesStay) {
    test::start("overlay=1\nfps=1\nfree_cam_inverted=1\nplayer_god=1\nno_vignette=1\n");
    turnSwitchesOff(false);
    const auto isOn = [](std::string_view key) {
        for (const Feature *feature : menuDefinition.features) {
            for (const Setting &setting : feature->settings) {
                if (key == setting.key()) {
                    return *setting.toggle();
                }
            }
        }
        CHECK(false);
        return false;
    };
    CHECK(!isOn("player_god"));
    CHECK(isOn("no_vignette")); /* only how it looks */
    turnFeaturesOff();
    CHECK(!isOn("no_vignette"));
    CHECK(isOn("overlay"));
    CHECK(isOn("fps"));
    CHECK(isOn("free_cam_inverted"));
}

TEST(turningEverythingOffEndsAddingMoney) {
    test::start("");
    test::putRest(needs<Player::moneyNeeds>);
    test::openMenu();
    CHECK(test::choose("Money"));
    CHECK(test::choose("Add"));
    CHECK_EQUAL(repeatingTasks(), 1);
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
    CHECK_EQUAL(repeatingTasks(), 0);
}

/* Every switch of the menu is on while a save loads, with the things that they made still there and without them. */
TEST(aLoadingScreenWithEverythingOn) {
    std::string all = "garage0=000007000000\ncar_name0=Mine\ncar_tune0=000009000038\ngarage_favourites=000001\n";
    int32_t switches = 0;
    for (const Feature *feature : menuDefinition.features) {
        for (const Setting &setting : feature->settings) {
            if (setting.toggle() != nullptr) {
                all += std::string(setting.key()) + "=1\n";
                switches++;
            }
        }
    }
    CHECK(switches > 100);
    for (const bool isOtherSave : {false, true}) {
        test::start(all.c_str());
        FakeTraffic::use();
        FakeTraffic::addCar(0, 100);
        FakeTraffic::rides[FakeTraffic::player] = FakeTraffic::Entities::handle(0);
        FakeTraffic::addPerson(1);
        test::frames(200);
        CHECK(isInPlay());
        test::game.loading = 1;
        test::frames(20);
        CHECK(!isInPlay());
        if (isOtherSave) {
            test::put(addresses::entityObject, fake::entityObject);
        }
        test::game.loading = 0;
        test::frames(200);
        CHECK(isInPlay());
        turnFeaturesOff();
        test::frames(60);
        for (const Feature *feature : menuDefinition.features) {
            CHECK(!feature->isBusy || !feature->isBusy()); /* nothing holds an update up */
        }
    }
}
