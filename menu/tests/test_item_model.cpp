#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_pictures.hpp"
#include "game.hpp"
#include "items/item_model.hpp"
#include "items/items.hpp"
#include "real_pictures.hpp"
#include "recorded.hpp"

#include "core/texture_names.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

/* Items with the pictures and models that the real game has: see real_pictures.hpp. */

using namespace ol;
using test::FakePicture;

namespace {

using Objects = test::FakeEntities<1>;
using Collision = test::Recorded<menu::natives::entityCollision>;
using Frozen = test::Recorded<natives::entityFreeze>;
using ModelLoaded = test::Recorded<natives::modelLoaded>;

struct RealGame {
    RealGame() : files({std::begin(real::textures), std::end(real::textures)}) {
        for (const real::Item &item : real::items) {
            if (item.picture != 0) {
                pictures.add(item.id, {{.texture = item.picture, .use = FakePicture::shared}});
            } else {
                pictures.add(item.id, {});
            }
            pictures.addModel(item.id, item.model);
        }
        fake::loadedTextures = {std::begin(real::textures), std::end(real::textures)};
    }

    test::FakeTextureFiles files;
    test::FakePictures pictures;
};

struct Counts {
    int32_t all, own, picture, model;

    friend bool operator==(const Counts &, const Counts &) = default;
};

uint64_t modelIn(uint64_t id) {
    return std::ranges::find(real::items, id, &real::Item::id)->model;
}

/* The camera, 3 m behind and 0.6 m above somebody at the start of the world, who looks north. */
constexpr Vec3 cameraPlace = {.y = -3.0F, .z = 0.6F};
const Vec3 north = {.y = 1.0F};
constexpr float halfHeight = 0.45F; /* metres that it shows at one metre */

struct World {
    int32_t made = 0;
    std::vector<uintptr_t> removed;
    uint64_t model = 0;
    Vec3 place;
    int32_t moves = 0;
    uint32_t script = 5; /* the number of the one that runs */
} world;

uint32_t objectNumber = 1000; /* one of its own for each, over all tests: the spawner remembers them */
alignas(8) uint8_t archetype[0x80];
const uint32_t objectQueue[8] = {0, 0, 0, 0, 0, 0, 0, 4};
const void *queuePointer = objectQueue;

int32_t createObject(const void * /*queue*/, const uint8_t *options) {
    std::memcpy(&world.model, options + 0x60, sizeof world.model);
    std::memcpy(&world.place, options + 0x40, sizeof(float) * 3);
    std::memcpy(archetype + 0x60, &world.model, sizeof world.model);
    const void *const type = archetype;
    Objects::set(0, 0x20, type);
    Objects::set(0, 0x9c, objectNumber++);
    Objects::set(0, 0x70, world.place);
    world.made++;
    return 0;
}

void start(const char *settings = "") {
    test::start(settings);
    world = {};
    Objects::use(EntityKind::Object);
    Collision::use();
    Frozen::use();
    ModelLoaded::use();
    ModelLoaded::result = 1;
    std::memset(archetype, 0, sizeof archetype);
    const Vec3 from = {.x = -0.05F, .y = -0.05F};
    const Vec3 to = {.x = 0.05F, .y = 0.05F, .z = 0.2F}; /* a bottle, which stands on its place */
    std::memcpy(archetype + 0x30, &from, sizeof from);
    std::memcpy(archetype + 0x40, &to, sizeof to);
    test::put(addresses::objectCreate, createObject);
    test::put(addresses::objectNumber, +[](uint32_t *number) { *number = world.script; });
    test::put(addresses::objectQueue, &queuePointer);
    test::put(values::entityArchetype, 0x20);
    test::put(values::entityPlace, 0x70);
    test::put(values::entityCell, 0x7c);
    test::put(values::entityId, 0x9c);
    test::put(values::archetypeModel, 0x60);
    test::put(addresses::entityDelete, +[](uintptr_t object) {
        world.removed.push_back(object);
        Objects::use(EntityKind::Object);
    });
    test::put(natives::entityMove, +[](NativeContext *context) {
        std::memcpy(&world.place, &context->args[2], sizeof(float) * 3); /* after a handle, which takes two */
        world.moves++;
    });
    test::put(natives::cameraPosition, +[](NativeContext *context) {
        std::memcpy(context->result, &cameraPlace, sizeof cameraPlace);
    });
    test::put(addresses::cameraForward, &north);
    test::put(menu::natives::screenPosition, +[](NativeContext *context) {
        Vec3 place;
        std::memcpy(&place, context->args, sizeof place);
        const Vec3 way = place - cameraPlace;
        const float x = 0.5F + (way.x / (way.y * halfHeight * 2.0F * (16.0F / 9.0F)));
        const float y = 0.5F - (way.z / (way.y * halfHeight * 2.0F));
        const bool isSeen = way.y > 0.05F && x >= 0.0F && x <= 1.0F && y >= 0.0F && y <= 1.0F;
        *static_cast<float *>(context->args[2].p) = x;
        *static_cast<float *>(context->args[3].p) = y;
        context->result[0].u = isSeen ? 1 : 0;
    });
    test::putRest(needs<itemModelNeeds>);
}

void openGroup(const char *group) {
    test::openMenu();
    CHECK(test::choose("Items"));
    CHECK(test::choose("All items"));
    CHECK(test::choose(group));
}

const char *const jewelry = "Jewelry and valuables (19)";
constexpr uint32_t crowexWatch = 0xfb475529;
constexpr uint32_t novakWatch = 0xd8010e9d;

void showWatch() {
    CHECK(test::select("Crowex Watch"));
    test::frames(40);
    CHECK_EQUAL(world.made, 1);
    CHECK_EQUAL(world.model, modelIn(crowexWatch));
    CHECK(world.removed.empty());
}

} // namespace

