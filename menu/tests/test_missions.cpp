#include "check.hpp"
#include "fake_car.hpp"
#include "fake_missions.hpp"
#include "fake_pause_menu.hpp"
#include "recorded.hpp"

#include <cstring>

#include "ol/ol.hpp"

#include "missions/story_watch.hpp"

using namespace ol;

namespace {

using Place = test::Recorded<natives::entityMove>;
using AddMark = test::Recorded<menu::natives::mapMarkAdd>;
using LeaveVehicle = test::Recorded<menu::natives::pedLeaveVehicle>;

constexpr int32_t teleportFrames = 200; /* it waits for the world to load */
constexpr Vec3 somewhere = {.x = 100.0F, .y = 200.0F, .z = 30.0F};

void start() {
    test::start();
    Place::use();
    AddMark::use();
    LeaveVehicle::use();
    test::putRest(needs<Player::teleportNeeds>);
    test::putRest(needs<menu::natives::mapMarkAdd, menu::natives::mapMarkMove, menu::natives::markRemove>);
}

void openGroup(const char *name) {
    test::openMenu();
    CHECK(test::choose("Missions"));
    CHECK(test::choose(name));
}

} // namespace

TEST(listsTheStoryByWhatTheGameSays) {
    start();
    FakeMissions missions;
    const uint32_t done = missions.add("First", FakeMissions::story, FakeMissions::open | FakeMissions::done);
    const uint32_t offered = missions.add("Second", FakeMissions::story, FakeMissions::open);
    const uint32_t paused = missions.add("Third", FakeMissions::story, FakeMissions::seen);
    const uint32_t locked = missions.add("Fourth", FakeMissions::story, 0);
    missions.offer(offered, true);
    missions.addToStory(1, done, 1001);
    missions.addToStory(2, offered, 1002);
    missions.addToStory(3, paused, 1003);
    missions.addToStory(4, locked, 1004);
    missions.addToStory(5, missions.addTitle("Fifth"), 1005);
    openGroup("Story");
    CHECK(test::shows("Available (1)"));
    CHECK(test::shows("Not offered now (1)"));
    CHECK(test::shows("Done (1)"));
    CHECK(test::shows("Locked (1)"));
    CHECK(test::shows("Not known (1)"));
    CHECK(!test::shows("Running (1)"));
    CHECK_EQUAL(missions.locks(), 0);

    CHECK(test::choose("Fourth"));
    CHECK(test::shows("Locked"));
    CHECK(test::shows("4"));
}

TEST(showsAMissionThatStartsWhileItsPageIsOpen) {
    start();
    FakeMissions missions;
    const uint32_t mission = missions.add("First", FakeMissions::story, FakeMissions::open);
    missions.offer(mission, true);
    missions.setState(mission, 0);
    missions.addToStory(1, mission, 1001);
    openGroup("Story");
    CHECK(test::choose("First"));
    CHECK(test::shows("Available"));
    missions.setState(mission, 1);
    test::frames(2);
    CHECK(test::shows("Running"));
}

TEST(partsOfAMissionAreOneRow) {
    start();
    FakeMissions missions;
    const uint32_t notTaken = missions.add("Heist", FakeMissions::story, 0);
    const uint32_t taken = missions.add("Heist", FakeMissions::story, FakeMissions::seen | FakeMissions::done, somewhere);
    const uint32_t other = missions.add("Heist", FakeMissions::story, 0);
    missions.addToStory(1, missions.addTitle("Heist"), 1001);
    missions.addToStory(1, notTaken, 1001);
    missions.addToStory(1, taken, 1001);
    missions.addToStory(2, other, 1002);
    openGroup("Story");
    CHECK(test::shows("Done (1)"));
    CHECK(test::shows("Locked (1)"));
    CHECK(test::choose("Heist"));
    CHECK(test::choose("Go to its start"));
    test::frames(teleportFrames);
    CHECK_EQUAL(Place::argument<Vec3>(2).x, somewhere.x);
}

TEST(contactsAreWhatTheStoryDoesNotHave) {
    start();
    FakeMissions missions;
    missions.addToStory(1, missions.add("Prologue", FakeMissions::story, 0), 1001);
    missions.add("Stranger", FakeMissions::story, 0);
    missions.add("Errand", FakeMissions::story, 0);
    missions.add("Errand", FakeMissions::story, FakeMissions::seen | FakeMissions::done);
    missions.add("Sprint", FakeMissions::race, 0);
    openGroup("Contacts and strangers");
    CHECK(test::shows("Stranger"));
    CHECK(test::shows("Done (1)"));
    CHECK(test::shows("Locked (1)"));
    CHECK(!test::shows("Prologue"));
    CHECK(!test::shows("Sprint"));
    test::press(buttons::circle);
    CHECK(test::choose("Races and challenges"));
    CHECK(test::shows("Sprint"));
}

