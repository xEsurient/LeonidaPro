#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_gfx.hpp"
#include "fake_natives.hpp"
#include "game.hpp"

#include "common/fight.hpp"
#include "common/lens.hpp"
#include "weapons/esp.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace ol;

namespace {

constexpr int32_t crowd = 100;
using Entities = test::FakeEntities<crowd>;

constexpr size_t archetypeField = 0x20;
constexpr size_t rightField = 0x40;
constexpr size_t placeField = 0x70;
constexpr size_t cellField = 0x7c;
constexpr size_t numberField = 0x9c;
constexpr size_t originField = 0xe8;
constexpr uint32_t outInWorld = 4;
constexpr uint32_t human = 0xf6a70676;

struct Position {
    float x, y, z;
};

/* Only what is read of a model. */
struct Model {
    uint64_t name;
    uint32_t species;
    uint32_t unknown;
    uint8_t unknown2[0x20];
    Vec3 min;
    Vec3 max;
};
static_assert(offsetof(Model, min) == 0x30);

Model personModel;
Model animalModel;
Model carModel;

int32_t natives_; /* calls of those that the ESP uses, with the bars */
int32_t rays;
int32_t questions; /* where a place is on the screen */
uint32_t othersDrew; /* bars of the game's own scripts, before the menu */
int32_t health[crowd];
PersonGroup group[crowd];
Handle ride[crowd];
bool shoots[crowd];
bool isWall;
bool isGameCamera;
Handle hitEntity;

/* The camera of the game. It is tilted to the side by `roll`, and `late` is how far its position is behind. */
struct {
    Vec3 place;
    Vec3 right, up, forward;
    float field; /* the slope to the upper edge */
    float aspect;
    Vec3 late;
} camera;

void look(float heading, float pitch, float roll = 0.0F, float field = 0.4F) {
    const Vec3 forward = {.x = std::sin(heading) * std::cos(pitch), .y = std::cos(heading) * std::cos(pitch), .z = std::sin(pitch)};
    const Vec3 right = {.x = std::cos(heading), .y = -std::sin(heading)};
    const Vec3 up = crossOf(right, forward);
    camera.forward = forward;
    camera.right = (right * std::cos(roll)) + (up * std::sin(roll));
    camera.up = (up * std::cos(roll)) - (right * std::sin(roll));
    camera.field = field;
    camera.aspect = stageWidth / stageHeight;
    camera.late = {};
    camera.place = fake::playerPosition;
}

/* As it really is, also beside the picture. */
bool project(const Vec3 &place, float &x, float &y) {
    const Vec3 way = place - camera.place;
    const double depth = way.dot(camera.forward);
    x = static_cast<float>(0.5 + (0.5 * way.dot(camera.right) / (depth * camera.field * camera.aspect)));
    y = static_cast<float>(0.5 - (0.5 * way.dot(camera.up) / (depth * camera.field)));
    return depth > 0.05;
}

void screenPosition(NativeContext *context) {
    natives_++;
    questions++;
    Vec3 place;
    std::memcpy(&place, context->args, sizeof place);
    float x = 0.0F;
    float y = 0.0F;
    const bool isSeen = project(place, x, y) && x >= 0.0F && x <= 1.0F && y >= 0.0F && y <= 1.0F;
    *static_cast<float *>(context->args[2].p) = isSeen ? x : -1.0F;
    *static_cast<float *>(context->args[3].p) = isSeen ? y : -1.0F;
    context->result[0].u = isSeen ? 1 : 0;
}

struct Bar {
    float x, y, width, height, angle;
    uint32_t color;
};

/* Like the game: into the list of the frame, while there is room. */
void drawBar(NativeContext *context) {
    natives_++;
    fake::DrawList &list = fake::drawList();
    if (list.count >= fake::DrawList::capacity) {
        return;
    }
    const Bar bar = {
        .x = context->args[1].f, .y = context->args[2].f, .width = context->args[3].f, .height = context->args[4].f,
        .angle = context->args[5].f,
        .color = static_cast<uint32_t>((context->args[6].u << 16U) | (context->args[7].u << 8U) | context->args[8].u),
    };
    std::memcpy(&list.drawings[list.count++][1], &bar, sizeof bar);
}

std::vector<Bar> bars() {
    std::vector<Bar> all;
    for (uint32_t i = 0; i < fake::drawList().count; i++) {
        Bar bar;
        std::memcpy(&bar, &fake::drawList().drawings[i][1], sizeof bar);
        all.push_back(bar);
    }
    return all;
}

int32_t slotOf(const NativeContext *context) {
    return static_cast<int32_t>(context->args[0].u - Entities::firstHandle);
}

void put(int32_t slot, EntityKind kind, const Vec3 &place, const Model &model) {
    Entities::set(slot, fake::kindField, kind);
    Entities::set(slot, placeField, Position{.x = place.x, .y = place.y, .z = place.z});
    Entities::set(slot, cellField, uint32_t{0});
    Entities::set(slot, rightField, Position{.x = 1.0F, .y = 0.0F, .z = 0.0F});
    Entities::set(slot, fake::forwardField, Position{.x = 0.0F, .y = 1.0F, .z = 0.0F});
    Entities::set(slot, originField, outInWorld);
    Entities::set(slot, numberField, slot + 1);
    Entities::set(slot, archetypeField, &model);
    health[slot] = 200;
    group[slot] = PersonGroup::None;
    ride[slot] = {};
    shoots[slot] = false;
}

void putPerson(int32_t slot, float east, float north, float up = 0.0F) {
    put(slot, EntityKind::Person, fake::playerPosition + Vec3{.x = east, .y = north, .z = up}, personModel);
}

void clearScreen() {
    fake::drawLists[0].count = 0;
    fake::drawLists[1].count = 0;
}

/* A frame, in which the game first empties the list as it does. */
void run(int32_t count = 1, uint32_t buttons = 0) {
    for (int32_t i = 0; i < count; i++) {
        clearScreen();
        natives_ = 0;
        rays = 0;
        questions = 0;
        test::frame(buttons);
    }
}

void answerHandle(NativeContext *context, const Handle &handle) {
    std::memcpy(context->result, &handle, sizeof handle);
}

/* The groups of the game with what each thinks of the player. */
struct Group {
    uint8_t unknown[0x14];
    uint8_t opinions[0x130];
    uint8_t unknown2[2];
    uint16_t index;
};
static_assert(offsetof(Group, index) == 0x146);

Group groups[3];
struct {
    uint32_t name;
    uint32_t unknown;
    const Group *group;
} pairs[3];
struct {
    const void *pairs;
    uint16_t count;
} groupList;

constexpr auto someGang = static_cast<PersonGroup>(0x36e7325f);

void start(const std::string &settings = "") {
    test::start(("esp=1\n" + settings).c_str());
    look(0.0F, 0.0F);
    othersDrew = 0;
    isWall = false;
    isGameCamera = true;
    hitEntity = {};
    Entities::use(EntityKind::Person);
    Entities::listAs(EntityKind::Vehicle); /* a test has one of both kinds in its settings */
    personModel = {.name = 0x1234, .species = human};
    animalModel = {.name = 0x5678, .species = 1, .min = {.x = -0.5F, .y = -1.0F, .z = -0.5F}, .max = {.x = 0.5F, .y = 1.0F, .z = 0.5F}};
    carModel = {.name = static_cast<uint64_t>(VehicleModel::Granger), .min = {.x = -1.0F, .y = -2.5F, .z = -0.6F}, .max = {.x = 1.0F, .y = 2.5F, .z = 1.0F}};
    test::put(values::entityKind, fake::kindField);
    test::put(values::entityRight, rightField);
    test::put(values::entityForward, fake::forwardField);
    test::put(values::entityPlace, placeField);
    test::put(values::entityCell, cellField);
    test::put(values::entityOrigin, originField);
    test::put(values::entityId, numberField);
    test::put(values::entityArchetype, archetypeField);
    test::put(values::archetypeModel, 0);
    test::put(values::archetypeSpecies, offsetof(Model, species));
    const Position own = {.x = fake::playerPosition.x, .y = fake::playerPosition.y, .z = fake::playerPosition.z};
    std::memcpy(fake::playerObject + placeField, &own, sizeof own);
    test::put(menu::natives::screenPosition, screenPosition);
    test::put(menu::natives::drawBar, drawBar);
    test::put(addresses::cameraForward, &camera.forward);
    test::put(natives::cameraPosition, +[](NativeContext *context) {
        natives_++;
        const Vec3 place = camera.place + camera.late;
        std::memcpy(context->result, &place, sizeof place);
    });
    test::put(menu::natives::gameCameraShown, +[](NativeContext *context) {
        natives_++;
        fake::drawList().count += othersDrew;
        context->result[0].u = isGameCamera ? 1 : 0;
    });
    test::put(natives::entityHealth, +[](NativeContext *context) {
        natives_++;
        const int32_t slot = slotOf(context);
        context->result[0].i = slot >= 0 && slot < crowd ? health[slot] : 200;
    });
    test::put(natives::pedMaxHealth, +[](NativeContext *context) {
        natives_++;
        context->result[0].i = 200;
    });
    test::put(natives::pedVehicle, +[](NativeContext *context) {
        natives_++;
        const int32_t slot = slotOf(context);
        answerHandle(context, slot >= 0 && slot < crowd ? ride[slot] : Handle{});
    });
    test::put(menu::natives::pedGroup, +[](NativeContext *context) {
        natives_++;
        context->result[0].u = static_cast<uint32_t>(group[slotOf(context)]);
    });
    test::put(menu::natives::pedShooting, +[](NativeContext *context) {
        natives_++;
        const int32_t slot = slotOf(context);
        context->result[0].u = slot >= 0 && slot < crowd && shoots[slot] ? 1 : 0;
    });
    static int32_t nextBone;
    nextBone = 0;
    test::put(natives::entityBone, +[](NativeContext *context) {
        natives_++;
        context->result[0].i = nextBone++ % 15;
    });
    /* The head is up, the feet are down, and the rest is in between. */
    test::put(menu::natives::entityBonePosition, +[](NativeContext *context) {
        natives_++;
        const auto bone = static_cast<float>(context->args[2].i);
        const Vec3 place = {.x = ((context->args[2].i % 3) - 1) * 0.2F, .z = 0.7F - (bone * 0.115F)};
        std::memcpy(context->result, &place, sizeof place);
    });
    test::put(natives::rayStart, +[](NativeContext *context) {
        natives_++;
        rays++;
        context->result[0].i = 1;
    });
    test::put(natives::rayResult, +[](NativeContext *context) {
        natives_++;
        const int32_t hit = isWall || hitEntity ? 1 : 0;
        std::memcpy(context->args[1].p, &hit, sizeof hit);
        std::memcpy(context->args[2].p, &fake::playerPosition, sizeof(Vec3));
        std::memcpy(context->args[4].p, &hitEntity, sizeof hitEntity);
        context->result[0].u = 2;
    });
    groups[0] = {.index = 7}; /* the player */
    groups[1] = {.index = 1};
    groups[1].opinions[7] = 4;
    groups[2] = {.index = 2};
    groups[2].opinions[7] = 2;
    pairs[0] = {.name = static_cast<uint32_t>(someGang), .group = &groups[1]};
    pairs[1] = {.name = static_cast<uint32_t>(PersonGroup::Player), .group = &groups[0]};
    pairs[2] = {.name = 0xb5a1d680, .group = &groups[2]};
    groupList = {.pairs = pairs, .count = 3};
    test::put(menu::addresses::personGroups, &groupList);
    test::put(menu::values::groupIndex, offsetof(Group, index));
    test::put(menu::values::groupOpinions, offsetof(Group, opinions));
    for (int32_t i = 0; i < crowd; i++) {
        health[i] = 200;
    }
}

} // namespace

