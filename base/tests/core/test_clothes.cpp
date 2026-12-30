#include <iterator>

#include "check.hpp"
#include "fake_wardrobe.hpp"

/* What people wear, and how it is changed. */

using namespace ol;
using test::FakeWardrobe;

namespace {

enum PieceId : uint32_t {
    Cap = 10,
    Beret = 11,
    Bonnet = 12,
    Tee = 20,
    Blouse = 21,
    Chinos = 30,
    Jeans = 31,
    Gown = 40,
    Rose = 50,
    Swallow = 51,
    Goatee = 60,
    Nose = 70,
    Shirt = 80,
    Blazer = 81,
};

/* Some shops, for a man in a cap, a T-shirt and chinos. */
class Town {
  public:
    Town() {
        wardrobe.sell(Cap, ClothesSlot::Hats, FakeWardrobe::men);
        wardrobe.sell(Beret, ClothesSlot::Hats, FakeWardrobe::men);
        wardrobe.sell(Bonnet, ClothesSlot::Hats, FakeWardrobe::women);
        wardrobe.sell(Tee, ClothesSlot::TShirts, FakeWardrobe::men);
        wardrobe.sell(Blouse, ClothesSlot::TShirts, FakeWardrobe::women);
        wardrobe.sell(Chinos, ClothesSlot::Trousers, FakeWardrobe::men);
        wardrobe.sell(Jeans, ClothesSlot::Trousers, FakeWardrobe::women);
        wardrobe.sell(Gown, ClothesSlot::Dresses, FakeWardrobe::women);
        wardrobe.sell(Rose, ClothesSlot{textKeyOf("tattoolegkneelt")}, 0, FakeWardrobe::body, FakeWardrobe::tattoo);
        wardrobe.sell(Swallow, ClothesSlot{99}, 0, FakeWardrobe::body, FakeWardrobe::tattoo);
        wardrobe.sell(Shirt, ClothesSlot::Shirts, FakeWardrobe::men);
        wardrobe.sell(Blazer, ClothesSlot::Jackets, FakeWardrobe::men);
        wardrobe.add(Goatee, ClothesSlot::Beard);
        wardrobe.add(Nose, ClothesSlot{98});
        wardrobe.wear({Nose, Cap, Tee, Chinos});
    }

    FakeWardrobe wardrobe;
};

Clothes clothes() {
    return Player::current().clothes();
}

std::vector<uint32_t> idsOf(List<const ClothesPiece> pieces) {
    std::vector<uint32_t> ids;
    std::ranges::transform(pieces, std::back_inserter(ids), &ClothesPiece::id);
    std::ranges::sort(ids);
    return ids;
}

using Ids = std::vector<uint32_t>;

} // namespace

TEST(listsClothesForASlot) {
    test::start();
    const Town town;
    ClothesPiece room[mostClothesInSlot];
    const List<ClothesPiece> hats = clothesFor(ClothesSlot::Hats, MadeFor::Anyone, room);
    CHECK(idsOf(hats) == Ids({Cap, Beret, Bonnet}));
    CHECK(hats[0].madeFor == MadeFor::Men);
    CHECK(hats[2].madeFor == MadeFor::Women);
    CHECK(hats[2].slot == ClothesSlot::Hats);
    CHECK(idsOf(clothesFor(ClothesSlot::Hats, MadeFor::Men, room)) == Ids({Cap, Beret}));
    CHECK_EQUAL(clothesFor(ClothesSlot::Hats, MadeFor::Anyone, {room, 2}).size(), 2);

    /* No shop has these. */
    CHECK(idsOf(clothesFor(ClothesSlot::Beard, MadeFor::Men, room)) == Ids({Goatee}));
    CHECK_EQUAL(clothesFor(ClothesSlot::Gloves, MadeFor::Men, room).size(), 0);
}