TEST(everyItemHasThePictureThatTheGameHas) {
    test::startWithoutHud();
    const RealGame game;
    const std::map<std::string, Counts> expected = {
        {"Health and boosts", {.all = 17, .own = 10, .picture = 11, .model = 4}},
        {"Food and drink", {.all = 58, .own = 0, .picture = 0, .model = 58}},
        {"Tools and gadgets", {.all = 22, .own = 5, .picture = 5, .model = 9}},
        {"Drugs", {.all = 13, .own = 12, .picture = 12, .model = 1}},
        {"Jewelry and valuables", {.all = 19, .own = 4, .picture = 5, .model = 12}},
        {"Marked bills and cash", {.all = 7, .own = 1, .picture = 6, .model = 0}},
    };
    CHECK_EQUAL(itemGroups.size(), static_cast<int32_t>(expected.size()));
    size_t rows = 0;
    for (const CatalogGroup &group : itemGroups) {
        Counts counts = {};
        for (const CatalogEntry &entry : group.entries) {
            const auto item = static_cast<ItemId>(entry.id);
            const auto known = std::ranges::find(real::items, entry.id, &real::Item::id);
            CHECK(known != std::end(real::items));
            const bool isThere = std::ranges::binary_search(real::textures, known->picture);
            const Texture picture = itemPicture(item);
            CHECK_EQUAL(pictureOf(item).name, isThere ? known->picture : 0U);
            CHECK(picture.name == 0 || hasTexture(picture.name));
            CHECK(!isThere || picture.name == known->picture); /* its own one comes first */
            counts.all++;
            counts.own += isThere ? 1 : 0;
            counts.picture += picture.name != 0 ? 1 : 0;
            counts.model += picture.name == 0 && known->model != 0 ? 1 : 0;
            rows++;
        }
        CHECK(expected.at(group.name) == counts);
    }
    CHECK_EQUAL(rows, std::size(real::items));
}

TEST(allMarkedBillsShowTheSamePicture) {
    start();
    const RealGame game;
    openGroup("Marked bills and cash (7)");
    for (const char *const row : {"Marked Bills ($180)", "Marked Bills ($360)", "Marked Bills ($900)", "Marked Bills ($1,800)",
                                  "Marked Bills ($3,600)", "Cash Stacks", "Gold"}) {
        CHECK(test::select(row));
        fake::drawTextureCalls.clear();
        test::frames(3);
        CHECK_EQUAL(fake::drawTextureCalls.empty(), row == std::string("Gold")); /* the game has nothing at all for it */
        if (!fake::drawTextureCalls.empty()) {
            CHECK_EQUAL(fake::drawTextureCalls.back().args[0].u, hashOf("commodity_cash_stack_001"));
        }
    }
    test::frames(60);
    CHECK_EQUAL(world.made, 0);
}

TEST(everyWeaponAndVehiclePictureIsInTheGame) {
    test::startWithoutHud();
    const RealGame game;
    int32_t weapons = 0;
    for (const WeaponInfo &weapon : allWeapons()) {
        CHECK(hasTexture(weapon.picture.name));
        weapons++;
    }
    CHECK_EQUAL(weapons, 117);
    int32_t vehicles = 0;
    for (const VehicleInfo &vehicle : allVehicles()) {
        CHECK(vehicle.picture.name == 0 || hasTexture(vehicle.picture.name));
        vehicles += vehicle.picture.name != 0 ? 1 : 0;
    }
    CHECK_EQUAL(vehicles, 278);
}

TEST(anItemWithoutAPictureShowsItsModelBesideTheMenu) {
    start();
    const RealGame game;
    openGroup(jewelry);
    showWatch();
    CHECK_EQUAL(Collision::args[2].u, 0U); /* touches nothing */
    CHECK_EQUAL(Frozen::args[2].i, 1);
    const int32_t before = world.moves;
    test::frames(5);
    CHECK_EQUAL(world.moves, before + 5); /* turns, and stays with the camera */
    /* Beside the menu, in front of the camera, and before the player. Its middle counts, 0.1 m above its place. */
    const Vec3 way = world.place + Vec3{.z = 0.1F} - cameraPlace;
    CHECK(way.y > 0.35F && way.y < 2.5F);
    const float x = 0.5F + (way.x / (way.y * halfHeight * 2.0F * (16.0F / 9.0F)));
    const float y = 0.5F - (way.z / (way.y * halfHeight * 2.0F));
    const Box menu = menuBoxes()[0]; /* which is at the right, so there is only room to its left */
    CHECK(x * stageWidth < menu.x - 250.0F);
    CHECK(x > 0.1F);
    CHECK(y > 0.1F && y < 0.6F);
}