/* --- The lens ---------------------------------------------------------------------------------- */

TEST(theLensFindsPlacesAsTheGameDoes) {
    start("esp=0\n");
    for (const float field : {0.1F, 0.4F, 0.9F}) {
        for (const float roll : {0.0F, 0.6F}) {
            for (const float pitch : {-1.5F, -0.4F, 0.0F, 1.0F}) {
                for (const float heading : {0.0F, 2.0F, 4.5F}) {
                    look(heading, pitch, roll, field);
                    camera.place = {.x = -4211.3F, .y = 3790.7F, .z = 42.0F}; /* far from the middle of the map */
                    Lens lens;
                    for (int32_t i = 0; i < 8; i++) {
                        CHECK(lens.update());
                    }
                    CHECK(lens.isExact());
                    for (const float ahead : {2.0F, 30.0F, 150.0F}) {
                        for (const float aside : {-1.6F, -0.5F, 0.0F, 0.9F}) { /* 1 is the edge of the picture */
                            const Vec3 place = camera.place + (camera.forward * ahead) +
                                               (camera.right * (aside * ahead * field * camera.aspect)) +
                                               (camera.up * (aside * 0.7F * ahead * field));
                            float x = 0.0F;
                            float y = 0.0F;
                            ScreenPoint point;
                            CHECK(project(place, x, y) && lens.find(place, point));
                            CHECK(std::abs(point.x - x) < 0.0015F);
                            CHECK(std::abs(point.y - y) < 0.0015F);
                        }
                    }
                    ScreenPoint point;
                    CHECK(!lens.find(camera.place - (camera.forward * 5.0F), point));
                    CHECK(std::abs(lens.heightOf(1.0F, 10.0F) - (0.05F / field)) < 0.001F / field);
                }
            }
        }
    }
}