TEST(marksTheStartOfAMission) {
    start();
    FakeMissions missions;
    missions.add("Stranger", FakeMissions::story, 0, somewhere);
    missions.add("Nowhere", FakeMissions::story, 0, {});
    openGroup("Contacts and strangers");
    CHECK(test::choose("Stranger"));
    CHECK(test::choose("Mark its start on the map"));
    CHECK_EQUAL(AddMark::argument<Vec3>(1).y, somewhere.y);
    CHECK(test::choose("Remove the mark"));
    test::press(buttons::circle);
    CHECK(test::choose("Nowhere"));
    CHECK(test::choose("Go to its start"));
    CHECK(test::game.help.find("no place") != std::string::npos);
    test::frames(teleportFrames);
    CHECK_EQUAL(Place::count, 0);
}

TEST(goesToTheStartWithoutTheCar) {
    start();
    FakeCar::use({}, {});
    FakeMissions missions;
    missions.add("Stranger", FakeMissions::story, 0, somewhere);
    openGroup("Contacts and strangers");
    CHECK(test::choose("Stranger"));
    CHECK(test::choose("Go to its start"));
    CHECK_EQUAL(LeaveVehicle::count, 1);
    test::frames(5);
    CHECK_EQUAL(Place::count, 0);
    test::put(natives::pedVehicle, +[](NativeContext *context) { context->result[0].u = 0; });
    test::frames(teleportFrames);
    CHECK_EQUAL(Place::argument<Vec3>(2).x, somewhere.x);
}

TEST(emptyListsAreNotAProblem) {
    start();
    const FakeMissions missions;
    openGroup("Activities");
    CHECK(test::shows("known by the game"));
}

namespace {

FakeMissions *fake; /* that the natives below work on */

/* The game's part in it. */
void useReplayNatives(FakeMissions &missions) {
    fake = &missions;
    test::put(
        menu::natives::missionScriptSwitch, +[](NativeContext *context) {
            CHECK_EQUAL(context->args[1].u, 7U);
            fake->offer(static_cast<uint32_t>(context->args[0].u), context->args[2].u != 0);
        });
    test::put(
        menu::natives::missionFlagSet, +[](NativeContext *context) {
            fake->flags(static_cast<uint32_t>(context->args[0].u)) |= 1U << context->args[1].u;
        });
    test::put(
        menu::natives::missionFlagClear, +[](NativeContext *context) {
            fake->flags(static_cast<uint32_t>(context->args[0].u)) &= ~(1U << context->args[1].u);
        });
}

void openMission(const char *title) {
    openGroup("Contacts and strangers");
    CHECK(test::choose(title));
}

void backToMissions() {
    test::press(buttons::circle);
    test::press(buttons::circle);
}

bool helpHas(const char *text) {
    return test::game.help.find(text) != std::string::npos;
}

constexpr uint32_t doneFlags = FakeMissions::open | FakeMissions::done;

} // namespace

TEST(offersADoneMissionAgainAndPutsItBack) {
    start();
    FakeMissions missions;
    useReplayNatives(missions);
    const uint32_t mission = missions.add("Stranger", FakeMissions::story, doneFlags);
    openMission("Stranger");
    CHECK(test::choose("Offer it again"));
    CHECK(helpHas("press again"));
    CHECK(!missions.isOffered(mission));
    CHECK(test::choose("Offer it again"));
    CHECK(missions.isOffered(mission));
    CHECK_EQUAL(missions.flags(mission), FakeMissions::open);

    test::frames(60);
    backToMissions();
    CHECK(test::choose("Put it back as it was"));
    test::press(buttons::cross);
    CHECK(!missions.isOffered(mission));
    CHECK_EQUAL(missions.flags(mission), doneFlags);
    CHECK(test::shows("none"));
}

TEST(replayIsOverWhenTheMissionIsDoneAgain) {
    start();
    FakeMissions missions;
    useReplayNatives(missions);
    const uint32_t mission = missions.add("Stranger", FakeMissions::story, doneFlags);
    openMission("Stranger");
    CHECK(test::choose("Offer it again"));
    test::press(buttons::cross);
    CHECK_EQUAL(missions.flags(mission), FakeMissions::open);
    test::frames(60);

    /* The player does it, and the game marks it as done. */
    missions.setState(mission, 1);
    test::frames(60);
    backToMissions();
    CHECK(test::shows("running"));
    CHECK(test::choose("Put it back as it was"));
    test::press(buttons::cross);
    CHECK(helpHas("Leave the mission first"));
    missions.flags(mission) = doneFlags;
    missions.offer(mission, false);
    missions.setState(mission, -1);
    test::frames(60);
    CHECK(helpHas("replay is over"));
    CHECK(test::shows("none"));
}

TEST(gameStopsOfferingAReplayThatIsOver) {
    start();
    FakeMissions missions;
    useReplayNatives(missions);
    const uint32_t mission = missions.add("Stranger", FakeMissions::story, doneFlags);
    openMission("Stranger");
    CHECK(test::choose("Offer it again"));
    test::press(buttons::cross);
    missions.setState(mission, 1);
    test::frames(60);
    missions.flags(mission) = doneFlags;
    missions.setState(mission, 0);
    CHECK(missions.isOffered(mission));
    test::frames(60);
    CHECK(!missions.isOffered(mission));
    CHECK(helpHas("replay is over"));
}

