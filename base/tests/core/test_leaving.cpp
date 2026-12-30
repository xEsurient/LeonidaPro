#include "check.hpp"
#include "fake_gfx.hpp"
#include "fake_natives.hpp"
#include "game.hpp"
#include "menu.hpp"
#include "recorded.hpp"

#include "core/leaving.hpp"
#include "core/render.hpp"
#include "ol/ol.hpp"
#include "ol/visit.hpp"

using namespace ol;

namespace {

using Stage = LeaveBox::Stage;

constexpr int32_t enough = 200; /* frames to leave in */

int32_t stops;
int32_t leftHud;
bool wasOpenAtStop;

/* Something of the menu that the game can lead to, and a place in the game. */
uint64_t own[4];
alignas(8) uintptr_t inGame[80];

LeaveBox &box() {
    return test::game.host.shared->leave;
}

uintptr_t ownAddress() {
    return reinterpret_cast<uintptr_t>(&own[1]);
}

uintptr_t gameAddress(int32_t index = 0) {
    return reinterpret_cast<uintptr_t>(&inGame[index]);
}

void start(const char *settings = nullptr) {
    stops = 0;
    leftHud = 0;
    test::onTurnOff = [] {
        stops++;
        wasOpenAtStop = isMenuOpen();
    };
    test::onLeaveHud = [] { leftHud++; };
    test::start(settings);
    box().region = reinterpret_cast<uintptr_t>(own);
    box().size = sizeof own;
    for (uintptr_t &word : inGame) {
        word = 0x5555;
    }
    test::frames(2);
}

void leave() {
    box().isAsked = 1;
    test::frames(enough);
}

/* What the menu put on the movie's root. */
size_t objectsInHud() {
    return fakeGfx.objects[0].children.size();
}

} // namespace

TEST(staysUntilItIsAskedToLeave) {
    start();
    test::frames(enough);
    CHECK(box().stage == Stage::Here);
    CHECK_EQUAL(stops, 0);
    CHECK(objectsInHud() > 0);
}

TEST(theFeaturesStopFirst) {
    static int32_t stopped;
    stopped = 0;
    test::plainFeature.stop = [] { stopped++; };
    test::usePlainSwitch(true);
    start();
    box().isAsked = 1;
    test::frame();
    CHECK(box().stage == Stage::Leaving);
    CHECK_EQUAL(stops, 1);
    CHECK_EQUAL(stopped, 1);
    CHECK_EQUAL(leftHud, 0);
    test::plainFeature.stop = nullptr;
    test::usePlainSwitch(false);

    test::frameCalls = 0;
    test::frames(30);
    CHECK_EQUAL(test::frameCalls, 30); /* so that they can undo what they did */
    test::frames(enough);
    CHECK(box().stage == Stage::Gone);
    CHECK_EQUAL(leftHud, 1);
}

TEST(leavesNothingInTheHud) {
    test::useShortcuts(true);
    start();
    test::openMenu();
    test::choose("Pictures");
    CHECK(fakeGfx.keptValues > 0);
    leave();
    CHECK(box().stage == Stage::Gone);
    CHECK_EQUAL(objectsInHud(), 0);
    CHECK_EQUAL(fakeGfx.keptValues, 0);
    CHECK_EQUAL(test::game.blurRequests, 0);
    CHECK_EQUAL(fake::textureReleases, fake::textureRequests);
    test::useShortcuts(false);
}

TEST(thePreciseDesignLeavesNothingInTheHudEither) {
    start();
    config.theme.design = static_cast<int32_t>(MenuDesign::Precise);
    test::openMenu();
    test::choose("Pictures");
    test::frames(3);
    CHECK(test::shows("Nothing is on"));
    leave();
    CHECK(box().stage == Stage::Gone);
    CHECK_EQUAL(objectsInHud(), 0);
    CHECK_EQUAL(fakeGfx.keptValues, 0);
    CHECK_EQUAL(fake::textureReleases, fake::textureRequests);
}

/* The engine leads to the values of the menu from its own memory. */
void useMemoryOfHud() {
    const auto [first, end] = linkedPlaces();
    CHECK(first != 0);
    box().region = first;
    box().size = end - first;
}