/* The position of the camera is of another frame than its picture: then the game is asked about each place. */
TEST(aMovingCameraIsStillRight) {
    start("esp=0\n");
    camera.late = {.x = 0.6F};
    Lens lens;
    CHECK(lens.update());
    CHECK(!lens.isExact());
    const Vec3 place = camera.place + (camera.forward * 6.0F) + (camera.right * 1.0F);
    float x = 0.0F;
    float y = 0.0F;
    ScreenPoint point;
    CHECK(project(place, x, y) && lens.find(place, point));
    CHECK_EQUAL(point.x, x);
}

TEST(theLensNeedsAPicture) {
    start("esp=0\n");
    test::put(menu::natives::screenPosition, +[](NativeContext *context) { context->result[0].u = 0; });
    Lens lens;
    CHECK(!lens.update());
}

TEST(aLineIsCutAtTheEdgeOfTheScreen) {
    ScreenPoint from = {.x = -0.5F, .y = 0.5F};
    ScreenPoint to = {.x = 0.5F, .y = 0.5F};
    CHECK(cutLine(from, to, wholeScreen));
    CHECK_EQUAL(from.x, 0.0F);
    CHECK_EQUAL(to.x, 0.5F);
    from = {.x = -0.5F, .y = 0.2F};
    to = {.x = 0.2F, .y = -0.5F};
    CHECK(!cutLine(from, to, wholeScreen));
}

