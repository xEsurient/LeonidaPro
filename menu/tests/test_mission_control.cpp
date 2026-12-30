#include "check.hpp"
#include "fake_missions.hpp"
#include "fake_pause_menu.hpp"

#include "ol/ol.hpp"

#include <string>

using namespace ol;

namespace {

constexpr int32_t readFrames = 40;

bool helpHas(const char *text) {
    return test::game.help.find(text) != std::string::npos;
}

/* On the page, in the middle of a mission or not. */
uint32_t open(FakeMissions &missions, bool isRunning) {
    const uint32_t mission = missions.add("First", FakeMissions::story, FakeMissions::open);
    missions.setState(mission, isRunning ? 1 : 0);
    test::openMenu();
    CHECK(test::choose("Missions"));
    test::frames(readFrames);
    return mission;
}

/* Both presses. */
void order(const char *label) {
    CHECK(test::choose(label));
    CHECK(helpHas("Press again"));
    test::press(buttons::cross);
}

void loadingScreen(int32_t frames = 3) {
    test::game.loading = 1;
    test::frames(frames);
    test::game.loading = 0;
    while (!isInPlay()) {
        test::frame();
    }
}

} // namespace

TEST(missionRowsAreGreyWithoutAMission) {
    test::start();
    FakeMissions missions;
    const FakePauseMenu pauseMenu;
    open(missions, false);
    for (const char *label : {"Restart from checkpoint", "Restart mission", "Skip this section", "Quit mission"}) {
        CHECK(test::choose(label));
        test::press(buttons::cross);
        test::frames(2);
        CHECK(test::shows("No mission is running."));
    }
    CHECK(FakePauseMenu::sent.empty());
    CHECK_EQUAL(missions.locks(), 0);
}

TEST(missionRowsAskTwiceAndTellTheGameOnce) {
    test::start();
    FakeMissions missions;
    FakePauseMenu pauseMenu;
    pauseMenu.offer(true, true, false, true);
    open(missions, true);
    CHECK(test::choose("Quit mission"));
    CHECK(helpHas("Press again to leave it"));
    CHECK(test::choose("Restart mission")); /* another one asks again */
    CHECK(helpHas("Press again to start it"));
    CHECK(FakePauseMenu::sent.empty());
    test::press(buttons::cross);
    test::frames(readFrames);
    CHECK_EQUAL(FakePauseMenu::sent.size(), 1U);
    CHECK_EQUAL(FakePauseMenu::menu, 0x01c46ad2U);
    CHECK_EQUAL(FakePauseMenu::sent[0].event, 0xb841988cU);
    CHECK_EQUAL(FakePauseMenu::sent[0].index, 0);
    CHECK_EQUAL(FakePauseMenu::sent[0].action, 0x686063b4U);
    CHECK_EQUAL(FakePauseMenu::sent[0].data, 0U);
}

TEST(eachMissionRowHasItsOwnAction) {
    constexpr struct {
        const char *label;
        uint32_t action;
    } rows[] = {{"Restart from checkpoint", 0x1ba4ef77},
                {"Restart mission", 0x686063b4},
                {"Skip this section", 0xb0d1f534},
                {"Quit mission", 0xc9738cd6}};
    for (int32_t i = 0; i < 4; i++) {
        test::start();
        FakeMissions missions;
        FakePauseMenu pauseMenu;
        pauseMenu.offer(i == 0, i == 1, i == 2, i == 3); /* and its own switch */
        open(missions, true);
        for (int32_t k = 0; k < 4; k++) {
            if (k != i) {
                CHECK(test::choose(rows[k].label));
                test::press(buttons::cross);
                CHECK(test::shows("The game does not offer this right now."));
            }
        }
        CHECK(FakePauseMenu::sent.empty());
        order(rows[i].label);
        test::frames(2);
        CHECK_EQUAL(FakePauseMenu::sent.size(), 1U);
        CHECK_EQUAL(FakePauseMenu::sent[0].action, rows[i].action);
    }
}

TEST(missionRowsFollowWhatTheGameOffers) {
    test::start();
    FakeMissions missions;
    FakePauseMenu pauseMenu;
    pauseMenu.offer(false, true, false, true);
    open(missions, true);
    CHECK(test::choose("Skip this section"));
    test::press(buttons::cross);
    CHECK(FakePauseMenu::sent.empty());
    pauseMenu.offer(true, true, true, true);
    test::frames(readFrames);
    order("Skip this section");
    test::frames(2);
    CHECK_EQUAL(FakePauseMenu::sent.size(), 1U);
}

TEST(aMissionWithoutTheseRowsIsLeftAlone) {
    test::start();
    FakeMissions missions;
    const FakePauseMenu pauseMenu;
    open(missions, true);
    CHECK(test::choose("Quit mission"));
    test::press(buttons::cross);
    test::frames(2);
    CHECK(test::shows("The game does not offer this in this mission."));
    CHECK(FakePauseMenu::sent.empty());
}

TEST(nothingIsSentThatNobodyHears) {
    test::start();
    FakeMissions missions;
    FakePauseMenu pauseMenu;
    pauseMenu.offer(true, true, true, true);
    pauseMenu.listen(false);
    open(missions, true);
    CHECK(test::choose("Quit mission"));
    test::press(buttons::cross);
    test::frames(2);
    CHECK(test::shows("does not take orders"));
    CHECK(FakePauseMenu::sent.empty());
}

