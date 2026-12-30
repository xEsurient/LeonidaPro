#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_gfx.hpp"
#include "fake_natives.hpp"
#include "game.hpp"

#include "core/host.hpp"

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

constexpr size_t colorField = 0x2c; /* of a drawing */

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
    Drawing drawing = {};
    DrawnBar{.left = bar.x - (bar.width / 2), .top = bar.y - (bar.height / 2), .right = bar.x + (bar.width / 2),
             .bottom = bar.y + (bar.height / 2), .angle = bar.angle}
        .putInto(drawing);
    std::memcpy(reinterpret_cast<uint8_t *>(&drawing) + colorField, &bar.color, sizeof bar.color);
    std::memcpy(&list.drawings[list.count++], &drawing, sizeof drawing);
}

std::vector<Bar> bars() {
    std::vector<Bar> all;
    for (uint32_t i = 0; i < fake::drawList().count; i++) {
        Drawing drawing;
        std::memcpy(&drawing, &fake::drawList().drawings[i], sizeof drawing);
        const DrawnBar place = DrawnBar::of(drawing);
        Bar bar = {.x = (place.left + place.right) / 2, .y = (place.top + place.bottom) / 2, .width = place.right - place.left,
                   .height = place.bottom - place.top, .angle = place.angle};
        std::memcpy(&bar.color, reinterpret_cast<const uint8_t *>(&drawing) + colorField, sizeof bar.color);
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
    /* Somebody who walks: right, ahead and up, in the order of the names. */
    test::put(menu::natives::entityBonePosition, +[](NativeContext *context) {
        static constexpr Vec3 places[] = {
            {.y = 0.02F, .z = 0.62F},                    {.z = 0.5F},
            {.z = -0.05F},                               {.x = -0.18F, .z = 0.45F},
            {.x = -0.24F, .y = -0.08F, .z = 0.18F},      {.x = -0.26F, .y = 0.02F, .z = -0.04F},
            {.x = 0.18F, .z = 0.45F},                    {.x = 0.27F, .y = 0.06F, .z = 0.2F},
            {.x = 0.2F, .y = 0.2F, .z = 0.0F},           {.x = -0.09F, .z = -0.08F},
            {.x = -0.12F, .y = 0.12F, .z = -0.48F},      {.x = -0.1F, .z = -0.92F},
            {.x = 0.09F, .z = -0.08F},                   {.x = 0.13F, .y = 0.06F, .z = -0.48F},
            {.x = 0.1F, .y = -0.15F, .z = -0.9F},
        };
        natives_++;
        const Vec3 place = places[context->args[2].i];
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

/* The position of the camera is of another frame than its picture: the picture tells where it really is. */
TEST(aMovingCameraIsStillRight) {
    for (const Vec3 &late : {Vec3{.x = 0.6F}, Vec3{.x = -0.4F, .y = 0.5F, .z = 0.2F}, Vec3{.y = -2.5F, .z = 1.0F}}) {
        for (const float field : {0.1F, 0.4F, 0.9F}) {
            start("esp=0\n");
            look(0.7F, -0.2F, 0.3F, field);
            camera.place = {.x = -4211.3F, .y = 3790.7F, .z = 42.0F};
            camera.late = late;
            Lens lens;
            for (int32_t i = 0; i < 6; i++) {
                questions = 0;
                CHECK(lens.update());
                CHECK(questions <= 16);
            }
            CHECK(lens.isExact());
            CHECK(lens.camera().distance(camera.place) < 0.05F);
            for (const float ahead : {3.0F, 12.0F, 90.0F}) {
                const Vec3 place = camera.place + (camera.forward * ahead) + (camera.right * (0.5F * ahead * field)) +
                                   (camera.up * (-0.3F * ahead * field));
                float x = 0.0F;
                float y = 0.0F;
                ScreenPoint point;
                CHECK(project(place, x, y) && lens.find(place, point));
                CHECK(std::abs(point.x - x) < 0.002F);
                CHECK(std::abs(point.y - y) < 0.002F);
            }
        }
    }
}

/* A picture that no camera makes: then the game is asked about each place. */
TEST(aBentPictureIsAskedAbout) {
    start("esp=0\n");
    test::put(menu::natives::screenPosition, +[](NativeContext *context) {
        screenPosition(context);
        float &x = *static_cast<float *>(context->args[2].p);
        x += 0.03F * std::sin(static_cast<float>(questions) * 2.3F);
    });
    Lens lens;
    CHECK(lens.update());
    CHECK(!lens.isExact());
    const int32_t before = questions;
    ScreenPoint point;
    CHECK(lens.find(camera.place + (camera.forward * 6.0F), point));
    CHECK_EQUAL(questions, before + 1);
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
    putPerson(0, 0.0F, 3.0F);
    run(10);
    CHECK(bars().size() >= 12U && bars().size() <= 14U);
    putPerson(0, 0.0F, 30.0F); /* joints in line share a bar */
    run(10);
    CHECK(bars().size() >= 6U && bars().size() <= 12U);
    start("esp_heads=1\n");
    putPerson(0, 0.0F, 6.0F);
    run(10);
    CHECK_EQUAL(bars().size(), 10U);
    putPerson(0, 0.0F, 16.0F);
    run(10);
    CHECK_EQUAL(bars().size(), 8U);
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

/* --- On the move ------------------------------------------------------------------------------- */

namespace {

/* The object of the game that makes `camera`, its last step after everything else in a frame. */
struct ViewMaker {
    static constexpr size_t viewField = 0x20;
    using Finish = void(void *camera);

    const void *functions;
    alignas(16) uint8_t unknown[viewField - 16];
    Vec3 right, forward, up, position;
    float unknown2[4];
    float fieldOfView;

    static inline Finish *table[26];

    static void finish(void *maker) {
        auto &self = *static_cast<ViewMaker *>(maker);
        self.right = camera.right;
        self.forward = camera.forward;
        self.up = camera.up;
        const int16_t square[] = {static_cast<int16_t>(camera.place.x / 32.0F), static_cast<int16_t>(camera.place.y / 32.0F)};
        self.position = camera.place - Vec3{.x = 32.0F * square[0], .y = 32.0F * square[1]};
        std::memcpy(&self.position.w, square, sizeof square);
        self.fieldOfView = 2.0F * std::atan(camera.field) * 180.0F / 3.14159265F;
    }

    [[nodiscard]] bool isNormal() const { return functions == table + 2; }
    void update() { static_cast<Finish *const *>(functions)[14](this); }
} maker;

void useMaker() {
    static const ViewMaker *pointer = &maker;
    ViewMaker::table[2 + 14] = ViewMaker::finish;
    maker.functions = ViewMaker::table + 2;
    test::put(menu::addresses::gameCamera, &pointer);
    test::put(menu::addresses::gameCameraClass, ViewMaker::table + 2);
    test::put(menu::values::gameCameraView, ViewMaker::viewField);
    run(8);
    maker.update();
    run();
    maker.update();
}

void turn(float heading, float pitch, const Vec3 &place) {
    const float field = camera.field;
    look(heading, pitch, 0.0F, field);
    camera.place = place;
}

/* What the player sees: the menu draws, the world moves, the camera follows. Returns what is drawn. */
template <typename Move> std::vector<Bar> picture(Move move) {
    run();
    move();
    maker.update();
    return bars();
}

/* The same picture as if it had been there for long. */
std::vector<Bar> still() {
    return picture([] {});
}

/* On the stage. A circle further away has fewer corners, and then the edges of all are compared. */
float farthest(const std::vector<Bar> &a, const std::vector<Bar> &b) {
    float most = a.empty() == b.empty() ? 0.0F : 10000.0F;
    for (size_t i = 0; i < a.size() && a.size() == b.size(); i++) {
        most = std::max({most, std::abs(a[i].x - b[i].x) * stageWidth, std::abs(a[i].y - b[i].y) * stageHeight});
    }
    for (const auto part : {&Bar::x, &Bar::y}) {
        if (!a.empty() && !b.empty()) {
            const auto [least, greatest] = std::ranges::minmax(a, {}, part);
            const auto [least2, greatest2] = std::ranges::minmax(b, {}, part);
            const float size = part == &Bar::x ? stageWidth : stageHeight;
            most = std::max({most, std::abs(least.*part - least2.*part) * size, std::abs(greatest.*part - greatest2.*part) * size});
        }
    }
    return most;
}

constexpr const char *everything = "esp_people=1\nesp_heads=1\nesp_skeletons=1\nesp_lines=1\nesp_health=1\n";

} // namespace

TEST(theMarksStayOnPeopleWhileThePlayerDrives) {
    for (const char *style : {everything, "esp_heads=1\n", "esp_people=1\nesp_lines=1\n"}) {
        start(style);
        putPerson(0, 3.0F, 22.0F);
        putPerson(1, -4.0F, 28.0F);
        useMaker();
        Vec3 place = camera.place;
        float heading = 0.0F;
        float without = 0.0F;
        for (const float metres : {0.9F, 0.9F, 1.8F, 0.4F, 1.2F, 0.0F, 0.0F, 0.9F}) { /* uneven frames, and a sudden stop */
            heading += metres * 0.01F;
            std::vector<Bar> before;
            const std::vector<Bar> seen = picture([&] {
                before = bars();
                place += Vec3{.y = metres};
                turn(heading, 0.0F, place);
            });
            const std::vector<Bar> right = still();
            CHECK(!right.empty());
            CHECK(farthest(seen, right) < 6.0F);
            without = std::max(without, farthest(before, right));
        }
        CHECK(without > 60.0F);
    }
}

TEST(theMarksGoAlongWithWhoMoves) {
    start(std::string(everything) + "esp_vehicles=1\n");
    putPerson(0, -2.0F, 15.0F);
    put(1, EntityKind::Vehicle, fake::playerPosition + Vec3{.x = 6.0F, .y = 40.0F}, carModel);
    useMaker();
    Vec3 place = camera.place;
    for (int32_t i = 0; i < 12; i++) {
        const auto step = static_cast<float>(i < 9 ? i : 9); /* both stop at the end */
        const std::vector<Bar> seen = picture([&] {
            place += Vec3{.y = 0.8F};
            turn(0.0F, 0.0F, place);
            putPerson(0, -2.0F + (step * 0.2F), 15.0F + (step * 0.8F));
            put(1, EntityKind::Vehicle, fake::playerPosition + Vec3{.x = 6.0F - step, .y = 40.0F}, carModel);
        });
        CHECK(farthest(seen, still()) < 10.0F); /* the edge of a car, whose shape changes a little as well */
    }
    /* A teleport of 60 m is no step. The next frame has them where they are. */
    const std::vector<Bar> before = still();
    const std::vector<Bar> seen = picture([&] { putPerson(0, 0.0F, 90.0F); });
    CHECK(farthest(seen, before) < 0.1F);
}

/* The game may answer from the picture before the last one. */
TEST(anOlderAnswerIsMadeUpForToo) {
    start("esp_people=1\nesp_heads=1\n");
    putPerson(0, 3.0F, 22.0F);
    useMaker();
    auto older = camera;
    Vec3 place = camera.place;
    for (int32_t i = 0; i < 8; i++) {
        const auto newest = camera;
        camera = older;
        clearScreen();
        run();
        older = newest;
        camera = newest;
        place += Vec3{.y = 0.9F};
        turn(static_cast<float>(i) * 0.01F, 0.0F, place);
        maker.update();
        const std::vector<Bar> seen = bars();
        const Vec3 person = fake::playerPosition + Vec3{.x = 3.0F, .y = 22.0F, .z = 0.7F};
        float x = 0.0F;
        float y = 0.0F;
        CHECK(project(person, x, y));
        float middle = 0.0F;
        for (size_t k = 4; k < seen.size(); k++) {
            middle += seen[k].x / static_cast<float>(seen.size() - 4);
        }
        if (i > 1) {
            CHECK(std::abs(middle - x) * stageWidth < 6.0F);
        }
    }
}

TEST(aCutTakesTheMarksAlongOrHidesThem) {
    start("esp_people=1\nesp_heads=1\nesp_lines=1\n");
    putPerson(0, 2.0F, 14.0F);
    useMaker();
    const Vec3 place = camera.place;
    const auto cutTo = [&](float heading, const Vec3 &to) { return picture([&] { turn(heading, 0.0F, to); }); };
    std::vector<Bar> seen = cutTo(0.6F, place + Vec3{.x = -6.0F, .y = -4.0F}); /* still in the picture */
    CHECK(farthest(seen, still()) < 25.0F);
    const auto isHidden = [](const std::vector<Bar> &all) {
        return std::ranges::all_of(all, [](const Bar &bar) { return bar.x < -1.0F && bar.y < -1.0F; });
    };
    seen = cutTo(3.1F, place); /* behind the camera now */
    CHECK(!seen.empty() && isHidden(seen));
    seen = cutTo(0.0F, place);
    CHECK(seen.empty()); /* it was not in the picture that the menu knew */
    run(10); /* it is found again */
    CHECK(still().size() > 9U);
    seen = cutTo(0.0F, place + Vec3{.y = 700.0F}); /* a teleport */
    CHECK(isHidden(seen));
}

TEST(whoStandsStillHasTheVerySameBars) {
    start(everything);
    putPerson(0, 1.0F, 9.0F);
    putPerson(1, -3.0F, 25.0F);
    useMaker();
    run();
    fake::DrawList before;
    std::memcpy(&before, &fake::drawList(), sizeof before);
    CHECK(before.count > 20U);
    maker.update();
    CHECK_EQUAL(std::memcmp(&before, &fake::drawList(), sizeof before), 0);
    maker.update(); /* twice in a frame */
    CHECK_EQUAL(std::memcmp(&before, &fake::drawList(), sizeof before), 0);
}

TEST(aZoomMakesTheMarksLarger) {
    start("esp_people=1\nesp_heads=1\n");
    putPerson(0, 1.0F, 20.0F);
    useMaker();
    const std::vector<Bar> seen = picture([] { camera.field = 0.3F; });
    CHECK(farthest(seen, still()) < 6.0F);
}

TEST(anotherCameraMovesNoMarks) {
    start("esp_people=1\nesp_heads=1\n");
    putPerson(0, 1.0F, 10.0F);
    useMaker();
    const Vec3 place = camera.place;
    const auto update = [&](float metres) { /* of the camera behind the player, while a film is shown from another place */
        const auto shown = camera;
        turn(1.5F, 0.0F, place + Vec3{.y = metres});
        maker.update();
        camera = shown;
    };
    for (int32_t i = 0; i < 4; i++) {
        run();
        update(static_cast<float>(i));
    }
    run();
    const std::vector<Bar> before = bars();
    CHECK(before.size() > 8U);
    update(9.0F);
    CHECK_EQUAL(farthest(before, bars()), 0.0F);
}

TEST(aMovedMarkKeepsAwayFromTheMenuAndIsNotDrawnTwice) {
    start("esp_people=1\nesp_lines=1\n");
    putPerson(0, 0.0F, 10.0F);
    useMaker();
    clearScreen();
    test::openMenu();
    run(4);
    const Box menu = menuBoxes()[0];
    int32_t hidden = 0;
    for (float heading = -1.0F; heading < 1.0F; heading += 0.07F) {
        const std::vector<Bar> seen = picture([&] { turn(heading, 0.0F, camera.place); });
        for (const Bar &bar : seen) {
            hidden += bar.x < -1.0F ? 1 : 0;
            CHECK(bar.angle != 0.0F || bar.x * stageWidth < menu.x || bar.x * stageWidth > menu.right() ||
                  bar.y * stageHeight < menu.y || bar.y * stageHeight > menu.bottom());
        }
    }
    CHECK(hidden > 0);
    turn(0.6F, 0.0F, camera.place);
    test::press(test::openCombo);
    turn(0.0F, 0.0F, camera.place);
    run(3);
    maker.update();
    const std::vector<Bar> seen = picture([&] { turn(0.05F, 0.0F, camera.place); });
    test::game.hud->render(1);
    CHECK_EQUAL(bars().size(), seen.size());
    test::game.frameIndex++; /* a frame without the menu has what was shown last */
    fake::drawList().count = 0;
    test::game.hud->render(1);
    CHECK_EQUAL(farthest(bars(), seen), 0.0F);
    maker.update();
    CHECK_EQUAL(farthest(bars(), seen), 0.0F);
}

TEST(theCameraIsOnlyWatchedForMarks) {
    start("esp_people=1\n");
    putPerson(0, 0.0F, 10.0F);
    useMaker();
    CHECK(!maker.isNormal());
    test::game.loading = 1;
    run(3);
    maker.update();
    test::game.loading = 0;
    run(60);
    CHECK(!maker.isNormal());
    test::openMenu();
    CHECK(test::choose("Turn everything off"));
    run(3);
    CHECK(maker.isNormal());
    test::press(test::openCombo);
}

TEST(theLogSaysHowOldThePictureOfTheAnswersIs) {
    start("esp_people=1\n");
    putPerson(0, 0.0F, 80.0F);
    useMaker();
    Vec3 place = camera.place;
    for (int32_t i = 0; i < 160; i++) {
        picture([&] {
            place += Vec3{.y = i % 40 < 20 ? 0.5F : -0.5F};
            turn(0.0F, 0.0F, place);
            putPerson(0, i % 2 == 0 ? 0.1F : 0.0F, 80.0F);
        });
    }
    std::string found;
    for (const auto &line : host()->shared->logLines) {
        found = std::string(line).find("camera on the move") != std::string::npos ? line : found;
    }
    std::printf("    %s\n", found.c_str());
    CHECK(found.find("150 frames: 50 cm each") != std::string::npos);
    CHECK(found.find("another camera: 150 0 0 0") != std::string::npos);
    CHECK(found.find("in time 149") != std::string::npos || found.find("in time 150") != std::string::npos);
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

    /* What somebody has on who only wants the usual things. */
    start("esp_people=1\nesp_skeletons=1\nesp_heads=1\nesp_health=1\nesp_names=1\nesp_range=300\n");
    for (int32_t i = 0; i < 16; i++) {
        putPerson(i, static_cast<float>((i % 8) - 4) * 1.5F, 8.0F + (static_cast<float>(i) * 1.5F));
        health[i] = i % 4 == 0 ? 150 : 200;
    }
    run(60);
    mostNatives = 0;
    sum = 0;
    for (int32_t i = 0; i < 300; i++) {
        run();
        mostNatives = std::max(mostNatives, natives_);
        sum += natives_;
    }
    std::printf("    ESP with 16 people, boxes, skeletons, heads, health and kinds: at most %d natives, %d on average, %zu bars, %d marked\n",
                mostNatives, static_cast<int32_t>(sum / 300), bars().size(), espCost.marked);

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

/* A slow game gets fewer marks, but only as long as that is what makes it slow. */
TEST(aSlowGameGetsFewerMarks) {
    constexpr uint64_t good = 33'333;
    constexpr uint64_t slow = 36'500;
    const auto begin = [] {
        start("esp_people=1\nesp_skeletons=1\nesp_heads=1\nesp_health=1\nesp_range=300\n");
        for (int32_t i = 0; i < 16; i++) {
            putPerson(i, static_cast<float>((i % 8) - 4) * 1.5F, 8.0F + (static_cast<float>(i) * 1.5F));
        }
        for (int32_t i = 0; i < 60; i++) {
            test::game.clock += good;
            run();
        }
        return bars().size();
    };
    const auto play = [](int32_t frames, size_t mostGood) {
        for (int32_t i = 0; i < frames; i++) {
            test::game.clock += bars().size() > mostGood ? slow : good;
            run();
        }
        return bars().size();
    };
    const size_t full = begin();
    CHECK(full > 180U);
    CHECK_EQUAL(play(600, 400), full);
    CHECK(play(300, 160) <= 150U);
    CHECK(play(600, 160) <= 150U);
    CHECK_EQUAL(play(1500, 400), full); /* and back when there is room again */

    begin();
    int32_t fewer = 0;
    for (int32_t i = 0; i < 1800; i++) {
        play(1, 0); /* slow, whatever is drawn */
        fewer += bars().size() < full ? 1 : 0;
    }
    CHECK(fewer > 0 && fewer <= 200);
}

TEST(theLogComparesTheStyles) {
    start("esp_people=1\n");
    putPerson(0, 0.0F, 10.0F);
    test::game.clock = 1;
    const auto linesLike = [](const std::string &part) {
        int32_t found = 0;
        for (const auto &line : host()->shared->logLines) {
            found += std::string(line).find(part) != std::string::npos ? 1 : 0;
        }
        return found;
    };
    for (int32_t i = 0; i < 1100; i++) {
        test::game.clock += 33'333;
        run();
    }
    CHECK_EQUAL(linesLike("people 100; ESP Boxes: 1 marks, 0 glow, 4 bars, 0 texts, "), 1);
    CHECK_EQUAL(linesLike(" us, drawn in 100 %"), 1);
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

/* --- The glow ---------------------------------------------------------------------------------- */

namespace {

constexpr uint32_t focusEffect = 0x0ccbb65b;
constexpr uint32_t glowEffect = 0x7cf6f87b;

template <typename T> void set(uint8_t *bytes, size_t place, const T &value) { std::memcpy(bytes + place, &value, sizeof value); }
template <typename T> T get(const uint8_t *bytes, size_t place) {
    T value;
    std::memcpy(&value, bytes + place, sizeof value);
    return value;
}

/* What the game draws each one with: something else, and the thing with the mask. */
struct DrawnWith {
    alignas(8) uint8_t head[0x40];
    alignas(8) uint8_t other[0x40];
    alignas(8) uint8_t mask[0x40];
    const uint8_t *things[2];
} drawnWith[crowd];

/* How things hang on each other, by the number of the entity. */
struct Attachment {
    uint8_t unknown[0x18];
    uintptr_t first;
    uintptr_t next;
    uint8_t unknown2[0x14c - 0x28];
    uint8_t isAttached;
};
static_assert(offsetof(Attachment, isAttached) == 0x14c);
Attachment attachments[crowd + 1];

int32_t maskWrites;
bool doMasksWork;
bool areMasksCounted;
bool plays[2]; /* Focus, and its copy */
uint8_t maskUsers[2]; /* the game, scripts */

uint32_t layersOf(int32_t slot) { return get<uint32_t>(drawnWith[slot].mask, 0x2c); }

/* As it is in the game on 01.003.001: seven layers and thirteen parts, in this order. */
constexpr uint32_t layerMasks[] = {6, 3, 1, 2, 7, 5, 4};
constexpr uint32_t partKinds[] = {5, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1, 3, 8};
constexpr uint32_t partPlaces[] = {0, 0, 1, 0, 1, 2, 2, 3, 4, 5, 6, 0, 0};
alignas(8) uint8_t layers[7 * 0x38];
alignas(8) uint8_t parts[13 * 0x80];
alignas(8) uint8_t effect[0x140];
struct {
    const void *effect;
    uint8_t unknown[0x28];
} effectRecords[2];
struct {
    const void *records;
    uint16_t size;
} effectTable;

void makeEffect() {
    std::memset(effect, 0, sizeof effect);
    for (size_t i = 0; i < 7; i++) {
        set(layers, (i * 0x38) + 0x8, layerMasks[i]);
        set(layers, (i * 0x38) + 0xd, static_cast<uint8_t>(i % 2));
        set(layers, (i * 0x38) + 0x10, 0xFF102030U + static_cast<uint32_t>(i));
        set(layers, (i * 0x38) + 0x14, 1.0F);
    }
    for (size_t i = 0; i < 13; i++) {
        set(parts, (i * 0x80) + 0x24, i == 2 ? 0.5F : 1.0F);
        set(parts, (i * 0x80) + 0x68, partPlaces[i]);
        set(parts, (i * 0x80) + 0x6c, partKinds[i]);
    }
    set(effect, 0, glowEffect);
    set(effect, 0x28, uint32_t{7});
    set(effect, 0x30, static_cast<const void *>(layers));
    set(effect, 0x11c, uint32_t{13});
    set(effect, 0x120, static_cast<const void *>(parts));
    effectRecords[0].effect = layers;
    effectRecords[1].effect = effect;
    effectTable = {.records = effectRecords, .size = 2};
}

bool isEffectAsBefore() {
    uint8_t shownLayers[sizeof layers];
    uint8_t shownParts[sizeof parts];
    std::memcpy(shownLayers, layers, sizeof layers);
    std::memcpy(shownParts, parts, sizeof parts);
    makeEffect();
    const bool isSame = std::memcmp(layers, shownLayers, sizeof layers) == 0 && std::memcmp(parts, shownParts, sizeof parts) == 0;
    std::memcpy(layers, shownLayers, sizeof layers);
    std::memcpy(parts, shownParts, sizeof parts);
    return isSame && !plays[1] && maskUsers[1] == 0;
}

/* What somebody is painted with, red in the lowest byte, or 0. */
uint32_t paintOf(int32_t slot) {
    for (uint32_t i = 0; i < 4; i++) {
        if (layersOf(slot) == 0xFFU << (i * 8U)) {
            for (size_t k = 0; k < 7; k++) {
                if (layerMasks[k] == i + 2) {
                    return get<uint32_t>(layers, (k * 0x38) + 0x10);
                }
            }
        }
    }
    return 0;
}

void giveDrawing(int32_t slot) {
    DrawnWith &drawing = drawnWith[slot];
    drawing = {};
    set(drawing.other, 0x10, uint32_t{21});
    set(drawing.mask, 0x10, uint32_t{9});
    drawing.things[0] = drawing.other;
    drawing.things[1] = drawing.mask;
    set(drawing.head, 0x1c, uint32_t{2});
    set(drawing.head, 0x20, static_cast<const void *>(drawing.things));
    set(drawing.head, 0x2d, uint8_t{1});
    Entities::set(slot, 0x28, static_cast<const void *>(drawing.head));
    attachments[slot + 1] = {};
}

void addGlowing(int32_t slot, float east, float north) {
    putPerson(slot, east, north);
    giveDrawing(slot);
}

void startGlow(const std::string &settings) {
    start("esp_style=1\n" + settings);
    makeEffect();
    maskWrites = 0;
    doMasksWork = areMasksCounted = true;
    plays[0] = plays[1] = false;
    maskUsers[0] = maskUsers[1] = 0;
    test::put(menu::addresses::pictureEffects, &effectTable);
    test::put(menu::addresses::entityMasksUsed, maskUsers);
    test::put(menu::natives::pictureEffectOn, +[](NativeContext *context) {
        natives_++;
        context->result[0].u = (context->args[0].u == focusEffect ? plays[0] : context->args[0].u == glowEffect && plays[1]) ? 1 : 0;
    });
    test::put(menu::natives::pictureEffectStart, +[](NativeContext *context) { plays[context->args[0].u == focusEffect ? 0 : 1] = true; });
    test::put(menu::natives::pictureEffectStop, +[](NativeContext *context) { plays[context->args[0].u == focusEffect ? 0 : 1] = false; });
    test::put(menu::natives::entityMasksOn, +[](NativeContext *) { maskUsers[1] = areMasksCounted ? 1 : 0; });
    test::put(menu::natives::entityMasksOff, +[](NativeContext *) { maskUsers[1] = 0; });
    test::put(menu::natives::entityOccluded, +[](NativeContext *context) {
        natives_++;
        context->result[0].u = isWall ? 1 : 0;
    });
    test::put(menu::addresses::entityMask, +[](uintptr_t object, const float *amounts, bool, float throughWalls) {
        const auto byteOf = [](float amount) { return static_cast<uint8_t>(std::min(amount, 1.0F) * 255.0F); };
        maskWrites++;
        for (int32_t slot = 0; slot < crowd && doMasksWork; slot++) {
            if (Entities::object(slot) == object) {
                for (size_t i = 0; i < 6; i++) {
                    set(drawnWith[slot].mask, i < 4 ? 0x2c + i : 0x18 + i, byteOf(amounts[i]));
                }
                set(drawnWith[slot].mask, 0x22, byteOf(throughWalls));
            }
        }
    });
    test::put(menu::addresses::entityAttachment, +[](uint32_t number) {
        return number <= crowd ? reinterpret_cast<uintptr_t>(&attachments[number]) : 0;
    });
}

} // namespace

TEST(peopleShineInsteadOfABox) {
    startGlow("esp_people=1\nesp_health=1\nesp_names=1\n");
    addGlowing(0, 0.0F, 10.0F);
    addGlowing(1, 2.0F, 10.0F);
    group[1] = PersonGroup::Police;
    run(12);
    CHECK_EQUAL(paintOf(0), 0xFFE5E5E5U);
    CHECK_EQUAL(paintOf(1), 0xFFFF5110U); /* the blue of the police */
    CHECK_EQUAL(bars().size(), 2U);       /* the health of both */
    CHECK_EQUAL(espCost.glowing, 2);
    CHECK(test::shows("Civilian"));
    CHECK(plays[1]);
    CHECK_EQUAL(maskWrites, 2); /* only once each */
    CHECK_EQUAL(get<float>(parts, 0x24), 0.0F); /* of the effect, only the colours */
    CHECK_EQUAL(get<float>(parts, (3 * 0x80) + 0x24), 0.0F);
    CHECK_EQUAL(get<float>(parts, (4 * 0x80) + 0x24), 1.0F);
}

TEST(theGlowGivesEverythingBack) {
    const auto end = [](void (*how)()) {
        startGlow("esp_people=1\n");
        addGlowing(0, 0.0F, 10.0F);
        set(drawnWith[0].mask, 0x2c, 0x01ff8000U); /* the game's own */
        run(12);
        CHECK_EQUAL(layersOf(0), 0xFFU);
        CHECK(espFeature.isBusy());
        how();
        run(4);
        CHECK(!espFeature.isBusy());
        CHECK(isEffectAsBefore());
        CHECK_EQUAL(layersOf(0), 0x01ff8000U);
        CHECK(plays[0] == false);
    };
    end([] { turnFeaturesOff(); });
    end([] { espFeature.stop(); });
    end([] { isGameCamera = false; });
}

/* The entities are gone by then, so nothing is written to them. */
TEST(aLoadingScreenEndsTheGlow) {
    startGlow("esp_people=1\n");
    addGlowing(0, 0.0F, 10.0F);
    run(12);
    const int32_t writes = maskWrites;
    test::game.loading = 1;
    run(4);
    CHECK(isEffectAsBefore());
    CHECK_EQUAL(maskWrites, writes);
    CHECK(!espFeature.isBusy());
}

TEST(theGlowRestsWhileTheGameUsesIt) {
    startGlow("esp_people=1\n");
    addGlowing(0, 0.0F, 10.0F);
    run(12);
    CHECK_EQUAL(bars().size(), 0U);
    plays[0] = true;
    run(4);
    CHECK(isEffectAsBefore());
    CHECK_EQUAL(layersOf(0), 0U);
    CHECK_EQUAL(bars().size(), 4U); /* a box meanwhile */
    plays[0] = false;
    maskUsers[0] = 4;
    run(4);
    CHECK_EQUAL(bars().size(), 4U);
    maskUsers[0] = 0;
    run(6);
    CHECK_EQUAL(bars().size(), 0U);
}

/* Four at once: whoever finds none gets a box, in the right colour. */
TEST(aFifthColourGetsABox) {
    startGlow("esp_people=1\nesp_animals=1\n");
    constexpr PersonGroup groups[] = {PersonGroup::None, PersonGroup::Police, PersonGroup::Player, someGang, PersonGroup::HatesPlayer};
    for (int32_t i = 0; i < 5; i++) {
        addGlowing(i, static_cast<float>(i) - 2.0F, 10.0F + static_cast<float>(i));
        group[i] = groups[i];
    }
    run(20);
    CHECK_EQUAL(espCost.glowing, 4);
    CHECK_EQUAL(bars().size(), 4U);
    CHECK_EQUAL(bars()[0].color, 0xFF4040U);
    CHECK_EQUAL(layersOf(4), 0U);
}

TEST(onlyWhoIsBehindAWallShines) {
    startGlow("esp_people=1\n");
    startGlow("esp_people=1\nesp_style=2\n");
    addGlowing(0, 0.0F, 10.0F);
    run(12);
    CHECK_EQUAL(layersOf(0), 0U);
    CHECK_EQUAL(bars().size(), 0U);
    isWall = true;
    run(8);
    CHECK_EQUAL(layersOf(0), 0xFFU);
    isWall = false;
    run(8);
    CHECK_EQUAL(layersOf(0), 0U);
}

TEST(whatSomebodyHoldsShinesToo) {
    startGlow("esp_people=1\n");
    addGlowing(0, 0.0F, 10.0F);
    put(1, EntityKind::Object, fake::playerPosition + Vec3{.y = -50.0F}, carModel);
    giveDrawing(1);
    put(2, EntityKind::Object, fake::playerPosition + Vec3{.y = -50.0F}, carModel);
    giveDrawing(2);
    attachments[1].first = Entities::object(1);
    attachments[2].isAttached = 1;
    attachments[2].next = Entities::object(2);
    run(12);
    CHECK_EQUAL(layersOf(1), 0xFFU);
    CHECK_EQUAL(layersOf(2), 0U); /* the game does not say that it hangs there */
    espFeature.stop();
    run(4);
    CHECK_EQUAL(layersOf(1), 0U);
}

/* Something there is not what we know: boxes, and no more tries. */
TEST(anotherGameGetsBoxes) {
    startGlow("esp_people=1\n");
    addGlowing(0, 0.0F, 10.0F);
    areMasksCounted = false;
    run(20);
    CHECK_EQUAL(maskWrites, 0);
    CHECK(isEffectAsBefore());
    CHECK_EQUAL(bars().size(), 4U);

    startGlow("esp_people=1\n");
    addGlowing(0, 0.0F, 10.0F);
    set(effect, 0x11c, uint32_t{40});
    run(20);
    CHECK_EQUAL(maskWrites, 0);
    CHECK(!plays[1] && maskUsers[1] == 0);
    CHECK_EQUAL(bars().size(), 4U);

    startGlow("esp_people=1\n");
    addGlowing(0, 0.0F, 10.0F);
    doMasksWork = false;
    run(80);
    CHECK_EQUAL(maskWrites, 40);
    CHECK(isEffectAsBefore());
    CHECK_EQUAL(bars().size(), 4U);
}

TEST(aGlowTakesNoBars) {
    const auto measure = [](const char *name, const char *settings) {
        startGlow(settings);
        for (int32_t i = 0; i < crowd; i++) {
            addGlowing(i, static_cast<float>((i % 10) - 5) * 0.8F, 8.0F + static_cast<float>(i / 10));
        }
        run(30);
        int32_t most = 0;
        int64_t sum = 0;
        for (int32_t i = 0; i < 300; i++) {
            run();
            most = std::max(most, natives_);
            sum += natives_;
        }
        std::printf("    ESP, %s: at most %d natives in a frame, %d on average, %zu bars, %d marked, %d of them glow\n", name, most,
                    static_cast<int32_t>(sum / 300), bars().size(), espCost.marked, espCost.glowing);
    };
    measure("glow, 100 people, 32 marks", "esp_people=1\nesp_most=32\nesp_range=300\n");
    CHECK_EQUAL(bars().size(), 0U);
    CHECK_EQUAL(espCost.glowing, 32);
    measure("glow behind walls, 100 people, 32 marks", "esp_people=1\nesp_style=2\nesp_most=32\nesp_range=300\n");
    measure("glow with health and names, 16 marks", "esp_people=1\nesp_health=1\nesp_names=1\nesp_range=300\n");
    CHECK_EQUAL(bars().size(), 16U);
    measure("boxes with health and names, 16 marks", "esp_people=1\nesp_style=0\nesp_health=1\nesp_names=1\nesp_range=300\n");
    CHECK_EQUAL(bars().size(), 80U);
}
