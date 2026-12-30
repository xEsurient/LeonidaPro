#include "check.hpp"
#include "fake_car.hpp"
#include "fake_pictures.hpp"
#include "fake_swatches.hpp"
#include "fake_wardrobe.hpp"

#include "core/panel.hpp"
#include "core/preview.hpp"

#include "ol/ol.hpp"

/* The pictures of vehicle parts, hair and loot beside their rows. */

using namespace ol;
using test::FakePicture;

namespace {

constexpr uint64_t first = 0x1111222233334444;
constexpr uint64_t second = 0xffff000011112222;

/* What is drawn beside the selected row, or 0. */
uint64_t drawnNow() {
    fake::drawTextureCalls.clear();
    test::frames(3);
    return fake::drawTextureCalls.empty() ? 0 : fake::drawTextureCalls.back().args[1].u;
}

} // namespace

TEST(vehiclePartsShowTheirPicture) {
    test::start();
    FakeCar::use({{.id = 10, .slot = PartSlot::Horn, .item = 70}, {.id = 11, .slot = PartSlot::Horn, .item = 71}}, {10, 11});
    test::putRest(needs<Vehicle::partNeeds>);
    const test::FakeTextureFiles files({first});
    test::FakeSwatches shop;
    shop.add(70, {.picture = first});
    shop.add(71, {.picture = second}); /* the game has no such file */
    fake::loadedTextures = {first, second};
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Change parts and paint"));
    CHECK(test::choose("Horn (2)"));
    CHECK(test::select("Horn 1"));
    CHECK_EQUAL(drawnNow(), first);
    CHECK(test::select("Horn 2"));
    CHECK_EQUAL(drawnNow(), 0U);
    CHECK(!isPreviewVisible());
    CHECK(test::select("Take it off"));
    CHECK_EQUAL(drawnNow(), 0U);
}

TEST(hairShowsItsPictureAndClothesNone) {
    test::start();
    test::FakeWardrobe wardrobe;
    wardrobe.sell(20, ClothesSlot::TShirts, test::FakeWardrobe::men);
    wardrobe.sell(30, ClothesSlot::Hair, test::FakeWardrobe::men);
    const test::FakeTextureFiles files({first});
    test::FakeSwatches shop;
    shop.add(30, {.picture = first});
    fake::loadedTextures = {first};
    wardrobe.wear({20});
    test::openMenu();
    CHECK(test::choose("Clothes and looks"));
    CHECK(test::choose("Wardrobe"));
    CHECK(test::choose("Tops"));
    CHECK(test::choose("T-shirts"));
    CHECK_EQUAL(drawnNow(), 0U);
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Hair and beard"));
    CHECK(test::choose("Hair"));
    CHECK_EQUAL(drawnNow(), first);
}

TEST(lootShowsItsIcon) {
    constexpr uint32_t adrenaline = 0x11b52f05;
    test::start();
    test::FakePictures pictures;
    pictures.add(adrenaline, {{.texture = first, .use = FakePicture::shared}});
    const test::FakeTextureFiles files({first});
    fake::loadedTextures = {first};
    test::openMenu();
    CHECK(test::choose("Items"));
    CHECK(test::choose("All items"));
    CHECK(test::choose("Health and boosts (17)"));
    CHECK(test::select("Adrenaline"));
    CHECK_EQUAL(drawnNow(), first);
    CHECK(test::select("Zombix"));
    CHECK_EQUAL(drawnNow(), 0U);
}

TEST(aPictureKeepsTheShapeThatItHasInTheGame) {
    constexpr uint32_t adrenaline = 0x11b52f05;
    /* The pretend game says that a texture is at the number that is its name. */
    alignas(8) uint16_t texture[0x20] = {};
    texture[0x1c] = 64;  /* wide */
    texture[0x1d] = 128; /* high */
    const auto name = reinterpret_cast<uint64_t>(&texture);
    test::start();
    test::FakePictures pictures;
    pictures.add(adrenaline, {{.texture = name, .use = FakePicture::shared}});
    const test::FakeTextureFiles files({name});
    fake::loadedTextures = {name};
    test::openMenu();
    CHECK(test::choose("Items"));
    CHECK(test::choose("All items"));
    CHECK(test::choose("Health and boosts (17)"));
    CHECK(test::select("Adrenaline"));
    CHECK_EQUAL(drawnNow(), name);
    if (fake::drawTextureCalls.empty()) {
        return;
    }
    const std::vector<NativeSlot> &args = fake::drawTextureCalls.back().args;
    CHECK_EQUAL(args[4].f * stageWidth * 2.0F, args[5].f * stageHeight);
    CHECK_EQUAL(args[10].u, 255U);
}