namespace {

void loadASave() {
    test::game.loading = 1;
    test::frames(3);
    test::game.loading = 0;
    while (!isInPlay()) {
        test::frame();
    }
}

} // namespace

namespace {

/* Offers "Stranger" again, and plays it until just before it ends. */
uint32_t replayStranger(FakeMissions &missions) {
    useReplayNatives(missions);
    const uint32_t mission = missions.add("Stranger", FakeMissions::story, doneFlags);
    openMission("Stranger");
    CHECK(test::choose("Offer it again"));
    test::press(buttons::cross);
    missions.setState(mission, 1);
    test::frames(60);
    return mission;
}

constexpr int32_t untilLeft = 30 * 25; /* the menu waits 20 seconds */

} // namespace

TEST(aReplayThatIsLeftCountsAsDoneAgain) {
    start();
    FakeMissions missions;
    const uint32_t mission = replayStranger(missions);
    missions.setState(mission, 0);
    test::frames(30 * 15); /* the game may ask whether to try again */
    CHECK_EQUAL(missions.flags(mission), FakeMissions::open);
    CHECK(missions.isOffered(mission));
    missions.setState(mission, 1);
    test::frames(60);
    missions.setState(mission, 0);
    test::frames(30 * 15); /* it counts from the start again */
    CHECK_EQUAL(missions.flags(mission), FakeMissions::open);
    test::frames(untilLeft);
    CHECK_EQUAL(missions.flags(mission), doneFlags);
    CHECK(!missions.isOffered(mission));
    CHECK(helpHas("You left the replayed mission"));
    backToMissions();
    CHECK(test::shows("none"));
}

TEST(aReplayIsNotEndedWhileTheGameSaysAMissionRuns) {
    static uint8_t mission;
    start();
    FakeMissions missions;
    const uint32_t replayed = replayStranger(missions);
    mission = 1;
    test::put(menu::addresses::missionFlag, &mission);
    missions.setState(replayed, -1);
    test::frames(untilLeft);
    CHECK_EQUAL(missions.flags(replayed), FakeMissions::open);
    mission = 0;
    test::frames(untilLeft);
    CHECK_EQUAL(missions.flags(replayed), doneFlags);
}

TEST(aReplayThatNeverRanIsKept) {
    start();
    FakeMissions missions;
    useReplayNatives(missions);
    const uint32_t mission = missions.add("Stranger", FakeMissions::story, doneFlags);
    openMission("Stranger");
    CHECK(test::choose("Offer it again"));
    test::press(buttons::cross);
    missions.setState(mission, 0);
    test::frames(untilLeft * 2);
    CHECK(missions.isOffered(mission));
    CHECK_EQUAL(missions.flags(mission), FakeMissions::open);
}

TEST(aLoadedSaveIsNotMarkedAsDone) {
    start();
    FakeMissions missions;
    const uint32_t mission = replayStranger(missions);
    test::press(test::openCombo);
    missions.setState(mission, 0);
    loadASave();
    test::frames(untilLeft);
    CHECK_EQUAL(missions.flags(mission), FakeMissions::open); /* the player decides about it */
    CHECK(missions.isOffered(mission));
}

TEST(aMissionTheGameDoesNotTakeBackStaysPending) {
    start();
    FakeMissions missions;
    useReplayNatives(missions);
    const uint32_t mission = missions.add("Stranger", FakeMissions::story, doneFlags);
    openMission("Stranger");
    CHECK(test::choose("Offer it again"));
    test::press(buttons::cross);
    test::put(menu::natives::missionFlagSet, +[](NativeContext * /*context*/) {});
    backToMissions();
    CHECK(test::choose("Put it back as it was"));
    test::press(buttons::cross);
    CHECK(helpHas("did not accept"));
    useReplayNatives(missions);
    test::frames(200); /* so that it asks again */
    CHECK(test::choose("Put it back as it was"));
    test::press(buttons::cross);
    CHECK_EQUAL(missions.flags(mission), doneFlags);
    CHECK(!missions.isOffered(mission));
}

TEST(noReplayWhileTheGameSaysAMissionRuns) {
    static uint8_t mission;
    start();
    FakeMissions missions;
    useReplayNatives(missions);
    const uint32_t done = missions.add("Stranger", FakeMissions::story, doneFlags);
    mission = 1;
    test::put(menu::addresses::missionFlag, &mission);
    openMission("Stranger");
    CHECK(test::choose("Offer it again"));
    test::press(buttons::cross);
    CHECK(helpHas("Finish the current mission"));
    CHECK(!missions.isOffered(done));
    CHECK_EQUAL(missions.flags(done), doneFlags);
}