/* --- What is marked ---------------------------------------------------------------------------- */

TEST(theEspIsOffAtFirstAndStartsWithBoxes) {
    start("esp=0\n");
    putPerson(0, 0.0F, 10.0F);
    run(20);
    CHECK_EQUAL(bars().size(), 0U);
    CHECK_EQUAL(questions, 0);
    test::putRest(needs<menu::natives::pedInfiniteAmmo>);
    test::openMenu();
    CHECK(test::choose("Weapons"));
    CHECK(test::choose("ESP and skeletons"));
    CHECK(test::choose("ESP"));
    CHECK(test::game.help.find("Boxes around people are on") != std::string::npos);
    test::press(test::openCombo);
    run(10);
    CHECK_EQUAL(bars().size(), 4U);
}

TEST(aPersonGetsABoxWhereTheyAre) {
    start("esp_people=1\n");
    putPerson(0, 2.0F, 10.0F);
    run(10);
    const std::vector<Bar> all = bars();
    CHECK_EQUAL(all.size(), 4U);
    if (all.size() != 4) {
        return;
    }
    float x = 0.0F;
    float top = 0.0F;
    float bottom = 0.0F;
    CHECK(project(fake::playerPosition + Vec3{.x = 2.0F, .y = 10.0F, .z = 0.9F}, x, top));
    CHECK(project(fake::playerPosition + Vec3{.x = 2.0F, .y = 10.0F, .z = -1.0F}, x, bottom));
    CHECK(std::abs(all[0].x - x) < 0.001F);
    CHECK(std::abs(all[0].y - top) < 0.002F);
    CHECK(std::abs(all[1].y - bottom) < 0.002F);
    /* It follows in the same frame. */
    putPerson(0, -3.0F, 10.0F);
    run();
    CHECK(project(fake::playerPosition + Vec3{.x = -3.0F, .y = 10.0F}, x, top));
    CHECK(std::abs(bars()[0].x - x) < 0.001F);
    /* And with the camera. */
    look(0.3F, 0.1F, 0.0F, 0.3F);
    run();
    CHECK(project(fake::playerPosition + Vec3{.x = -3.0F, .y = 10.0F}, x, top) || bars().empty());
}