TEST(theModelGoesWithItsRow) {
    start();
    const RealGame game;
    openGroup(jewelry);
    showWatch();
    CHECK(test::select("Jewelry")); /* it has a picture */
    test::frames(2);
    CHECK_EQUAL(world.removed.size(), 1U);
    test::frames(60);
    CHECK_EQUAL(world.made, 1);
    CHECK(test::select("Novak Watch"));
    test::frames(40);
    CHECK_EQUAL(world.made, 2);
    CHECK_EQUAL(world.model, modelIn(novakWatch));
    test::press(buttons::circle); /* the page above */
    test::frames(2);
    CHECK_EQUAL(world.removed.size(), 2U);
    CHECK(!itemModelFeature.isBusy());
    test::frames(100);
    CHECK_EQUAL(world.made, 2);
}

TEST(rowsThatArePassedMakeNothing) {
    start();
    const RealGame game;
    openGroup("Food and drink (58)");
    for (int32_t i = 0; i < 20; i++) {
        test::press(buttons::padDown);
        test::frames(3);
    }
    CHECK_EQUAL(world.made, 0);
    test::press(test::openCombo);
    test::frames(60);
    CHECK_EQUAL(world.made, 0);
}

TEST(aModelThatComesTooLateIsTakenAway) {
    start();
    const RealGame game;
    openGroup(jewelry);
    ModelLoaded::result = 0;
    CHECK(test::select("Crowex Watch"));
    test::frames(20);
    test::press(test::openCombo); /* closed */
    CHECK(itemModelFeature.isBusy());
    ModelLoaded::result = 1;
    test::frames(20);
    CHECK_EQUAL(world.made, 1);
    CHECK_EQUAL(world.removed.size(), 1U);
    CHECK(!itemModelFeature.isBusy());
}

TEST(aModelThatTheGameLacksIsAskedForOnce) {
    start();
    const RealGame game;
    openGroup(jewelry);
    ModelLoaded::result = 0;
    CHECK(test::select("Crowex Watch"));
    test::frames(400);
    const int32_t asked = ModelLoaded::count;
    CHECK(asked > 0);
    CHECK(!itemModelFeature.isBusy());
    test::frames(200);
    CHECK_EQUAL(ModelLoaded::count, asked);
}

TEST(everythingOffAndAnotherVersionTakeTheModelAway) {
    start();
    const RealGame game;
    openGroup(jewelry);
    showWatch();
    turnFeaturesOff();
    CHECK_EQUAL(world.removed.size(), 1U);
    CHECK(!itemModelFeature.isBusy());
    test::frames(100); /* still on the row */
    CHECK_EQUAL(world.made, 1);
}

TEST(aLoadingScreenLeavesNoModel) {
    start();
    const RealGame game;
    openGroup(jewelry);
    showWatch();
    test::game.loading = 1;
    test::frames(5);
    CHECK(world.removed.empty()); /* nothing is touched in it */
    test::game.loading = 0;
    test::press(test::openCombo); /* or another one comes for the row */
    test::frames(100);
    CHECK_EQUAL(world.removed.size(), static_cast<size_t>(world.made));
    CHECK(!itemModelFeature.isBusy());
}

/* The game's list names a model for two bars that the game does not have. */
TEST(aModelThatTheGameDoesNotHaveIsNotAskedFor) {
    start();
    const RealGame game;
    openGroup("Health and boosts (17)");
    test::put(natives::modelLoaded, +[](NativeContext *context) {
        constexpr uint64_t missing = 0x63e67ef163119dee;
        CHECK(context->args[0].u != missing);
        context->result[0].u = context->args[0].u != missing ? 1 : 0;
    });
    CHECK(test::select("Energy Bar"));
    test::frames(200);
    CHECK_EQUAL(world.made, 0);
    CHECK(!itemModelFeature.isBusy());
}

TEST(withoutPicturesThereAreNoModels) {
    start();
    config.theme.showsPictures = false;
    const RealGame game;
    openGroup(jewelry);
    CHECK(test::select("Crowex Watch"));
    test::frames(60);
    CHECK_EQUAL(world.made, 0);
    config.theme.showsPictures = true;
}

TEST(anObjectIsOnlyMadeForAScript) {
    start();
    world.script = 0;
    const RealGame game;
    openGroup(jewelry);
    CHECK(test::select("Crowex Watch"));
    test::frames(60);
    CHECK_EQUAL(world.made, 0);
    world.script = 5;
    test::frames(40);
    CHECK_EQUAL(world.made, 1);
}