TEST(tellsWhoCanStartAMissionAndWhen) {
    start();
    FakeMissions missions;
    useReplayNatives(missions);
    missions.add("Plain", FakeMissions::story, doneFlags);
    missions.add("Stranger", FakeMissions::story, doneFlags);
    missions.need(7, 17, {FakeMissions::lucia});
    openMission("Stranger");
    CHECK(test::shows("with Lucia, from 7 to 17 o'clock"));
    CHECK(test::choose("Offer it again"));
    test::press(buttons::cross);
    CHECK(helpHas("It needs: Lucia, from 7 to 17 o'clock."));
    test::press(buttons::circle);
    CHECK(test::choose("Plain"));
    CHECK(test::shows("nothing known"));
    backToMissions();
    CHECK(test::shows("not now. Needs: Lucia"));
    CHECK_EQUAL(missions.locks(), 0);
}

TEST(twoCharactersAreNoLimit) {
    start();
    FakeMissions missions;
    missions.add("Stranger", FakeMissions::story, doneFlags);
    missions.need(17, 10, {FakeMissions::jason, FakeMissions::lucia});
    openMission("Stranger");
    CHECK(test::shows("from 17 to 10 o'clock"));
    CHECK(!test::shows("Lucia"));
}

TEST(undoneMissionCanBePutBackAfterARestart) {
    start();
    FakeMissions missions;
    const uint32_t mission = missions.add("Stranger", FakeMissions::story, FakeMissions::open);
    missions.offer(mission, true);
    CHECK_EQUAL(mission, 1U);
    test::start("mission_replay=000001000001\n"); /* this one, and that it was undone */
    missions.offer(mission, true);                /* puts the lists into the new game */
    test::putRest(needs<Player::teleportNeeds>);
    useReplayNatives(missions);
    test::openMenu();
    CHECK(test::choose("Missions"));
    CHECK(test::choose("Put it back as it was"));
    CHECK_EQUAL(missions.flags(mission), FakeMissions::open);
    test::press(buttons::cross);
    CHECK_EQUAL(missions.flags(mission), doneFlags);
    CHECK(!missions.isOffered(mission));
}

TEST(doesNotReplayWhatIsNotReady) {
    start();
    FakeMissions missions;
    useReplayNatives(missions);
    const uint32_t open = missions.add("Open", FakeMissions::story, FakeMissions::open);
    const uint32_t held = missions.add("Held", FakeMissions::story, doneFlags | FakeMissions::heldBack);
    const uint32_t done = missions.add("Finished", FakeMissions::story, doneFlags);
    const uint32_t running = missions.add("Now", FakeMissions::story, FakeMissions::open);
    missions.setState(running, 1);
    openMission("Open");
    const auto tryIt = [] {
        CHECK(test::choose("Offer it again"));
        test::press(buttons::cross);
        test::press(buttons::circle);
    };
    tryIt();
    CHECK(helpHas("Only a mission that is done"));
    CHECK(test::choose("Held"));
    tryIt();
    CHECK(helpHas("holds this mission back"));
    CHECK(test::choose("Finished"));
    tryIt();
    CHECK(helpHas("Finish the current mission"));
    CHECK(!missions.isOffered(open) && !missions.isOffered(held) && !missions.isOffered(done));
}

TEST(whatNobodyPlayedIsNotCalledDone) {
    start();
    FakeMissions missions;
    constexpr uint32_t golf = 0x13b484f0;
    missions.add("Never", golf, FakeMissions::done); /* as in a real save */
    missions.add("Once", golf, FakeMissions::done | FakeMissions::open | 0x40);
    openGroup("Activities");
    CHECK(test::shows("Done (1)"));
    CHECK(test::shows("Not known (1)"));
}

TEST(aStoryMissionIsNotOfferedAgain) {
    start();
    FakeMissions missions;
    useReplayNatives(missions);
    const uint32_t mission = missions.add("Prologue", FakeMissions::story, doneFlags);
    missions.addToStory(1, mission, 1001);
    openGroup("Story");
    CHECK(test::choose("Prologue"));
    static_cast<void>(test::choose("Offer it again"));
    test::press(buttons::cross);
    CHECK(test::shows("may break your story"));
    CHECK(!missions.isOffered(mission));
    CHECK_EQUAL(missions.flags(mission), doneFlags);
}

TEST(anotherMissionAsksAgain) {
    start();
    FakeMissions missions;
    useReplayNatives(missions);
    const uint32_t first = missions.add("First", FakeMissions::story, doneFlags);
    const uint32_t second = missions.add("Second", FakeMissions::story, doneFlags);
    openMission("First");
    CHECK(test::choose("Offer it again"));
    test::press(buttons::circle);
    CHECK(test::choose("Second"));
    CHECK(test::choose("Offer it again"));
    CHECK(!missions.isOffered(first) && !missions.isOffered(second));
    test::press(buttons::cross);
    CHECK(missions.isOffered(second));
}

TEST(anotherSaveIsNotChangedByAReplay) {
    static int32_t switches;
    start();
    FakeMissions missions;
    useReplayNatives(missions);
    const uint32_t mission = missions.add("Stranger", FakeMissions::story, doneFlags);
    openMission("Stranger");
    CHECK(test::choose("Offer it again"));
    test::press(buttons::cross);
    missions.setState(mission, 1);
    test::frames(60); /* it runs, and then a save is loaded in which it is done and offered */
    test::press(test::openCombo);
    missions.setState(mission, 0);
    missions.flags(mission) = doneFlags;
    switches = 0;
    test::put(menu::natives::missionScriptSwitch, +[](NativeContext * /*context*/) { switches++; });
    loadASave();
    test::frames(60);
    CHECK_EQUAL(switches, 0);
    CHECK_EQUAL(missions.flags(mission), doneFlags);
    CHECK(missions.isOffered(mission));
    test::openMenu();
    CHECK(test::shows("none")); /* the page is still open below, or this opens it */
}