TEST(theListOfTheMovieDoesNotLeadToTheMenuAnyMore) {
    start();
    useMemoryOfHud();
    leave();
    CHECK(box().stage == Stage::Gone);
    CHECK_EQUAL(fakeGfx.keptValues, 0);
    CHECK_EQUAL(box().pointersLeft, 0U);
}

TEST(anEarlierMovieIsLookedAtToo) {
    for (const bool isKept : {false, true}) {
        FakeMovie next(FakeMovie::hudPath, 12);
        start();
        fakeGfx.isOldMovieKept = isKept;
        useMemoryOfHud();
        test::game.hud->replaceWith(&next);
        test::frames(2 * FakeMovie::readyRenders);
        CHECK(isRenderReady());
        leave();
        CHECK(box().stage == Stage::Gone);
        CHECK_EQUAL(box().pointersLeft > 0, isKept); /* its list still leads to the menu */
    }
}

TEST(theMenuClosesAndSavesBeforeItStops) {
    test::usePlainSwitch(true);
    start("plain=1");
    test::openMenu();
    test::choose("Inner");
    test::select("Flag");
    test::press(buttons::cross);
    CHECK(test::plainSwitch);
    CHECK(isMenuOpen());
    leave();
    CHECK(!wasOpenAtStop);
    CHECK(!test::plainSwitch);
    CHECK_EQUAL(test::game.saves, 1);
    CHECK(test::game.saved.find("plain=1") != std::string::npos); /* on again in the next build */
    CHECK(test::game.saved.find("flag=0") != std::string::npos);
    test::usePlainSwitch(false);
}

TEST(aMenuThatLeftDoesNothing) {
    start();
    leave();
    test::frameCalls = 0;
    test::backgroundCalls = 0;
    fakeGfx.draws = 0;
    const int32_t saves = test::game.saves;
    test::game.rightStick = {.x = 100, .y = -50};
    CHECK_EQUAL(test::frame(test::openCombo), 0U);
    CHECK_EQUAL(test::game.seenStick.x, 100);
    CHECK_EQUAL(test::game.seenStick.y, -50);
    test::frames(enough);
    CHECK_EQUAL(test::frameCalls, 0);
    CHECK_EQUAL(test::backgroundCalls, 0);
    CHECK_EQUAL(fakeGfx.draws, 0);
    CHECK_EQUAL(test::game.saves, saves);
    CHECK(!isMenuOpen());
}

TEST(theMenuCannotOpenWhileItLeaves) {
    start();
    box().isAsked = 1;
    test::frame();
    test::press(test::openCombo);
    CHECK(!isMenuOpen());
}

TEST(staysWhenItIsNotTheTimeToLeave) {
    start();
    test::game.loading = 1;
    leave();
    CHECK(box().stage == Stage::Here);
    CHECK_EQUAL(stops, 0);

    box().isAsked = 0; /* the loader gave up */
    test::game.loading = 0;
    test::frames(enough);
    CHECK(box().stage == Stage::Here);
    test::openMenu();
    CHECK(isMenuOpen());
}

TEST(waitsForASaveThatIsLoadedMeanwhile) {
    start();
    box().isAsked = 1;
    test::frame();
    test::game.loading = 1;
    test::frames(enough);
    CHECK(box().stage == Stage::Leaving);
    test::game.loading = 0;
    test::frames(2 * enough);
    CHECK(box().stage == Stage::Gone);
}

TEST(leavesWithoutAHudInTheEnd) {
    start();
    box().isAsked = 1;
    test::frame();
    test::game.isHudVisible = false;
    test::frames(enough);
    CHECK(box().stage == Stage::Leaving);
    test::frames(3 * enough);
    CHECK(box().stage == Stage::Gone);
    CHECK_EQUAL(leftHud, 0);
    CHECK(box().pointersLeft > 0); /* so that its memory stays */
}

TEST(waitsForAFeatureThatIsBusy) {
    start();
    test::isFeatureBusy = true;
    box().isAsked = 1;
    test::frames(600);
    CHECK(box().stage == Stage::Leaving);
    CHECK_EQUAL(leftHud, 0);
    test::isFeatureBusy = false;
    test::frames(enough);
    CHECK(box().stage == Stage::Gone);
    CHECK_EQUAL(box().pointersLeft, 0U);
}

