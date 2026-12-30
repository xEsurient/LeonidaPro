#include "check.hpp"
#include "fake_pictures.hpp"
#include "fake_swatches.hpp"

#include "core/texture_names.hpp"

/* The pictures that the game shows for its items. */

using namespace ol;
using test::FakePicture;
using test::FakePictures;
using test::FakeSwatches;
using test::FakeTextureFiles;

namespace {

constexpr uint64_t chrome = 0x1111222233334444;
constexpr uint64_t gold = 0xffff000011112222;

VehiclePart rimWith(uint32_t item) {
    return {.id = 1, .slot = PartSlot::Rims, .item = item};
}

} // namespace

TEST(findsThePictureOfAnItem) {
    test::startWithoutHud();
    CHECK_EQUAL(pictureOf(rimWith(10)).name, 0U); /* no catalog yet */

    const FakeTextureFiles files({chrome, gold});
    FakePictures pictures;
    pictures.add(20, {{.texture = gold}});
    pictures.add(10, {{.texture = chrome}});
    pictures.add(30, {});
    CHECK_EQUAL(pictureOf(rimWith(10)).name, chrome);
    CHECK_EQUAL(pictureOf(rimWith(20)).name, gold);
    CHECK(pictureOf(rimWith(20)).ownShape);
    CHECK_EQUAL(pictureOf(rimWith(30)).name, 0U);
    CHECK_EQUAL(pictureOf(rimWith(40)).name, 0U);
    CHECK_EQUAL(pictureOf(rimWith(0)).name, 0U);
    CHECK_EQUAL(pictureOf(ClothesPiece{.id = 20}).name, gold);
}

TEST(onlyWhatGoesInABagHasAnIcon) {
    test::startWithoutHud();
    const FakeTextureFiles files({chrome, gold});
    FakePictures pictures;
    pictures.add(10, {{.texture = gold, .use = FakePicture::icon}, {.texture = chrome}});
    pictures.add(20, {{.texture = gold, .use = FakePicture::icon}, {.texture = chrome, .use = FakePicture::shared}});
    CHECK_EQUAL(pictureOf(rimWith(10)).name, chrome);
    CHECK_EQUAL(pictureOf(rimWith(20)).name, 0U);
    CHECK_EQUAL(pictureOf(ClothesPiece{.id = 20}).name, 0U);
    CHECK_EQUAL(pictureOf(ItemId{20}).name, chrome);
    CHECK_EQUAL(pictureOf(ItemId{10}).name, 0U);
}

TEST(leavesOutPicturesThatTheGameDoesNotHave) {
    test::startWithoutHud();
    FakePictures pictures;
    pictures.add(10, {{.texture = chrome}});
    pictures.add(20, {{.texture = gold}});
    CHECK(!hasTexture(chrome)); /* nobody knows, so none is asked for */
    CHECK_EQUAL(pictureOf(rimWith(10)).name, 0U);

    const FakeTextureFiles files({5, chrome, 7, 9});
    CHECK(hasTexture(5) && hasTexture(7) && hasTexture(9) && hasTexture(chrome));
    CHECK(!hasTexture(gold) && !hasTexture(1) && !hasTexture(8));
    CHECK_EQUAL(pictureOf(rimWith(10)).name, chrome);
    CHECK_EQUAL(pictureOf(rimWith(20)).name, 0U);
}

TEST(prefersThePictureOfTheShop) {
    test::startWithoutHud();
    const FakeTextureFiles files({chrome, gold});
    FakePictures pictures;
    pictures.add(10, {{.texture = chrome}});
    pictures.add(30, {{.texture = chrome}});
    FakeSwatches swatches;
    swatches.add(10, {.picture = gold});
    swatches.add(20, {.picture = gold});
    swatches.add(30, {.picture = 1}); /* the game does not have it */
    CHECK_EQUAL(pictureOf(rimWith(10)).name, gold);
    CHECK_EQUAL(pictureOf(rimWith(20)).name, gold);
    CHECK_EQUAL(pictureOf(rimWith(30)).name, chrome);
    swatches.unload();
    CHECK_EQUAL(pictureOf(rimWith(10)).name, chrome);
    CHECK_EQUAL(pictureOf(rimWith(20)).name, 0U);
}
