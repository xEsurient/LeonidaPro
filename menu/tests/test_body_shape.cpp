#include "check.hpp"
#include "fake_wardrobe.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

/* Fat and muscle, which the player wears like clothes. */

using namespace ol;

namespace {

constexpr ClothesSlot bellyFat{0x79e3b7fc};
constexpr ClothesSlot armFat{0x6a110f78};
constexpr uint32_t tee = 20;
constexpr uint32_t chinos = 30;

/* The belly has 10 pieces that add, 10 that take away and a normal one; the arms have two that add and a normal one. */
constexpr uint32_t firstBelly = 1000;
constexpr uint32_t normalBelly = firstBelly + 20;
constexpr uint32_t firstArm = 2000;
constexpr uint32_t normalArm = firstArm + 2;

void begin(test::FakeWardrobe &wardrobe, uint32_t belly) {
    wardrobe.sell(tee, ClothesSlot::TShirts, test::FakeWardrobe::men);
    wardrobe.sell(chinos, ClothesSlot::Trousers, test::FakeWardrobe::men);
    for (uint32_t i = firstBelly; i <= normalBelly; i++) {
        wardrobe.add(i, bellyFat);
    }
    for (uint32_t i = firstArm; i <= normalArm; i++) {
        wardrobe.add(i, armFat);
    }
    wardrobe.wear({tee, chinos, belly, firstArm + 1});
    test::openMenu();
    CHECK(test::choose("Clothes and looks"));
    CHECK(test::choose("Body shape"));
}

bool wears(const test::FakeWardrobe &wardrobe, std::vector<uint32_t> ids) {
    std::ranges::sort(ids);
    return wardrobe.worn() == ids;
}

} // namespace

TEST(changesOnePartOfTheBody) {
    test::start();
    test::FakeWardrobe wardrobe;
    begin(wardrobe, firstBelly + 2); /* 3 more than normal */
    CHECK_EQUAL(wardrobe.drafts, 0);
    if (!test::select("Belly fat")) {
        CHECK(test::choose("Parts of the body"));
        CHECK(test::select("Belly fat"));
    }
    test::press(buttons::padRight);
    CHECK(wears(wardrobe, {tee, chinos, firstBelly + 2, firstArm + 1})); /* not before Cross */
    test::press(buttons::cross);
    test::frames(10);
    CHECK(wears(wardrobe, {tee, chinos, firstBelly + 3, firstArm + 1}));
    for (int32_t i = 0; i < 5; i++) {
        test::press(buttons::padLeft);
    }
    test::press(buttons::cross); /* 1 less than normal */
    test::frames(10);
    CHECK(wears(wardrobe, {tee, chinos, firstBelly + 10, firstArm + 1}));
    CHECK_EQUAL(wardrobe.drafts, 0);
}

TEST(makesTheBodyNormalAgain) {
    test::start();
    test::FakeWardrobe wardrobe;
    begin(wardrobe, firstBelly + 19);
    CHECK(test::choose("Normal body"));
    test::frames(10);
    CHECK(wears(wardrobe, {tee, chinos, normalBelly, normalArm}));
}

TEST(aBodyWithoutPiecesIsLeftAlone) {
    test::start();
    test::FakeWardrobe wardrobe;
    begin(wardrobe, normalBelly);
    CHECK(test::choose("Parts of the body"));
    CHECK(test::select("Neck muscle")); /* the game has none here */
    test::press(buttons::padRight);
    test::press(buttons::cross);
    test::frames(10);
    CHECK_EQUAL(test::game.help, "The game refused it.");
    CHECK(wears(wardrobe, {tee, chinos, normalBelly, firstArm + 1}));
    CHECK_EQUAL(wardrobe.drafts, 0);
}

/* --- Bodies that are kept --------------------------------------------------------------------------- */

namespace {

alignas(8) uint8_t archetype[0x80];

void become(uint64_t model) {
    std::memcpy(archetype + 0x60, &model, sizeof model);
    const uint8_t *const kind = archetype;
    std::memcpy(fake::playerObject + 0x20, &kind, sizeof kind);
    test::put(values::entityArchetype, 0x20);
    test::put(values::archetypeModel, 0x60);
}

constexpr ClothesSlot buildSlot{0x1e047664};
constexpr uint32_t build = 3000;

constexpr uint64_t lucia = 0x6b13b6b43f959856;
constexpr uint64_t jason = 0xfbf1dae41545b75d;

void changeBelly() {
    if (!test::select("Belly fat")) {
        CHECK(test::choose("Parts of the body"));
        CHECK(test::select("Belly fat"));
    }
    test::press(buttons::padRight);
    test::press(buttons::cross);
    test::frames(10);
    test::press(buttons::circle);
}

} // namespace