TEST(nobodyBehindTheCameraOrTooFarAwayIsMarked) {
    start("esp_people=1\nesp_range=50\n");
    putPerson(0, 0.0F, -10.0F);
    putPerson(1, 0.0F, 70.0F);
    run(10);
    CHECK_EQUAL(bars().size(), 0U);
}

TEST(theDeadAnimalsAndDriversNeedTheirSwitch) {
    const auto barsWith = [](const char *settings) {
        start(std::string("esp_people=1\n") + settings);
        putPerson(0, 0.0F, 10.0F);
        health[0] = 0;
        put(1, EntityKind::Person, fake::playerPosition + Vec3{.x = 2.0F, .y = 10.0F}, animalModel);
        putPerson(2, -2.0F, 10.0F);
        ride[2] = Entities::handle(9);
        run(20);
        return bars().size();
    };
    CHECK_EQUAL(barsWith(""), 0U);
    CHECK_EQUAL(barsWith("esp_dead=1\n"), 4U);
    CHECK_EQUAL(barsWith("esp_animals=1\n"), 4U);
    CHECK_EQUAL(barsWith("esp_in_vehicles=1\n"), 4U);
    CHECK_EQUAL(barsWith("esp_dead=1\nesp_animals=1\nesp_in_vehicles=1\n"), 12U);
}

TEST(everyKindHasItsColour) {
    const auto colourWith = [](PersonGroup of, const char *settings = "") {
        start(std::string("esp_people=1\nesp_names=1\n") + settings);
        putPerson(0, 0.0F, 10.0F);
        group[0] = of;
        run(10);
        return bars().empty() ? 0U : bars()[0].color;
    };
    CHECK_EQUAL(colourWith(PersonGroup::None), 0xF2F2F2U);
    CHECK(test::shows("Civilian"));
    CHECK_EQUAL(colourWith(PersonGroup::Police), 0x4090FFU);
    CHECK(test::shows("Police"));
    CHECK_EQUAL(colourWith(PersonGroup::Player), 0x40E060U);
    CHECK(test::shows("Bodyguard"));
    CHECK_EQUAL(colourWith(PersonGroup::HatesPlayer), 0xFF4040U);
    CHECK(test::shows("Enemy"));
    CHECK_EQUAL(colourWith(someGang), 0xFF9A30U);
    CHECK(test::shows("Gang"));
    CHECK_EQUAL(colourWith(static_cast<PersonGroup>(0xb5a1d680)), 0x40E060U);
    CHECK_EQUAL(colourWith(someGang, "esp_colour=6\n"), 0xFF60C0U);
}

TEST(whoShootsAtThePlayerIsAnEnemy) {
    start("esp_people=1\nesp_names=1\n");
    putPerson(0, 0.0F, 10.0F);
    run(10);
    shoots[0] = true; /* they look north, away from the player */
    run(2);
    CHECK(test::shows("Civilian"));
    Entities::set(0, fake::forwardField, Position{.x = 0.0F, .y = -1.0F, .z = 0.0F});
    run(2);
    shoots[0] = false;
    run(2);
    CHECK(test::shows("Enemy"));
    CHECK_EQUAL(bars()[0].color, 0xFF4040U);
}

TEST(aVehicleSaysWhatItIsAndWhoSitsInIt) {
    static uint32_t riders[8];
    static uint8_t layout[0x40];
    static const void *data[4] = {layout, nullptr};
    start("esp_vehicles=1\nesp_vehicle_names=1\nesp_vehicle_distance=1\nesp_vehicle_riders=1\n");
    put(0, EntityKind::Vehicle, fake::playerPosition + Vec3{.y = 20.0F}, carModel);
    for (uint32_t &rider : riders) {
        rider = UINT32_MAX;
    }
    layout[0] = 4;
    test::put(values::vehicleLayout, 0);
    test::put(values::layoutSeats, 0);
    test::put(values::vehicleSeats, 0);
    test::put(addresses::vehicleData, +[](uint32_t) { return reinterpret_cast<uintptr_t>(data); });
    test::put(addresses::vehicleRiders, +[](uint32_t) { return reinterpret_cast<uintptr_t>(riders); });
    run(10);
    CHECK_EQUAL(bars().size(), 4U);
    CHECK(test::shows("Granger"));
    CHECK(test::shows("20 m  empty"));
    CHECK_EQUAL(bars()[0].color, 0xB0B8C4U);
    riders[0] = riders[2] = 5;
    run(130);
    CHECK(test::shows("2 inside"));
    CHECK_EQUAL(bars()[0].color, 0x40D8E8U);
}