TEST(tellsOfAFeatureThatDoesNotEnd) {
    start();
    test::isFeatureBusy = true;
    box().isAsked = 1;
    test::frames(1200);
    CHECK(box().stage == Stage::Gone);
    CHECK(box().pointersLeft > 0);
    test::isFeatureBusy = false;
    start();
    leave();
    CHECK_EQUAL(box().pointersLeft, 0U);
}

/* The features cannot undo anything there. */
TEST(aLoadingScreenIsNotCounted) {
    start();
    test::isFeatureBusy = true;
    box().isAsked = 1;
    test::frame();
    test::game.loading = 1;
    test::frames(2000);
    test::game.loading = 0;
    test::frames(30);
    test::isFeatureBusy = false;
    test::frames(30);
    CHECK(box().stage == Stage::Leaving);
    CHECK_EQUAL(leftHud, 0);
    test::frames(enough);
    CHECK(box().stage == Stage::Gone);
    CHECK_EQUAL(box().pointersLeft, 0U);
}

TEST(aThreadOnAVisitIsCounted) {
    start();
    {
        const Visit visit;
        CHECK_EQUAL(box().inside, 1U);
    }
    CHECK_EQUAL(box().inside, 0U);
}

TEST(theStationGoesBackToTheGame) {
    start();
    Music::replaceStation(7);
    test::game.host.shared->music.wanted.song = 1;
    leave();
    CHECK(Music::state() == Music::State::Stopped);
}

TEST(aModelThatIsStillLoadingIsReleased) {
    using Release = test::Recorded<natives::modelRelease>;
    start();
    test::Recorded<natives::modelRequest>::use();
    test::Recorded<natives::modelLoaded>::use();
    Release::use();
    test::game.clock = 0; /* the time does not run, so it is not given up */
    box().isAsked = 1;
    test::frame();
    static bool isTold;
    isTold = false;
    CHECK(requestPerson({.model = 5}, [](const Person & /*person*/) { isTold = true; }));
    test::frames(enough);
    CHECK_EQUAL(Release::count, 1);
    CHECK(!isTold);
}

TEST(whatNoFeaturePutBackIsPutBack) {
    start();
    memory::write<uintptr_t>(gameAddress(), ownAddress());
    memory::write<uintptr_t>(gameAddress(), ownAddress() + 8);
    CHECK_EQUAL(inGame[0], ownAddress() + 8);
    leave();
    CHECK(box().stage == Stage::Gone);
    CHECK_EQUAL(inGame[0], 0x5555U);
    CHECK_EQUAL(box().pointersLeft, 0U);
}

TEST(whatTheGameChangedSinceIsLeftAlone) {
    start();
    memory::write<uintptr_t>(gameAddress(), ownAddress());
    inGame[0] = 0x7777;
    leave();
    CHECK_EQUAL(inGame[0], 0x7777U);
    CHECK_EQUAL(box().pointersLeft, 0U);
}

/* Then its memory must not go. */
TEST(tellsOfWhatItCannotPutBack) {
    start();
    inGame[0] = 0;
    memory::write<uintptr_t>(gameAddress(), ownAddress());
    leave();
    CHECK(box().stage == Stage::Gone);
    CHECK_EQUAL(inGame[0], ownAddress());
    CHECK_EQUAL(box().pointersLeft, 1U);
}

TEST(manyPlacesOneAfterTheOtherAreFine) {
    start();
    for (int32_t i = 0; i < 80; i++) {
        memory::write<uintptr_t>(gameAddress(i), ownAddress());
        memory::write<uintptr_t>(gameAddress(i), 0x5555);
    }
    leave();
    CHECK_EQUAL(box().pointersLeft, 0U);
}

TEST(tooManyPlacesAreToldOf) {
    start();
    for (int32_t i = 0; i < 80; i++) {
        memory::write<uintptr_t>(gameAddress(i), ownAddress());
    }
    leave();
    CHECK(box().stage == Stage::Gone);
    CHECK(box().pointersLeft > 0);
}

TEST(theCoreCanStartAgainAfterItLeft) {
    start();
    leave();
    CHECK(box().stage == Stage::Gone);
    start();
    test::openMenu();
    CHECK(isMenuOpen());
    test::onTurnOff = nullptr;
    test::onLeaveHud = nullptr;
}
