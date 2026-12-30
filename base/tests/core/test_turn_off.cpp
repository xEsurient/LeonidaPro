#include "check.hpp"
#include "game.hpp"
#include "menu.hpp"

/* Turning features off. */

using namespace ol;

namespace {

int32_t stops;
int32_t clears;
bool wasOnAtStop;

void start(Switches switches) {
    stops = clears = 0;
    wasOnAtStop = false;
    test::plainFeature.switches = switches;
    test::plainFeature.stop = [] {
        stops++;
        wasOnAtStop = test::plainSwitch;
    };
    test::plainFeature.clear = [] { clears++; };
    test::usePlainSwitch(true);
    test::start("plain=1\nflag=1\n");
    CHECK(test::plainSwitch);
}

void end() {
    test::plainFeature.switches = Switches::End;
    test::plainFeature.stop = nullptr;
    test::plainFeature.clear = nullptr;
    test::usePlainSwitch(false);
}

} // namespace

TEST(turnsOffTheSwitchesBeforeItStops) {
    start(Switches::End);
    turnFeaturesOff();
    CHECK(!test::plainSwitch);
    CHECK_EQUAL(clears, 1);
    CHECK_EQUAL(stops, 1);
    CHECK(!wasOnAtStop);
    CHECK(test::flag); /* it is on at first */
    end();
}

TEST(beforePlayOnlyVariablesAreSet) {
    start(Switches::End);
    turnSwitchesOff(false);
    CHECK(!test::plainSwitch);
    CHECK_EQUAL(clears, 1);
    CHECK_EQUAL(stops, 0);
    end();
}

TEST(looksCanComeBack) {
    start(Switches::EndLooks);
    turnSwitchesOff(false);
    CHECK(test::plainSwitch);
    CHECK_EQUAL(clears, 0);
    turnSwitchesOff(true);
    CHECK(!test::plainSwitch);
    end();
}

TEST(preferencesStayButTheWorkEnds) {
    start(Switches::Stay);
    turnFeaturesOff();
    CHECK(test::plainSwitch);
    CHECK_EQUAL(clears, 1); /* such as the main switch of something whose choices stay */
    CHECK_EQUAL(stops, 1);
    end();
}