TEST(aLoadEndsTheWayToTheStart) {
    start();
    FakeCar::use({}, {});
    FakeMissions missions;
    missions.add("Stranger", FakeMissions::story, 0, somewhere);
    openGroup("Contacts and strangers");
    CHECK(test::choose("Stranger"));
    CHECK(test::choose("Go to its start")); /* still in the car */
    test::frames(5);
    loadASave();
    test::put(natives::pedVehicle, +[](NativeContext *context) { context->result[0].u = 0; });
    test::frames(teleportFrames);
    CHECK_EQUAL(Place::count, 0);
}

namespace {

/* Two story missions in the list and a shop; the first one is what is replayed. */
struct FakeStory {
    FakeMissions missions;
    uint32_t mission;
    uint32_t other;
    uint32_t shop;

    FakeStory() {
        useReplayNatives(missions);
        mission = missions.add("Heist", FakeMissions::story, doneFlags | FakeMissions::seen);
        missions.addToStory(1, mission, 1001);
        other = missions.add("Later", FakeMissions::story, FakeMissions::open);
        missions.addToStory(2, other, 1002);
        shop = missions.add("Shop", 0xa1d2e2d, FakeMissions::open);
    }

    void turnOn() {
        test::openMenu();
        CHECK(test::choose("Missions"));
        CHECK(test::choose("Story missions too (experimental)"));
        CHECK(test::choose("Story"));
        CHECK(test::choose("Heist"));
    }

    void offer() {
        turnOn();
        CHECK(test::choose("Offer it again"));
        test::press(buttons::cross);
    }

    void play() {
        missions.setState(mission, 1);
        test::frames(60);
    }

    void finish() {
        missions.flags(mission) |= FakeMissions::done;
        missions.offer(mission, false);
        missions.setState(mission, -1);
        test::frames(60);
    }

    [[nodiscard]] bool isUntouched() {
        return !missions.isOffered(mission) && missions.flags(mission) == (doneFlags | FakeMissions::seen);
    }
};

constexpr int32_t untilCompared = 30 * 10;

/* What the menu says about the last replay. */
bool rowShows(const char *text) {
    if (!isMenuOpen()) {
        test::openMenu(); /* where it was left */
    }
    for (int32_t i = 0; i < 6; i++) {
        test::press(buttons::circle);
    }
    test::openMenu();
    CHECK(test::choose("Missions"));
    CHECK(test::select("Changed by a story replay"));
    return test::shows(text);
}

} // namespace

TEST(aStoryReplayAsksTwiceAndIsCompared) {
    start();
    FakeStory story;
    story.turnOn();
    CHECK(test::choose("Offer it again"));
    CHECK(helpHas("manual save"));
    CHECK(story.isUntouched());
    test::press(buttons::cross);
    CHECK(story.missions.isOffered(story.mission));
    CHECK_EQUAL(story.missions.flags(story.mission), FakeMissions::open | FakeMissions::seen);
    story.play();
    story.finish();
    test::frames(untilCompared);
    CHECK(helpHas("no other mission changed."));
    CHECK(helpHas("load the manual save"));
    CHECK_EQUAL(story.missions.locks(), 0);
}

TEST(aStoryReplayTellsWhatElseChanged) {
    start();
    FakeStory story;
    story.offer();
    story.play();
    story.missions.flags(story.other) |= FakeMissions::done;
    story.missions.flags(story.shop) = FakeMissions::seen;
    story.finish();
    test::frames(untilCompared);
    CHECK(helpHas("1 other mission changed (Later), 1 place opened or closed"));
    CHECK_EQUAL(story.missions.flags(story.other), doneFlags); /* only told */
    CHECK_EQUAL(story.missions.flags(story.shop), FakeMissions::seen);
}

TEST(theStorySwitchIsNotKept) {
    start();
    FakeStory story;
    story.turnOn();
    test::press(buttons::circle);
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
    CHECK(test::choose("Missions"));
    CHECK(test::choose("Story"));
    CHECK(test::choose("Heist"));
    static_cast<void>(test::choose("Offer it again"));
    test::press(buttons::cross);
    CHECK(story.isUntouched());
}

TEST(theStoryStartsSomeMissionsByItself) {
    CHECK(!isStartedByPlayer(0x62131f35)); /* Prologue */
    CHECK(!isStartedByPlayer(0x44457a80)); /* Welcome to Vice City */
    CHECK(!isStartedByPlayer(0xcc9c15c2)); /* Behind on Payments */
    CHECK(isStartedByPlayer(0x5cb7db5c));  /* Gear Up */
}