TEST(theOwnBodyIsKeptByItself) {
    test::start();
    test::FakeWardrobe wardrobe;
    become(jason);
    begin(wardrobe, firstBelly + 2);
    CHECK(test::choose("Put my own body back"));
    CHECK(test::game.help.starts_with("Nothing is kept"));
    changeBelly();
    changeBelly(); /* only the first one keeps it */
    CHECK(wears(wardrobe, {tee, chinos, firstBelly + 4, firstArm + 1}));
    CHECK(test::choose("Normal body"));
    test::frames(10);

    test::press(test::openCombo);
    const std::string saved = test::game.saved;
    test::start(saved.c_str()); /* the game starts again */
    test::FakeWardrobe later;
    become(jason);
    begin(later, normalBelly);
    CHECK(test::choose("Put my own body back"));
    test::frames(10);
    CHECK(wears(later, {tee, chinos, firstBelly + 2, firstArm + 1}));
    CHECK(test::choose("Put my own body back"));
    CHECK(test::game.help.starts_with("Nothing is kept"));
    CHECK_EQUAL(later.drafts, 0);
}

TEST(theOwnBodyStaysKeptUntilThePlayerHasIt) {
    test::start();
    test::FakeWardrobe wardrobe;
    become(jason);
    begin(wardrobe, firstBelly + 2);
    changeBelly();
    wardrobe.isLoaded = false;
    CHECK(test::choose("Put my own body back"));
    test::frames(1000); /* the menu gives up */
    CHECK(test::game.help.starts_with("The game did not put all of it back."));
    CHECK(wears(wardrobe, {tee, chinos, firstBelly + 3, firstArm + 1}));

    wardrobe.isLoaded = true;
    CHECK(test::choose("Put my own body back"));
    test::frames(10);
    CHECK_EQUAL(test::game.help, "Your own body is back.");
    CHECK(wears(wardrobe, {tee, chinos, firstBelly + 2, firstArm + 1}));
    CHECK_EQUAL(wardrobe.drafts, 0);
}

TEST(anotherSaveEndsTheWaitForABody) {
    test::start();
    test::FakeWardrobe wardrobe;
    become(jason);
    begin(wardrobe, firstBelly + 2);
    changeBelly();
    wardrobe.isLoaded = false;
    CHECK(test::choose("Put my own body back"));
    test::frames(2);
    test::game.help.clear();
    test::game.loading = 1;
    test::frames(3);
    test::game.loading = 0;
    test::frames(1000);
    CHECK(!test::game.help.starts_with("The game did not put all of it back."));
}

TEST(bodiesAreSavedForEachPerson) {
    test::start();
    test::FakeWardrobe wardrobe;
    become(lucia);
    begin(wardrobe, firstBelly + 5);
    CHECK(test::choose("Put it on"));
    CHECK_EQUAL(test::game.help, "Nothing is saved there for this person.");
    CHECK(test::choose("Save this body there"));
    CHECK(test::shows(">Saved<"));
    changeBelly();
    CHECK(test::choose("Put it on"));
    test::frames(10);
    CHECK(wears(wardrobe, {tee, chinos, firstBelly + 5, firstArm + 1}));

    CHECK(test::select("Saved body"));
    test::press(buttons::padRight); /* the second one */
    CHECK(test::shows(">Empty<"));
    test::press(buttons::padLeft);
    become(jason);
    test::frames(2);
    CHECK(test::shows(">Empty<"));
    become(5); /* somebody else */
    CHECK(test::choose("Save this body there"));
    CHECK(test::game.help.starts_with("Only for Lucia and Jason"));
    changeBelly(); /* still works */
    CHECK(!wears(wardrobe, {tee, chinos, firstBelly + 5, firstArm + 1}));
}

TEST(aSavedBodyTakesAwayWhatItDidNotHave) {
    test::start();
    test::FakeWardrobe wardrobe;
    become(lucia);
    begin(wardrobe, firstBelly + 5);
    wardrobe.wear({tee, chinos, firstBelly + 5});
    CHECK(test::choose("Save this body there"));
    wardrobe.wear({tee, chinos, firstBelly + 7, firstArm});
    CHECK(test::choose("Put it on"));
    test::frames(10);
    CHECK(wears(wardrobe, {tee, chinos, firstBelly + 5}));
}

/* The game may have nothing but the build for a body that nobody changed. */
TEST(aBodyOfOnlyABuildIsKeptToo) {
    test::start();
    test::FakeWardrobe wardrobe;
    become(lucia);
    wardrobe.add(build, buildSlot);
    wardrobe.add(build + 1, buildSlot);
    begin(wardrobe, firstBelly);
    wardrobe.wear({tee, chinos, build});
    CHECK(test::choose("Save this body there"));
    CHECK(test::shows(">Saved<"));
    changeBelly();
    CHECK_EQUAL(wardrobe.worn().size(), 4U);
    CHECK(test::choose("Put my own body back"));
    test::frames(10);
    CHECK(wears(wardrobe, {tee, chinos, build}));
    wardrobe.wear({tee, chinos, build + 1, firstArm});
    CHECK(test::choose("Put it on"));
    test::frames(10);
    CHECK(wears(wardrobe, {tee, chinos, build}));
    CHECK_EQUAL(wardrobe.drafts, 0);
}