TEST(wallsHideWhoIsNotInView) {
    start("esp_people=1\nesp_only_seen=1\n");
    putPerson(0, 0.0F, 10.0F);
    isWall = true;
    run(60);
    CHECK_EQUAL(bars().size(), 0U);
    CHECK(rays <= 3);
    isWall = false;
    run(20);
    CHECK_EQUAL(bars().size(), 4U);
    isWall = true;
    run(60);
    CHECK_EQUAL(bars().size(), 0U);
}

TEST(whoIsBehindAWallCanBeDarker) {
    start("esp_people=1\nesp_dim_hidden=1\n");
    putPerson(0, 0.0F, 10.0F);
    run(20);
    CHECK_EQUAL(bars().size(), 4U);
    const uint32_t bright = bars()[0].color;
    isWall = true;
    run(60);
    CHECK_EQUAL(bars().size(), 4U);
    CHECK(bars()[0].color != bright);
    CHECK(rays <= 3 * 80);
}

TEST(aSkeletonHasALineForEachLimb) {
    start("esp_skeletons=1\n");
    putPerson(0, 0.0F, 6.0F);
    run(10);
    CHECK_EQUAL(bars().size(), 14U);
    start("esp_heads=1\n");
    putPerson(0, 0.0F, 6.0F);
    run(10);
    CHECK_EQUAL(bars().size(), 10U);
}

/* --- When nothing is drawn --------------------------------------------------------------------- */

TEST(aSceneATeleportAndALoadingScreenHaveNoMarks) {
    start("esp_people=1\n");
    putPerson(0, 0.0F, 10.0F);
    run(10);
    CHECK_EQUAL(bars().size(), 4U);
    isGameCamera = false;
    run();
    CHECK_EQUAL(bars().size(), 0U);
    isGameCamera = true;
    run(3);
    CHECK_EQUAL(bars().size(), 4U);
    test::game.loading = 1;
    run(3);
    CHECK_EQUAL(bars().size(), 0U);
    CHECK_EQUAL(questions, 0);
    test::game.loading = 0;
    run(60);
    CHECK_EQUAL(bars().size(), 4U);
}

TEST(marksKeepAwayFromTheOpenMenu) {
    start("esp_people=1\nesp_lines=1\n");
    putPerson(0, 0.0F, 10.0F);
    run(10);
    CHECK(menuBoxes().size() == 0);
    clearScreen();
    test::openMenu();
    run(4);
    CHECK_EQUAL(menuBoxes().size(), 1);
    const Box menu = menuBoxes()[0];
    CHECK(menu.width > 500.0F && menu.height > 500.0F);
    const auto touches = [&] {
        return std::ranges::any_of(bars(), [&](const Bar &bar) {
            if (bar.angle != 0.0F) {
                return false; /* a line, see below */
            }
            const float left = (bar.x - (bar.width / 2)) * stageWidth;
            const float top = (bar.y - (bar.height / 2)) * stageHeight;
            return left < menu.right() && left + (bar.width * stageWidth) > menu.x && top < menu.bottom() &&
                   top + (bar.height * stageHeight) > menu.y;
        });
    };
    uint32_t drawn = 0;
    for (float east = -8.0F; east < 8.0F; east += 0.5F) {
        putPerson(0, east, 10.0F);
        run(4);
        CHECK(!touches());
        drawn += bars().empty() ? 0 : 1;
    }
    CHECK(drawn > 5U && drawn < 32U);
}

/* The game sometimes does not call the menu in a frame, and has emptied the list by then. */
TEST(aFrameWithoutTheMenuKeepsTheMarks) {
    start("esp_people=1\n");
    putPerson(0, 0.0F, 10.0F);
    run(10);
    const auto renderOnly = [] {
        test::game.frameIndex++;
        fake::drawList().count = 0;
        test::game.hud->render(1);
        return bars().size();
    };
    test::game.hud->render(1); /* twice in one frame adds nothing */
    CHECK_EQUAL(bars().size(), 4U);
    CHECK_EQUAL(renderOnly(), 4U);
    test::game.hud->render(1);
    CHECK_EQUAL(bars().size(), 4U);
    renderOnly();
    CHECK_EQUAL(renderOnly(), 0U); /* as in the pause menu */
    run();
    CHECK_EQUAL(bars().size(), 4U);
    /* Somebody who moves is not drawn at two places. */
    putPerson(0, 3.0F, 10.0F);
    run();
    CHECK_EQUAL(bars().size(), 4U);
}