TEST(aStoryMissionWithAnUnknownMarkIsLeftAlone) {
    start();
    FakeStory story;
    story.missions.flags(story.mission) |= 0x400;
    const uint32_t before = story.missions.flags(story.mission);
    story.offer();
    CHECK(helpHas("not known"));
    CHECK(!story.missions.isOffered(story.mission));
    CHECK_EQUAL(story.missions.flags(story.mission), before);
}

TEST(aRefusedStoryStepUndoesAll) {
    start();
    FakeStory story;
    test::put(menu::natives::missionFlagClear, +[](NativeContext * /*context*/) {});
    story.offer();
    CHECK(helpHas("All is as it was"));
    CHECK(story.isUntouched());
}

TEST(aStepThatChangesMoreIsUndone) {
    static uint32_t other;
    static FakeMissions *lists;
    start();
    FakeStory story;
    other = story.other;
    lists = &story.missions;
    test::put(
        menu::natives::missionScriptSwitch, +[](NativeContext *context) {
            lists->offer(static_cast<uint32_t>(context->args[0].u), context->args[2].u != 0);
            if (context->args[2].u != 0) {
                lists->flags(other) = 0;
            }
        });
    story.offer();
    CHECK(helpHas("not all is as it was"));
    CHECK(story.isUntouched());
}

TEST(aStoryReplayThatIsLeftIsPutBack) {
    start();
    FakeStory story;
    story.offer();
    story.play();
    story.missions.setState(story.mission, 0);
    test::frames(untilLeft);
    CHECK(story.isUntouched());
}

TEST(aLoadedSaveIsNotChangedByAStoryReplay) {
    start();
    FakeStory story;
    story.offer();
    story.play();
    test::press(test::openCombo);
    story.missions.setState(story.mission, -1);
    loadASave();
    story.play(); /* an old save, in which it is played for the first time */
    story.missions.setState(story.mission, 0);
    test::frames(untilLeft);
    CHECK_EQUAL(story.missions.flags(story.mission), FakeMissions::open | FakeMissions::seen);
    test::openMenu();
    backToMissions(); /* the page of the mission is still open */
    CHECK(test::shows("A save was loaded"));
    CHECK(test::choose("Forget it"));
    test::press(buttons::cross);
    CHECK(test::shows("none"));
    CHECK_EQUAL(story.missions.flags(story.mission), FakeMissions::open | FakeMissions::seen);
}

namespace {

/* The page with the missions, from wherever the menu is. */
void openMissions() {
    if (!isMenuOpen()) {
        test::openMenu();
    }
    for (int32_t i = 0; i < 6; i++) {
        test::press(buttons::circle);
    }
    test::openMenu();
    CHECK(test::choose("Missions"));
    test::frames(40); /* it reads what the game offers */
}

/* In the middle of a story mission that is replayed: tells the game this, which then shows a loading screen. */
void orderAndLoad(FakeStory &story, FakePauseMenu &pauseMenu, const char *label) {
    pauseMenu.offer(true, true, true, true);
    story.play();
    openMissions();
    CHECK(test::choose(label));
    CHECK(helpHas("Press again"));
    test::press(buttons::cross);
    CHECK_EQUAL(FakePauseMenu::sent.size(), 1U);
    test::frames(30); /* it takes a moment to begin */
    story.missions.setState(story.mission, -1);
    pauseMenu.withdraw();
    test::frames(30);
    loadASave();
}

} // namespace

TEST(aRestartDoesNotDisturbAStoryReplay) {
    for (const char *label : {"Restart from checkpoint", "Restart mission", "Skip this section"}) {
        start();
        FakeStory story;
        FakePauseMenu pauseMenu;
        story.offer();
        orderAndLoad(story, pauseMenu, label);
        story.play(); /* the same mission, from its checkpoint */
        story.missions.setState(story.mission, 0);
        test::frames(untilLeft);
        CHECK(story.isUntouched()); /* known as the same save, so it is put back when it is left */
    }
}

TEST(aRestartedStoryReplayIsStillCompared) {
    start();
    FakeStory story;
    FakePauseMenu pauseMenu;
    story.offer();
    orderAndLoad(story, pauseMenu, "Restart mission");
    story.play();
    story.finish();
    test::frames(untilCompared);
    CHECK(helpHas("no other mission changed."));
}

/* The mission does not run after it, so it may be another save. */
TEST(aSaveLoadedAfterARestartIsNotChanged) {
    start();
    FakeStory story;
    FakePauseMenu pauseMenu;
    story.offer();
    orderAndLoad(story, pauseMenu, "Restart mission");
    test::frames(30 * 15);
    story.play();
    story.missions.setState(story.mission, 0);
    test::frames(untilLeft);
    CHECK_EQUAL(story.missions.flags(story.mission), FakeMissions::open | FakeMissions::seen);
}

/* The mission is left, but whether it is the same save is not known. */
TEST(aQuitWithALoadingScreenLeavesAStoryReplayPending) {
    start();
    FakeStory story;
    FakePauseMenu pauseMenu;
    story.offer();
    orderAndLoad(story, pauseMenu, "Quit mission");
    test::frames(untilLeft);
    CHECK_EQUAL(story.missions.flags(story.mission), FakeMissions::open | FakeMissions::seen);
    CHECK(story.missions.isOffered(story.mission));
}

