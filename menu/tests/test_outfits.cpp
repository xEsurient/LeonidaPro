#include "check.hpp"
#include "fake_keyboard.hpp"
#include "fake_wardrobe.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

/* Clothes that are kept under a name. */

using namespace ol;

namespace {

constexpr uint32_t tee = 20;
constexpr uint32_t shirt = 21;
constexpr uint32_t chinos = 30;
constexpr uint32_t shorts = 31;
constexpr uint32_t cap = 40;
constexpr uint32_t hair = 50;
constexpr uint32_t tie = 0xad67515e; /* black, one from the street */
constexpr uint64_t tieOwner = hashOf("a_m_m_aa_corporate_formal_mixed_high_00");
constexpr uint64_t lucia = 0x6b13b6b43f959856;
constexpr uint64_t jason = 0xfbf1dae41545b75d;

void become(uint64_t model) {
    alignas(8) static uint8_t archetype[0x80];
    std::memcpy(archetype + 0x60, &model, sizeof model);
    const uint8_t *const kind = archetype;
    std::memcpy(fake::playerObject + 0x20, &kind, sizeof kind);
    test::put(values::entityArchetype, 0x20);
    test::put(values::archetypeModel, 0x60);
}

void open() {
    test::openMenu();
    CHECK(test::choose("Clothes and looks"));
    CHECK(test::choose("Saved outfits"));
}

void begin(test::FakeWardrobe &wardrobe) {
    wardrobe.sell(tee, ClothesSlot::TShirts, test::FakeWardrobe::men);
    wardrobe.sell(shirt, ClothesSlot::Shirts, test::FakeWardrobe::men);
    wardrobe.sell(chinos, ClothesSlot::Trousers, test::FakeWardrobe::men);
    wardrobe.sell(shorts, ClothesSlot::Shorts, test::FakeWardrobe::men);
    wardrobe.sell(cap, ClothesSlot::Hats, test::FakeWardrobe::men);
    wardrobe.add(hair, ClothesSlot::Hair);
    wardrobe.wear({shirt, chinos, cap, hair});
    fake::Keyboard::use();
    become(jason);
}

bool wears(const test::FakeWardrobe &wardrobe, std::vector<uint32_t> ids) {
    std::ranges::sort(ids);
    return wardrobe.worn() == ids;
}

} // namespace

TEST(savesAnOutfitUnderANameAndPutsItOnAgain) {
    test::start();
    test::FakeWardrobe wardrobe;
    begin(wardrobe);
    wardrobe.restyle(shirt, 77);
    open();
    CHECK(test::choose("Save what I wear now"));
    CHECK_EQUAL(test::game.help, "Saved as Outfit 1.");
    CHECK_EQUAL(fake::Keyboard::opened, 1);
    fake::Keyboard::confirm("At work");
    CHECK(test::shows("At work"));
    wardrobe.wear({tee, shorts, hair});
    test::frames(5);
    CHECK(test::choose("At work"));
    CHECK(test::choose("Put this outfit on"));
    test::frames(40);
    CHECK(wears(wardrobe, {shirt, chinos, cap, hair}));
    CHECK_EQUAL(wardrobe.styleOf(shirt), 77U);
    CHECK_EQUAL(test::game.help, "At work is on.");
    CHECK_EQUAL(wardrobe.drafts, 0);
}

TEST(takesOffWhatAnOutfitDoesNotHave) {
    test::start();
    test::FakeWardrobe wardrobe;
    begin(wardrobe);
    wardrobe.wear({tee, shorts, hair});
    open();
    CHECK(test::choose("Save what I wear now"));
    fake::Keyboard::cancel();
    wardrobe.wear({shirt, chinos, cap, hair});
    CHECK(test::choose("Outfit 1"));
    CHECK(test::choose("Put this outfit on"));
    test::frames(40);
    CHECK(wears(wardrobe, {tee, shorts, hair}));
}

TEST(keepsOutfitsForTheNextStartAndForTheirPerson) {
    std::string saved;
    {
        test::start();
        test::FakeWardrobe wardrobe;
        begin(wardrobe);
        open();
        CHECK(test::choose("Save what I wear now"));
        fake::Keyboard::confirm("  Beach = fun");
        for (int32_t i = 0; i < 4; i++) {
            test::press(buttons::circle);
        }
        test::frames(5);
        saved = test::game.saved;
        CHECK(saved.find("outfit_name8=Beach = fun\n") != std::string::npos);
    }
    test::start(saved.c_str());
    test::FakeWardrobe wardrobe;
    begin(wardrobe);
    wardrobe.wear({tee, shorts, hair});
    become(lucia);
    open();
    CHECK(test::shows("Outfits of Lucia"));
    CHECK(!test::shows("Beach = fun"));
    test::press(buttons::circle);
    become(jason);
    CHECK(test::choose("Saved outfits"));
    CHECK(test::choose("Beach = fun"));
    become(lucia); /* with the page still open */
    CHECK(test::choose("Put this outfit on"));
    test::frames(20);
    CHECK(wears(wardrobe, {tee, shorts, hair}));
    become(jason);
    CHECK(test::choose("Put this outfit on"));
    test::frames(40);
    CHECK(wears(wardrobe, {shirt, chinos, cap, hair}));
}

