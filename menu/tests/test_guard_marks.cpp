#include "check.hpp"
#include "fake_traffic.hpp"

#include "people/people.hpp"

#include <vector>

/* The bodyguards on the map. */

using namespace ol;

namespace {

constexpr int32_t firstGuard = 1;

Person guards[2];
int32_t health[FakeTraffic::size];
std::vector<uint32_t> marked;  /* the styles, in the order of their marks */
std::vector<uint32_t> removed; /* the numbers */
bool isFull;                   /* the game makes no more of them */
bool isLost;                   /* it does not know the one that is moved */
int32_t tries;
int32_t moves;
Vec3 movedTo;
int32_t kept;
int32_t lockDepth;
int32_t names;

/* The tick calls it too, for the bodyguards of the page, which are none. It does nothing without one of the natives. */
void frames(int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        test::remove(menu::natives::markName);
        test::frame();
        test::put(menu::natives::markName, +[](NativeContext *) { names++; });
        updateGuardMarks(guards);
    }
}

void begin() {
    test::start("people_guards_on_map=1\n");
    FakeTraffic::use();
    marked.clear();
    removed.clear();
    isFull = isLost = false;
    tries = lockDepth = names = moves = kept = 0;
    test::put(addresses::objectNumber, +[](uint32_t *number) { *number = 9; }); /* a script runs */
    test::put(addresses::inventoryLock, &lockDepth);
    test::put(addresses::lockEnter, +[](uintptr_t) { lockDepth++; });
    test::put(addresses::lockLeave, +[](uintptr_t) { lockDepth--; });
    test::put(natives::entityKeep, +[](NativeContext *) { kept++; });
    test::put(
        menu::natives::mapMarkAdd, +[](NativeContext *context) {
            tries++;
            if (!isFull) {
                marked.push_back(static_cast<uint32_t>(context->args[0].u));
                context->result[0].u = 100 + marked.size();
            }
        });
    test::put(
        menu::natives::mapMarkMove, +[](NativeContext *context) {
            moves++;
            std::memcpy(&movedTo, &context->args[1], sizeof movedTo);
            context->result[0].u = !isLost;
        });
    test::put(
        menu::addresses::mapMarkRemove, +[](int32_t kind, uint32_t number) {
            CHECK_EQUAL(kind, 16);
            CHECK_EQUAL(lockDepth, 1);
            removed.push_back(number);
        });
    test::put(
        natives::entityHealth, +[](NativeContext *context) {
            const int32_t slot = FakeTraffic::slotOf(context);
            context->result[0].i = slot == FakeTraffic::player ? 200 : health[slot];
        });
    for (int32_t i = 0; i < 2; i++) {
        guards[i] = FakeTraffic::addPerson(firstGuard + i);
        health[firstGuard + i] = 200;
    }
}

void end() {
    guards[0] = guards[1] = {};
    frames(40);
}

} // namespace

TEST(eachBodyguardGetsOneMark) {
    begin();
    frames(200);
    CHECK_EQUAL(marked.size(), 2U);
    CHECK(moves > 0); /* one at a place has to be moved along */
    CHECK(removed.empty());
    health[firstGuard] = 0; /* dead */
    frames(40);
    CHECK(removed == std::vector<uint32_t>{101});
    guards[1] = {}; /* sent away */
    frames(40);
    CHECK((removed == std::vector<uint32_t>{101, 102}));
    frames(100);
    CHECK_EQUAL(marked.size(), 2U);
    CHECK_EQUAL(removed.size(), 2U);
    end();
}

TEST(theSwitchTakesTheMarksAway) {
    begin();
    frames(40);
    showsGuards = false;
    frames(40);
    CHECK_EQUAL(removed.size(), 2U);
    showsGuards = true;
    frames(40);
    CHECK_EQUAL(marked.size(), 4U);
    end();
}

TEST(aFullMapIsNotAskedForever) {
    begin();
    isFull = true;
    frames(400);
    CHECK_EQUAL(tries, 6); /* each way once for both */
    end();
    CHECK(removed.empty());
}

TEST(aMarkAtAPlaceMovesAlong) {
    begin();
    guards[1] = {};
    frames(120);
    CHECK_EQUAL(marked.size(), 1U);
    CHECK(moves > 5);
    FakeTraffic::places[firstGuard] = {.x = 40.0F, .y = 50.0F, .z = 6.0F};
    frames(10);
    CHECK_EQUAL(movedTo.x, 40.0F);
    CHECK_EQUAL(movedTo.z, 6.0F);
    isLost = true;
    frames(400);
    CHECK_EQUAL(marked.size(), 3U); /* two more styles, and then none */
    end();
}

TEST(theMarksTakeTheChosenColour) {
    begin();
    frames(40);
    CHECK_EQUAL(marked.size(), 2U);
    CHECK_EQUAL(marked[0], 0xa68c5f42U); /* green, unless something else was chosen */
    guardColour = 0;
    recolourGuards();
    CHECK_EQUAL(removed.size(), 2U);
    frames(40);
    CHECK_EQUAL(marked.size(), 4U);
    CHECK_EQUAL(marked[3], textKeyOf("blip_style_companion"));
    guardColour = 3;
    end();
}

/* The game may use their numbers for its own marks now. */
TEST(anotherSaveForgetsTheMarks) {
    begin();
    frames(40);
    CHECK(isAnyGuardMarked());
    test::game.loading = 1;
    test::frames(3);
    test::put(addresses::entityObject, fake::entityObject); /* nobody of them is there any more */
    test::game.loading = 0;
    guards[0] = guards[1] = {};
    test::frames(80);
    CHECK(!isAnyGuardMarked());
    CHECK(removed.empty());
    end();
}

TEST(aDeathWithALoadingScreenTakesTheMarksAway) {
    begin();
    frames(40);
    test::game.loading = 1;
    test::frames(3);
    CHECK(removed.empty()); /* not before the world is back */
    test::game.loading = 0;
    guards[0] = guards[1] = {};
    test::frames(80);
    CHECK((removed == std::vector<uint32_t>{101, 102}));
    CHECK(!isAnyGuardMarked());
    end();
}

/* A mark that is still there holds the other version up. */
TEST(theMarksAreGoneBeforeAnotherVersionTakesOver) {
    begin();
    frames(40);
    CHECK(isAnyGuardMarked());
    CHECK(peopleFeature.isBusy());
    showsGuards = false; /* as when everything is turned off */
    frames(40);
    CHECK(!isAnyGuardMarked());
    CHECK(!peopleFeature.isBusy());
    end();
}