namespace {

/* What tells one save from another: its clock and its money. */
struct FakeSave {
    alignas(16) uint8_t scripts[0x1000] = {};
    uintptr_t scriptStart = reinterpret_cast<uintptr_t>(scripts);
    uint64_t scriptSize = sizeof scripts;
    static inline int64_t money;
    static inline uint8_t component[0x20];
    static inline uint8_t inventory[0x100];

    FakeSave() {
        constexpr uint32_t jason = textKeyOf("player_jason");
        uint8_t *const object = scripts + 0x100;
        const uintptr_t holder = scriptStart + 0x400;
        const uintptr_t all = reinterpret_cast<uintptr_t>(inventory);
        const uint32_t person = 0x25350e5c;
        std::memcpy(object + 0x0c, &jason, sizeof jason);
        std::memcpy(object + 0x14, &person, sizeof person);
        std::memcpy(object + 0x50, &holder, sizeof holder);
        std::memcpy(scripts + 0x408, &jason, sizeof jason);
        std::memcpy(component + 0x18, &all, sizeof all);
        money = 1234;
        setClock(1'566'000'000);
        test::put(menu::addresses::scriptMemory, &scriptStart);
        test::put(menu::addresses::scriptMemorySize, &scriptSize);
        test::put(
            addresses::inventoryOf, +[](uint32_t /*number*/) { return reinterpret_cast<uintptr_t>(component); });
        test::put(
            addresses::inventoryBalance,
            +[](const void * /*all*/, uint32_t /*kind*/, uint32_t /*balance*/) { return money; });
        test::putRest(needs<Player::moneyNeeds>);
    }

    int32_t clock = 0;
    void setClock(int32_t seconds) {
        clock = seconds;
        std::memcpy(scripts + 0x160, &clock, sizeof clock);
    }

    /* The clock of the game runs 30 times as fast. */
    void run(int32_t seconds) {
        for (int32_t i = 0; i < seconds; i++) {
            setClock(clock + 30);
            test::frames(30);
        }
    }
};

/* A story mission is replayed, and then comes a loading screen, after which it does not run. */
void replayUntilALoad(FakeStory &story, FakeSave &save) {
    story.offer();
    save.run(3);
    story.play();
    save.run(5);
    test::press(test::openCombo);
    story.missions.setState(story.mission, -1);
}

constexpr int32_t longEnough = 60; /* seconds */

} // namespace

TEST(aQuitInTheSameSavePutsAStoryReplayBack) {
    start();
    FakeStory story;
    FakeSave save;
    replayUntilALoad(story, save);
    loadASave();
    save.run(longEnough);
    CHECK(story.isUntouched());
    CHECK(helpHas("counts as done again") || helpHas("no other mission changed"));
}

TEST(aQuitCanTakeTheClockAndTheMoneyBackToTheStart) {
    start();
    FakeStory story;
    FakeSave save;
    story.offer();
    save.run(3);
    const int32_t atStart = save.clock;
    story.play();
    FakeSave::money += 500; /* loot */
    save.run(20);
    test::press(test::openCombo);
    story.missions.setState(story.mission, -1);
    save.setClock(atStart);
    FakeSave::money -= 500;
    loadASave();
    save.run(longEnough);
    CHECK(story.isUntouched());
}

/* Each of these is another save, or may be one. It is told once and nothing is marked. */
TEST(aSaveThatIsNotTheSameIsNotMarked) {
    for (int32_t i = 0; i < 5; i++) {
        start();
        FakeStory story;
        FakeSave save;
        replayUntilALoad(story, save);
        switch (i) {
        case 0:
            save.setClock(save.clock - 3600); /* before it was offered */
            break;
        case 1:
            save.setClock(save.clock + 7200);
            break;
        case 2:
            FakeSave::money += 1;
            break;
        case 3:
            story.missions.flags(story.other) = 0;
            break;
        default:
            test::remove(menu::addresses::scriptMemory);
            break;
        }
        loadASave();
        save.run(longEnough);
        CHECK_EQUAL(story.missions.flags(story.mission), FakeMissions::open | FakeMissions::seen);
        CHECK(helpHas("go to Missions, \"Put it back as it was\""));
        test::game.help.clear();
        loadASave();
        save.run(longEnough);
        CHECK_EQUAL(test::game.help, "");
        CHECK_EQUAL(story.missions.flags(story.mission), FakeMissions::open | FakeMissions::seen);
    }
}

/* What is left of the old world says nothing about the new one. */
TEST(aClockThatStandsStillProvesNothing) {
    start();
    FakeStory story;
    FakeSave save;
    replayUntilALoad(story, save);
    loadASave();
    test::frames(30 * longEnough);
    CHECK_EQUAL(story.missions.flags(story.mission), FakeMissions::open | FakeMissions::seen);
}

/* The player died on the way to its start. */
TEST(aReplayThatHasNotStartedGoesOnAfterALoadingScreen) {
    start();
    FakeStory story;
    FakeSave save;
    story.offer();
    save.run(5);
    test::press(test::openCombo);
    loadASave();
    save.run(longEnough);
    CHECK(story.missions.isOffered(story.mission));
    story.play();
    story.finish();
    test::frames(untilCompared);
    CHECK(helpHas("no other mission changed."));
}

TEST(aQuitWithoutALoadingScreenPutsAReplayBack) {
    start();
    FakeStory story;
    FakePauseMenu pauseMenu;
    story.offer();
    pauseMenu.offer(true, true, true, true);
    story.play();
    openMissions();
    CHECK(test::choose("Quit mission"));
    test::press(buttons::cross);
    CHECK_EQUAL(FakePauseMenu::sent.size(), 1U);
    pauseMenu.withdraw();
    story.missions.setState(story.mission, 0);
    test::frames(untilLeft);
    CHECK(story.isUntouched());
}

TEST(aSaveWithoutTheMissionEndsAStoryReplay) {
    start();
    FakeStory story;
    story.offer();
    test::press(test::openCombo);
    story.missions.flags(story.mission) = 0;
    story.missions.offer(story.mission, false);
    loadASave();
    test::frames(30 * 8);
    CHECK(helpHas("replay is forgotten"));
    CHECK_EQUAL(story.missions.flags(story.mission), 0U);
}

TEST(theManualSaveEndsAStoryReplay) {
    start();
    FakeStory story;
    story.offer();
    story.play();
    test::press(test::openCombo);
    story.missions.setState(story.mission, -1);
    story.missions.offer(story.mission, false);
    story.missions.flags(story.mission) = doneFlags | FakeMissions::seen;
    loadASave();
    test::frames(60);
    CHECK(story.isUntouched());
    CHECK_EQUAL(test::game.help.find("After the replay"), std::string::npos);
}

namespace {

/* The line of a setting in the file, with its end. */
std::string savedLine(const std::string &file, const char *key) {
    const size_t at = file.find(std::string(key) + "=");
    return at == std::string::npos ? "" : file.substr(at, file.find('\n', at) - at + 1);
}

} // namespace

TEST(aStoryReplaySurvivesANewStartOfTheMenu) {
    start();
    FakeStory story;
    story.offer();
    test::press(test::openCombo); /* saves */
    test::frames(5);
    const std::string file = test::game.saved;
    const std::string kept = savedLine(file, "mission_replay") + savedLine(file, "mission_replay_story");
    CHECK(kept.find("mission_replay_story") != std::string::npos);
    test::start(kept.c_str());
    story.missions.offer(story.mission, true); /* puts the lists into the new game */
    useReplayNatives(story.missions);
    story.play();
    story.missions.flags(story.other) |= FakeMissions::done;
    story.finish();
    test::frames(untilCompared);
    /* A save may have been loaded in between, so it says nothing about the story. */
    CHECK_EQUAL(test::game.help.find("After the replay"), std::string::npos);
    CHECK(rowShows("not compared, as a save was loaded"));
}

TEST(aSaveThatWasLoadedIsNotCompared) {
    start();
    FakeStory story;
    story.offer();
    story.play();
    test::press(test::openCombo);
    /* The normal save: the mission is done in it, and a place is not open yet. */
    story.missions.setState(story.mission, -1);
    story.missions.offer(story.mission, false);
    story.missions.flags(story.mission) = doneFlags | FakeMissions::seen;
    story.missions.flags(story.shop) = 0;
    loadASave();
    test::frames(untilCompared * 2);
    CHECK(rowShows("not compared, as a save was loaded"));
    CHECK(!rowShows("opened or closed"));
}

TEST(aResultIsOnlyHistoryOnceASaveIsLoaded) {
    start();
    FakeStory story;
    story.offer();
    story.play();
    story.missions.flags(story.shop) = 0;
    story.finish();
    test::frames(untilCompared);
    CHECK(!rowShows("before the last load"));
    CHECK(rowShows("1 place opened or closed"));
    loadASave();
    test::frames(60);
    CHECK(rowShows("before the last load: no other mission changed, 1 place opened or closed"));
}

TEST(aPlaceThatOpensByItselfDoesNotCount) {
    start();
    FakeStory story;
    story.offer();
    story.missions.flags(story.shop) = 0; /* it closes at night, before the mission starts */
    test::frames(30 * 6);
    story.missions.flags(story.shop) = FakeMissions::open;
    test::frames(30 * 6);
    story.play();
    story.missions.flags(story.shop) = 0;
    story.finish();
    test::frames(untilCompared);
    CHECK(helpHas("no other mission changed."));
}

TEST(withoutTheAddressesNothingIsRead) {
    start();
    test::remove(menu::addresses::missionRecords);
    test::remove(menu::natives::missionScriptSwitch);
    test::openMenu();
    CHECK(test::choose("Missions"));
    static_cast<void>(test::choose("Story")); /* a grey row */
    CHECK(test::shows("Activities"));
    test::frames(60);
}