TEST(listsTattoosByArea) {
    test::start();
    const Town town;
    ClothesPiece room[mostClothesInSlot];
    CHECK(idsOf(tattoosFor(TattooArea::LeftLeg, room)) == Ids({Rose}));
    CHECK(idsOf(tattoosFor(TattooArea::Other, room)) == Ids({Swallow}));
    CHECK_EQUAL(tattoosFor(TattooArea::Back, room).size(), 0);
    CHECK(tattooAreaOf(pieceOf(Rose)) == TattooArea::LeftLeg);
    CHECK(!pieceOf(12345));
    CHECK(tattooAreaOf({.id = Cap, .slot = ClothesSlot::Hats}) == TattooArea::None);
}

TEST(knowsWhatSomebodyWears) {
    test::start();
    const Town town;
    CHECK_EQUAL(clothes().pieceIn(ClothesSlot::Hats).id, uint32_t{Cap});
    CHECK(!clothes().pieceIn(ClothesSlot::Gloves));
    CHECK(clothes().madeFor() == MadeFor::Men);
    ClothesPiece room[mostClothesOnPerson];
    CHECK(idsOf(clothes().pieces(room)) == Ids({Cap, Tee, Chinos, Nose}));
    CHECK_EQUAL(clothes().pieces({room, 1}).size(), 1);
}

TEST(replacesWhatIsInTheSlot) {
    test::start();
    const Town town;
    CHECK(clothes().putOn({.id = Beret, .slot = ClothesSlot::Hats}));
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({Beret, Tee, Chinos, Nose}));
    CHECK_EQUAL(town.wardrobe.styleOf(Beret), FakeWardrobe::usualStyle);
    CHECK_EQUAL(town.wardrobe.drafts, 0);

    CHECK(clothes().takeOff(ClothesSlot::Hats));
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({Tee, Chinos, Nose}));
}

TEST(waitsForClothesToLoad) {
    test::start();
    Town town;
    town.wardrobe.isLoaded = false;
    CHECK(clothes().putOn({.id = Beret, .slot = ClothesSlot::Hats, .style = 5}));
    test::frames(3);
    CHECK_EQUAL(clothes().pieceIn(ClothesSlot::Hats).id, uint32_t{Cap});
    CHECK(Clothes::isChanging());
    CHECK(!clothes().takeOff(ClothesSlot::Hats)); /* one change at a time */
    town.wardrobe.isLoaded = true;
    test::frame();
    CHECK(!Clothes::isChanging());
    CHECK_EQUAL(town.wardrobe.styleOf(Beret), 5U);

    /* It gives up after some time. */
    town.wardrobe.isLoaded = false;
    CHECK(clothes().takeOff(ClothesSlot::Hats));
    test::frames(302);
    CHECK_EQUAL(town.wardrobe.drafts, 0);
    CHECK_EQUAL(clothes().pieceIn(ClothesSlot::Hats).id, uint32_t{Beret});
}

TEST(wearsAPieceInAWayThatItHas) {
    constexpr uint32_t rolledUp = 5;
    constexpr uint32_t hoodUp = textKeyOf("hoodup");
    constexpr uint32_t shortSleeves = 0xd0e9dcbf;
    const auto styleOfShirt = [](const Ids &styles, uint32_t wanted = 0) {
        test::start();
        Town town;
        town.wardrobe.setStylesOf(Shirt, styles);
        ClothesPiece shirt = pieceOf(Shirt);
        shirt.style = wanted;
        CHECK(clothes().putOn(shirt));
        test::frames(3);
        return town.wardrobe.styleOf(Shirt);
    };
    CHECK_EQUAL(styleOfShirt({hoodUp, rolledUp}), rolledUp);
    CHECK_EQUAL(styleOfShirt({rolledUp, shortSleeves}), shortSleeves);
    CHECK_EQUAL(styleOfShirt({rolledUp, FakeWardrobe::usualStyle, shortSleeves}), FakeWardrobe::usualStyle);
    CHECK_EQUAL(styleOfShirt({hoodUp}), hoodUp);
    CHECK_EQUAL(styleOfShirt({}), FakeWardrobe::usualStyle);
    CHECK_EQUAL(styleOfShirt({shortSleeves, rolledUp}, rolledUp), rolledUp); /* somebody picked it */

    /* As in an outfit that was saved when all got the usual one. */
    CHECK_EQUAL(styleOfShirt({rolledUp}, FakeWardrobe::usualStyle), rolledUp);
}