TEST(anOfferThatEndsBetweenThePressesCounts) {
    test::start();
    FakeMissions missions;
    FakePauseMenu pauseMenu;
    pauseMenu.offer(true, true, true, true);
    open(missions, true);
    CHECK(test::choose("Quit mission"));
    pauseMenu.offer(true, true, true, false);
    test::press(buttons::cross);
    test::frames(readFrames);
    CHECK(FakePauseMenu::sent.empty());
    CHECK(helpHas("does not offer this right now"));
}

TEST(anOrderIsDroppedWithoutAHud) {
    test::start();
    FakeMissions missions;
    FakePauseMenu pauseMenu;
    pauseMenu.offer(true, true, true, true);
    open(missions, true);
    CHECK(test::choose("Quit mission"));
    test::game.isHudVisible = false;
    test::press(buttons::cross);
    test::frames(80);
    test::game.isHudVisible = true;
    test::frames(5);
    CHECK(FakePauseMenu::sent.empty());
    CHECK(helpHas("did not take it"));
}

TEST(tellsWhenTheGameDoesNotReact) {
    constexpr int32_t mostFrames = 320;
    test::start();
    FakeMissions missions;
    FakePauseMenu pauseMenu;
    pauseMenu.offer(true, true, true, true);
    open(missions, true);
    order("Quit mission");
    test::frames(readFrames);
    pauseMenu.offer(false, false, false, false);
    test::frames(mostFrames);
    CHECK(!helpHas("did not react"));
    pauseMenu.offer(true, true, true, true);
    test::frames(readFrames);
    order("Quit mission");
    test::frames(readFrames);
    CHECK(test::choose("Quit mission"));
    CHECK(helpHas("still busy"));
    test::frames(mostFrames);
    CHECK(helpHas("did not react"));
    CHECK_EQUAL(FakePauseMenu::sent.size(), 2U);
}

TEST(theMenuSurvivesTheLoadingScreenOfARestart) {
    test::start();
    FakeMissions missions;
    FakePauseMenu pauseMenu;
    pauseMenu.offer(true, true, true, true);
    const uint32_t mission = open(missions, true);
    order("Restart mission");
    test::frame();
    CHECK_EQUAL(FakePauseMenu::sent.size(), 1U);
    pauseMenu.withdraw(); /* the script ends */
    missions.setState(mission, -1);
    test::game.isHudVisible = false;
    loadingScreen(200);
    test::game.isHudVisible = true;
    pauseMenu.offer(true, true, false, true);
    missions.setState(mission, 1);
    test::frames(400);
    CHECK_EQUAL(FakePauseMenu::sent.size(), 1U); /* nothing is sent a second time */
    CHECK(!helpHas("did not react"));
    test::openMenu();
    CHECK(test::choose("Restart mission") || (test::choose("Missions") && test::choose("Restart mission")));
    CHECK(helpHas("Press again"));
    test::press(buttons::cross);
    test::frames(2);
    CHECK_EQUAL(FakePauseMenu::sent.size(), 2U);
}

TEST(aLoadBetweenTheTwoPressesAsksAgain) {
    test::start();
    FakeMissions missions;
    FakePauseMenu pauseMenu;
    pauseMenu.offer(true, true, true, true);
    open(missions, true);
    CHECK(test::choose("Restart mission"));
    loadingScreen();
    test::frames(readFrames);
    test::openMenu();
    if (!test::choose("Restart mission")) {
        CHECK(test::choose("Missions") && test::choose("Restart mission"));
    }
    test::frames(2);
    CHECK(FakePauseMenu::sent.empty());
}

TEST(turnEverythingOffDropsAnOrder) {
    test::start();
    FakeMissions missions;
    FakePauseMenu pauseMenu;
    pauseMenu.offer(true, true, true, true);
    open(missions, true);
    CHECK(test::choose("Quit mission"));
    test::game.isHudVisible = false;
    test::press(buttons::cross);
    turnFeaturesOff();
    test::game.isHudVisible = true;
    test::frames(readFrames);
    CHECK(FakePauseMenu::sent.empty());
}

TEST(missionRowsNeedTheirAddresses) {
    test::start();
    FakeMissions missions;
    FakePauseMenu pauseMenu;
    pauseMenu.offer(true, true, true, true);
    test::remove(menu::addresses::menuEventSend);
    open(missions, true);
    CHECK(test::choose("Quit mission"));
    test::press(buttons::cross);
    test::frames(2);
    CHECK(FakePauseMenu::sent.empty());
}

TEST(strangeScriptDataIsNotOffered) {
    test::start();
    FakeMissions missions;
    FakePauseMenu pauseMenu;
    constexpr uint32_t quit = scriptNameOf("_quitMissionEnabled");
    const auto offers = [] { return ScriptData::find(scriptNameOf("QuitInstancedMission")).isOn(quit); };
    pauseMenu.offer(true, true, true, true);
    CHECK(offers());
    pauseMenu.breakHandle();
    CHECK(!offers());
    pauseMenu.offer(true, true, true, true);
    CHECK(offers());
    pauseMenu.breakStride();
    CHECK(!offers());
    CHECK_EQUAL(missions.locks(), 0);
}
