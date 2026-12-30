#include "check.hpp"
#include "game.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

#include <string>

/* The full-screen effects of Display and sound. */

using namespace ol;

namespace {

using Show = test::Recorded<menu::natives::screenEffect>;
using Clear = test::Recorded<menu::natives::screenEffectClear>;
using Strength = test::Recorded<menu::natives::screenEffectStrength>;

uint8_t mission;

void openEffects(const char *settings = "") {
    test::start(settings);
    mission = 0;
    test::put(menu::addresses::missionFlag, &mission);
    Show::use();
    Clear::use();
    Strength::use();
    test::openMenu();
    CHECK(test::choose("Display"));
    CHECK(test::choose("Screen effects"));
}

void chooseParty() {
    CHECK(test::choose("Missions and games"));
    CHECK(test::choose("PartyMode 01"));
    test::press(buttons::circle);
    test::frame();
}

} // namespace

TEST(showsAnEffectAndTakesItAway) {
    openEffects();
    test::frames(5);
    CHECK_EQUAL(Clear::count, 0); /* it may be the game's own */
    chooseParty();
    CHECK_EQUAL(Show::count, 1);
    CHECK_EQUAL(Show::args[0].u, textKeyOf("PartyMode_01"));
    CHECK_EQUAL(Strength::args[0].f, 1.0F);
    CHECK(test::shows("PartyMode 01"));
    test::frames(100);
    CHECK_EQUAL(Show::count, 1);
    CHECK(test::select("Strength"));
    test::press(buttons::padLeft);
    CHECK(Strength::args[0].f < 0.95F);
    CHECK(test::choose("No screen effect"));
    test::frame();
    CHECK_EQUAL(Clear::count, 1);
    CHECK(!test::shows("PartyMode 01"));
}

TEST(theEffectMakesWayForAMission) {
    openEffects();
    chooseParty();
    mission = 1;
    test::frames(5);
    CHECK_EQUAL(Clear::count, 1);
    CHECK_EQUAL(Show::count, 1);
    mission = 0;
    test::frames(5);
    CHECK_EQUAL(Show::count, 2);
    CHECK(test::choose("No screen effect")); /* the next test starts without one */
    test::frame();
}

TEST(theEffectComesBackAfterADeath) {
    using Health = test::Recorded<natives::entityHealth>;
    openEffects();
    Health::use();
    Health::result = 200;
    test::frames(3);
    chooseParty();
    CHECK_EQUAL(Show::count, 1);
    Health::result = 0;
    test::frames(3);
    Health::result = 200;
    test::frames(3);
    CHECK_EQUAL(Show::count, 2);
    CHECK(test::choose("No screen effect"));
    test::frame();
}

TEST(leavesOutAnEffectThatTheGameSkips) {
    constexpr size_t flagsField = 0x48;
    alignas(8) static uint8_t change[0x54];
    static struct {
        uint64_t name;
        const void *change;
    } entry;
    static struct {
        const void *entries;
        uint16_t count;
    } table;
    entry = {.name = textKeyOf("PartyMode_01"), .change = change};
    table = {.entries = &entry, .count = 1};
    for (const bool isSkipped : {false, true}) {
        change[flagsField] = isSkipped ? 0x40 : 0;
        openEffects();
        test::put(menu::addresses::pictureChanges, &table);
        CHECK(test::choose("Missions and games"));
        CHECK_EQUAL(test::select("PartyMode 01"), !isSkipped);
        CHECK(test::select("RacePulse"));
    }
}

TEST(aLoadAndTurnEverythingOffEndTheEffect) {
    openEffects();
    chooseParty();
    test::game.loading = 1;
    test::frames(3);
    test::game.loading = 0;
    while (!isInPlay()) {
        test::frame();
    }
    test::frames(3);
    CHECK_EQUAL(Clear::count, 1);
    CHECK_EQUAL(Show::count, 1);

    openEffects();
    chooseParty();
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
    test::frames(3);
    CHECK_EQUAL(Clear::count, 1);
    test::press(test::openCombo);
    CHECK(test::game.saved.find("PartyMode") == std::string::npos);
}

TEST(everyGroupOfEffectsOpens) {
    openEffects();
    for (const char *const group : {"Player", "Photo filters", "Cheats", "Missions and games", "Lenses and boosts",
                                    "Scenes and weather"}) {
        CHECK(test::choose(group));
        const int32_t before = Show::count;
        test::press(buttons::padDown);
        test::press(buttons::cross);
        test::frame();
        CHECK_EQUAL(Show::count, before + 1);
        test::press(buttons::circle);
    }
}

TEST(effectsAreGreyWithoutTheirNatives) {
    openEffects();
    test::remove(menu::natives::screenEffectClear);
    chooseParty();
    CHECK_EQUAL(Show::count, 0);
}