TEST(coversTheBodyWhenNothingIsUnderAShirt) {
    constexpr uint32_t shortSleeves = 0xd0e9dcbf;
    constexpr uint32_t buttoned = 6;
    test::start();
    Town town;
    town.wardrobe.setStylesOf(Shirt, {shortSleeves, buttoned}, {shortSleeves});
    const auto styleAfter = [&](List<const ClothesPiece> putOn, List<const ClothesSlot> takeOff) {
        CHECK(clothes().change(putOn, takeOff));
        test::frames(3);
        return town.wardrobe.styleOf(Shirt);
    };
    constexpr ClothesSlot tee = ClothesSlot::TShirts;
    const ClothesPiece both[] = {pieceOf(Shirt), pieceOf(Tee)};
    CHECK_EQUAL(styleAfter({both, 1}, {}), shortSleeves);
    CHECK_EQUAL(styleAfter({both, 1}, {&tee, 1}), buttoned);
    town.wardrobe.wear({Nose, Chinos});
    CHECK_EQUAL(styleAfter(both, {}), shortSleeves); /* what is under it comes at the same time */
}

TEST(aRefusedPieceLeavesTheOldOneOn) {
    test::start();
    Town town;
    const ClothesPiece outfit[] = {
        {.id = 12345, .slot = ClothesSlot::TShirts},
        {.id = Beret, .slot = ClothesSlot::Hats},
    };
    constexpr ClothesSlot worn[] = {ClothesSlot::TShirts, ClothesSlot::Hats}; /* a saved outfit takes all off */
    CHECK(clothes().change(outfit, worn));
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({Beret, Tee, Chinos, Nose}));

    /* A dress would have taken the place of the top and the trousers. */
    const ClothesPiece evening[] = {
        {.id = 12345, .slot = ClothesSlot::Dresses},
        {.id = Cap, .slot = ClothesSlot::Hats},
        {.id = Shirt, .slot = ClothesSlot::Shirts},
    };
    CHECK(clothes().change(evening, {}));
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({Cap, Tee, Chinos, Nose, Shirt}));
}

TEST(neverLeavesSomebodyWithoutClothes) {
    test::start();
    Town town;
    CHECK(clothes().takeOff(ClothesSlot::Trousers));
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({Cap, Tee, Chinos, Nose}));

    town.wardrobe.wear({Nose, Gown});
    CHECK(clothes().takeOff(ClothesSlot::Dresses));
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({Blouse, Jeans, Nose}));
    CHECK(clothes().putOn({.id = Gown, .slot = ClothesSlot::Dresses}));
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({Gown, Nose}));

    /* A top replaces a dress, and then something is missing. */
    CHECK(clothes().putOn({.id = Blouse, .slot = ClothesSlot::TShirts}));
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({Blouse, Jeans, Nose}));
}

TEST(buildsAnOutfitPieceByPieceAfterTakingEverythingOff) {
    test::start();
    Town town;
    town.wardrobe.sell(3, ClothesSlot::Hair, FakeWardrobe::men, FakeWardrobe::body);
    town.wardrobe.wear({Nose, 3, Tee, Chinos});
    CHECK(clothes().strip());
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({3, Nose}));

    /* Putting on a top does not bring back the trousers that were taken off. */
    CHECK(clothes().putOn({.id = Shirt, .slot = ClothesSlot::Shirts}));
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({3, Nose, Shirt}));
    CHECK(clothes().putOn({.id = Chinos, .slot = ClothesSlot::Trousers}));
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({3, Chinos, Nose, Shirt}));
}

