#include "check.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

/* Wind, puddles, full streets and how good the police are: the natives keep what they were told, so the end counts. */

using namespace ol;

namespace {

using Wind = test::Recorded<menu::natives::windSet>;
using Puddles = test::Recorded<menu::natives::puddlesSet>;
using Dry = test::Recorded<menu::natives::puddlesClear>;
using FillPeople = test::Recorded<menu::natives::peopleFill>;
using FillTraffic = test::Recorded<menu::natives::trafficFill>;
using Police = test::Recorded<menu::natives::policeDifficulty>;

void begin(const char *settings = nullptr) {
    test::start(settings);
    Wind::use();
    Puddles::use();
    Dry::use();
    FillPeople::use();
    FillTraffic::use();
    Police::use();
}

void load() {
    test::game.loading = 1;
    test::frames(5);
    test::game.loading = 0;
    test::frames(40);
}

} // namespace

TEST(theWindAndPuddlesAreTheGamesOwnUntilChosen) {
    begin();
    test::frames(200);
    load();
    test::frames(200);
    CHECK_EQUAL(Wind::count + Puddles::count + Dry::count + Police::count, 0);
}

TEST(theWindBlowsUntilItIsNaturalAgain) {
    begin();
    test::openMenu();
    CHECK(test::choose("World"));
    CHECK(test::select("Wind"));
    test::press(buttons::padRight);
    test::frames(3);
    CHECK_EQUAL(Wind::argument<float>(0), 6.0F);
    const int32_t calls = Wind::count;
    test::frames(200);
    CHECK(Wind::count > calls); /* the game may set its own */
    test::press(buttons::padLeft);
    test::frames(3);
    CHECK_EQUAL(Wind::argument<float>(0), -1.0F);
    const int32_t last = Wind::count;
    test::frames(200);
    CHECK_EQUAL(Wind::count, last);
}

TEST(puddlesStayUntilTheyAreNaturalAgain) {
    begin("world_puddles=4\n");
    test::frames(3);
    CHECK_EQUAL(Puddles::argument<float>(0), 1.0F);
    test::openMenu();
    CHECK(test::choose("Turn everything off"));
    test::frames(3);
    CHECK_EQUAL(Dry::count, 1);
    const int32_t last = Puddles::count;
    test::frames(200);
    CHECK_EQUAL(Puddles::count, last);
    CHECK_EQUAL(Dry::count, 1);
}

TEST(aLoadGetsTheWindAgainAndNoneThatWasTurnedOff) {
    begin("world_wind=5\n");
    test::frames(3);
    const int32_t before = Wind::count;
    load();
    CHECK(Wind::count > before);
    CHECK_EQUAL(Wind::argument<float>(0), 60.0F);
    CHECK_EQUAL(Puddles::count, 0);
}

TEST(startingWithAllOffLeavesWindAndPoliceAlone) {
    begin("start_all_off=1\nworld_wind=5\nworld_puddles=2\nplayer_police=5\n");
    test::frames(200);
    CHECK_EQUAL(Wind::count + Puddles::count + Police::count, 0);
}

TEST(fillsTheStreetsOnce) {
    begin();
    test::openMenu();
    CHECK(test::choose("World"));
    CHECK(test::choose("Fill the streets now"));
    test::frames(100);
    CHECK_EQUAL(FillPeople::count, 1);
    CHECK_EQUAL(FillTraffic::count, 1);
    CHECK_EQUAL(test::game.help, "The streets fill up.");
}

TEST(saysThatThinStreetsDoNotFillUp) {
    begin("people_density=50\n");
    test::openMenu();
    CHECK(test::choose("World"));
    CHECK(test::choose("Fill the streets now"));
    CHECK_EQUAL(test::game.help, "The streets fill up, but Traffic or People is below 100% and keeps them emptier.");
}

TEST(thePoliceGetTheirOwnSkillBack) {
    begin();
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::select("Police difficulty"));
    for (int32_t i = 0; i < 5; i++) {
        test::press(buttons::padRight);
    }
    test::frames(3);
    CHECK_EQUAL(Police::argument<float>(2), 1.0F);
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
    test::frames(3);
    CHECK_EQUAL(Police::argument<float>(2), 0.0F);
    const int32_t last = Police::count;
    test::frames(200);
    CHECK_EQUAL(Police::count, last);
}

TEST(aLoadForgetsWhoThePoliceSkillWasFor) {
    begin("player_police=1\n");
    test::frames(3);
    CHECK_EQUAL(Police::argument<float>(2), 0.01F);
    test::game.loading = 1;
    test::frames(3);
    const int32_t before = Police::count;
    test::frames(100);
    CHECK_EQUAL(Police::count, before); /* the person of the old save is gone */
    test::game.loading = 0;
    test::frames(40);
    CHECK(Police::count > before);
}