TEST(renamesReplacesAndDeletesAnOutfit) {
    test::start();
    test::FakeWardrobe wardrobe;
    begin(wardrobe);
    open();
    CHECK(test::choose("Save what I wear now"));
    fake::Keyboard::cancel();
    CHECK(test::choose("Outfit 1"));
    CHECK(test::choose("Rename this outfit"));
    fake::Keyboard::confirm("Night");
    wardrobe.wear({tee, shorts, hair});
    CHECK(test::choose("Replace it with what I wear now"));
    CHECK_EQUAL(test::game.help, "Press again to replace Night.");
    test::press(buttons::cross);
    CHECK_EQUAL(test::game.help, "Outfit saved.");
    wardrobe.wear({shirt, chinos, cap, hair});
    CHECK(test::choose("Put this outfit on"));
    test::frames(40);
    CHECK(wears(wardrobe, {tee, shorts, hair}));
    CHECK(test::choose("Delete this outfit"));
    CHECK_EQUAL(test::game.help, "Press again to delete Night.");
    test::press(buttons::cross);
    test::frames(3);
    CHECK(test::shows("Outfits of Jason"));
    CHECK(!test::shows("Night"));
}

TEST(tellsWhichPiecesTheGameLeftOut) {
    test::start();
    test::FakeWardrobe wardrobe;
    begin(wardrobe);
    open();
    CHECK(test::choose("Save what I wear now"));
    fake::Keyboard::cancel();
    wardrobe.wear({tee, shorts, hair});
    wardrobe.lend(cap, ClothesSlot::Hats, 1, 2); /* now only while another outfit is loaded */
    CHECK(test::choose("Outfit 1"));
    CHECK(test::choose("Put this outfit on"));
    test::frames(200);
    CHECK_EQUAL(test::game.help,
                "The game left out 1 of the 3 pieces. It only knows some of them at times, so try again later.");
}

TEST(anOutfitBringsItsTieFromTheStreetAlong) {
    test::start();
    test::FakeWardrobe wardrobe;
    begin(wardrobe);
    wardrobe.lend(tie, ClothesSlot::Neckwear, tieOwner, textKeyOf("outfit_35"));
    test::frames(200); /* a kept tie would come back in these */
    test::openMenu();
    CHECK(test::choose("Clothes and looks"));
    CHECK(test::choose("From people in the street"));
    CHECK(test::choose("Ties"));
    CHECK(test::choose("Black"));
    test::frames(20);
    CHECK(wears(wardrobe, {shirt, chinos, cap, hair, tie}));
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Saved outfits"));
    CHECK(test::choose("Save what I wear now"));
    fake::Keyboard::cancel();
    wardrobe.wear({tee, shorts, hair});
    test::frames(200);
    CHECK_EQUAL(wardrobe.lent(), 0);
    CHECK(test::choose("Outfit 1"));
    CHECK(test::choose("Put this outfit on"));
    test::frames(60);
    CHECK(wears(wardrobe, {shirt, chinos, cap, hair, tie}));
    CHECK_EQUAL(test::game.help, "Outfit 1 is on.");
}

TEST(aLoadingScreenEndsTheWaitForAnOutfit) {
    test::start();
    test::FakeWardrobe wardrobe;
    begin(wardrobe);
    open();
    CHECK(test::choose("Save what I wear now"));
    fake::Keyboard::cancel();
    wardrobe.wear({tee, shorts, hair});
    wardrobe.isLoaded = false;
    CHECK(test::choose("Outfit 1"));
    CHECK(test::choose("Put this outfit on"));
    test::game.help.clear();
    test::game.loading = 1;
    test::frames(5);
    test::game.loading = 0;
    test::frames(400);
    CHECK_EQUAL(test::game.help, "");
}

TEST(refusesAnotherModelAndTheNinthOutfit) {
    test::start();
    test::FakeWardrobe wardrobe;
    begin(wardrobe);
    become(5);
    open();
    CHECK(test::choose("Save what I wear now"));
    CHECK_EQUAL(test::game.help, "Only for Lucia and Jason as they are, not for another model.");
    become(jason);
    for (int32_t i = 0; i < 8; i++) {
        CHECK(test::choose("Save what I wear now"));
        fake::Keyboard::cancel();
    }
    CHECK(test::choose("Save what I wear now"));
    CHECK_EQUAL(test::game.help, "All places are taken. Replace or delete an outfit first.");
}

TEST(saysSoWhenTheSettingsHaveNoRoomForAnOutfit) {
    std::string full; /* 85 vehicles with all the parts there can be */
    for (int32_t i = 0; i < 85; i++) {
        full += "garage" + std::to_string(i) + "=" + std::string(size_t{322} * 6, '1') + "\n";
    }
    test::start(full.c_str());
    test::FakeWardrobe wardrobe;
    begin(wardrobe);
    CHECK(!doSettingsFit());
    open();
    CHECK(test::choose("Save what I wear now"));
    CHECK_EQUAL(test::game.help, "Not saved: the settings file is full. Delete a saved vehicle, outfit or loadout first.");
    CHECK(!test::shows("Outfit 1"));
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Player"));
    CHECK(test::choose("God mode")); /* anything that changes a setting */
    for (int32_t i = 0; i < 3; i++) {
        test::press(buttons::circle);
    }
    test::frames(5);
    CHECK(test::game.help.starts_with("The settings file is full"));
}