TEST(stripsEveryGarmentSlot) {
    test::start();
    test::FakeWardrobe wardrobe;
    wardrobe.add(1, ClothesSlot::Undies);
    wardrobe.add(2, ClothesSlot::Towel);
    wardrobe.add(3, ClothesSlot::Aprons);
    wardrobe.add(4, ClothesSlot::BackPacks);
    wardrobe.sell(5, ClothesSlot::Hair, FakeWardrobe::men, FakeWardrobe::body);
    wardrobe.wear({1, 2, 3, 4, 5});
    CHECK(clothes().strip());
    test::frame();
    CHECK(wardrobe.worn() == Ids({5}));
}

TEST(putsSomethingUnderAJacket) {
    test::start();
    Town town;
    town.wardrobe.wear({Nose, Shirt, Chinos});
    CHECK(clothes().putOn({.id = Blazer, .slot = ClothesSlot::Jackets}));
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({Tee, Chinos, Nose, Blazer}));
    CHECK(clothes().putOn({.id = Shirt, .slot = ClothesSlot::Shirts}));
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({Tee, Chinos, Nose, Shirt}));
}

TEST(keepsAWholeOutfitTogether) {
    test::start();
    Town town;
    town.wardrobe.wear({Nose, Tee, Chinos});
    const ClothesPiece outfit[] = {
        {.id = Shirt, .slot = ClothesSlot::Shirts},
        {.id = Blazer, .slot = ClothesSlot::Jackets},
    };
    CHECK(clothes().change(outfit, {}));
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({Tee, Chinos, Nose, Shirt, Blazer}));
}

TEST(saysWhenTheGameRefusesClothes) {
    test::start();
    Town town;
    CHECK(!clothes().putOn({.id = 12345, .slot = ClothesSlot::Hats}));
    CHECK_EQUAL(town.wardrobe.drafts, 0);
    town.wardrobe.hasRoom = false;
    CHECK(!clothes().putOn({.id = Beret, .slot = ClothesSlot::Hats}));
    test::frames(2);
    CHECK(town.wardrobe.worn() == Ids({Cap, Tee, Chinos, Nose}));
}

TEST(leavesOutWhatTheGameRefuses) {
    test::start();
    const Town town;
    const ClothesPiece outfit[] = {
        {.id = 12345, .slot = ClothesSlot::Shirts},
        {.id = Beret, .slot = ClothesSlot::Hats},
    };
    CHECK(clothes().change(outfit, {}));
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({Beret, Tee, Chinos, Nose}));
}

TEST(knowsThePiecesOfTheFirstOutfitAfterEveryChange) {
    test::start();
    Town town;
    town.wardrobe.wearOutfit({Cap, Tee, Chinos, Nose}, {Cap, Nose});
    CHECK(clothes().strip());
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({Nose}));

    const ClothesPiece own[] = {
        {.id = Cap, .slot = ClothesSlot::Hats},
        {.id = Tee, .slot = ClothesSlot::TShirts},
        {.id = Chinos, .slot = ClothesSlot::Trousers},
    };
    CHECK(clothes().change(own, {}));
    test::frame();
    CHECK(town.wardrobe.worn() == Ids({Cap, Tee, Chinos, Nose}));
    CHECK_EQUAL(town.wardrobe.loads, 1);

    /* Another outfit of the game does not need the first one. */
    Player::current().wear({.id = 1, .variant = 2});
    CHECK_EQUAL(town.wardrobe.loads, 0);
}

TEST(keepsNoOutfitForSomebodyWhoIsGone) {
    test::start();
    Town town;
    town.wardrobe.wearOutfit({Cap, Tee, Chinos, Nose}, {});
    CHECK(clothes().takeOff(ClothesSlot::Hats));
    test::frame();
    CHECK_EQUAL(town.wardrobe.loads, 1);
    test::put(addresses::entityObject, +[](const Handle * /*entity*/) { return uintptr_t{0}; });
    test::frame();
    CHECK_EQUAL(town.wardrobe.loads, 0);
}