TEST(turningEverythingOffEndsTheMarksAndKeepsTheChoice) {
    start("esp_people=1\n");
    putPerson(0, 0.0F, 10.0F);
    run(10);
    test::openMenu();
    CHECK(test::choose("Turn everything off"));
    test::press(test::openCombo);
    run(3);
    CHECK_EQUAL(bars().size(), 0U);
    CHECK(test::game.saved.find("esp_people=1") != std::string::npos);
    CHECK(test::game.saved.find("esp=1") == std::string::npos);
}

/* --- What it costs ----------------------------------------------------------------------------- */

TEST(aCrowdStaysBelowTheLimits) {
    start("esp_people=1\nesp_skeletons=1\nesp_heads=1\nesp_names=2\nesp_health=1\nesp_distance=1\nesp_lines=1\n"
          "esp_animals=1\nesp_dead=1\nesp_in_vehicles=1\nesp_only_seen=1\n"
          "esp_most=32\nesp_range=300\n");
    for (int32_t i = 0; i < crowd; i++) {
        putPerson(i, static_cast<float>((i % 10) - 5) * 0.8F, 8.0F + static_cast<float>(i / 10));
    }
    int32_t mostNatives = 0;
    int32_t mostRays = 0;
    size_t mostBars = 0;
    int64_t sum = 0;
    for (int32_t i = 0; i < 300; i++) {
        run();
        mostNatives = std::max(mostNatives, natives_);
        mostRays = std::max(mostRays, rays);
        mostBars = std::max(mostBars, bars().size());
        sum += natives_;
    }
    std::printf("    ESP with %d people and everything on: at most %d natives, of them %zu bars, in a frame, %d natives on "
                "average, %d marked, %d left out\n",
                crowd, mostNatives, mostBars, static_cast<int32_t>(sum / 300), espCost.marked, espCost.leftOut);
    CHECK(mostBars <= 280U);
    CHECK(mostBars > 200U);
    CHECK(mostRays <= 3);
    CHECK(mostNatives < 700);
    CHECK(espCost.marked >= 8);
    /* The nearest are there, the farthest are left out. The game's own bars keep their room. */
    camera.late = {.x = 0.6F}; /* now the game is asked about each place */
    mostNatives = 0;
    for (int32_t i = 0; i < 60; i++) {
        run();
        mostNatives = std::max(mostNatives, natives_);
    }
    std::printf("    ESP while the camera moves quickly: at most %d natives in a frame\n", mostNatives);
    CHECK(mostNatives < 900);
    othersDrew = 200;
    run();
    CHECK(fake::drawList().count <= 320U);
    CHECK(fake::drawList().count > 280U);
    othersDrew = 390;
    run();
    CHECK_EQUAL(fake::drawList().count, 390U);

    /* Boxes alone reach everybody who may be marked. */
    start("esp_people=1\nesp_most=32\nesp_range=300\n");
    for (int32_t i = 0; i < crowd; i++) {
        putPerson(i, static_cast<float>((i % 10) - 5) * 0.8F, 8.0F + static_cast<float>(i / 10));
    }
    mostNatives = 0;
    run(20); /* until everybody is known */
    for (int32_t i = 0; i < 300; i++) {
        run();
        mostNatives = std::max(mostNatives, natives_);
    }
    std::printf("    ESP with only boxes: at most %d natives in a frame\n", mostNatives);
    CHECK_EQUAL(bars().size(), 32U * 4U);
    CHECK_EQUAL(espCost.leftOut, 16); /* of the 48 nearest */
}

TEST(theNamesLeaveRoomForTheOverlay) {
    start("esp_people=1\nesp_names=1\nfps=1\nesp_range=300\n");
    for (int32_t i = 0; i < 20; i++) {
        putPerson(i, static_cast<float>((i % 10) - 5), 10.0F);
    }
    run(20);
    CHECK(test::shows(" FPS<"));
    size_t names = 0;
    for (size_t at = fakeGfx.text.find("Civilian"); at != std::string::npos; at = fakeGfx.text.find("Civilian", at + 1)) {
        names++;
    }
    CHECK_EQUAL(names, 8U);
}
