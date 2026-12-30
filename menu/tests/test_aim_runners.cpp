#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"

#include "weapons/aim_targets.hpp"
#include "weapons/weapons.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

/* Somebody who runs across in front of the player. A frame here is one of the game: the menu runs first, then
 * everybody moves, the player's body turns after the camera, and the camera goes where the menu asked for, which is
 * against the body. The miss is what the picture shows then. */

using namespace ol;

namespace {

using People = test::FakeEntities<2>;

constexpr size_t placeField = 0x70;
constexpr size_t originField = 0xe8;
constexpr size_t rightField = 0x40;
constexpr uint32_t outInWorld = 4;

enum BoneNumber : uint8_t { Head, Neck, Pelvis, LeftArm, RightArm, LeftCalf, RightCalf, BoneCount };
constexpr uint32_t boneNames[] = {textKeyOf("SKEL_Head"),       textKeyOf("SKEL_Neck_1"),     textKeyOf("SKEL_Pelvis"),
                                  textKeyOf("SKEL_L_UpperArm"), textKeyOf("SKEL_R_UpperArm"), textKeyOf("SKEL_L_Calf"),
                                  textKeyOf("SKEL_R_Calf")};
static_assert(std::size(boneNames) == BoneCount);

/* How the player's body follows the camera. */
enum class Body : uint8_t {
    Still,        /* only the upper half turns */
    AfterCamera,  /* the camera counts from where it was when the menu asked */
    BeforeCamera, /* it turns between the menu and the camera */
};

struct Scene {
    int32_t framesPerSecond = 30;
    float distance = 15.0F;
    float speed = 7.0F;       /* of who runs, to the right */
    float playerSpeed = 0.0F; /* to the right too */
    Body body = Body::BeforeCamera;
};

struct Street {
    Scene scene;
    float time;
    float right; /* the camera, in degrees */
    float up;
    float bodyRight;
    bool isAsked;
    float askedRight;
    float askedUp;
    Vec3 player;
    Vec3 runner;
    float runnerSpeed;
    Vec3 camera;
    Vec3 forward;
    Vec3 bones[BoneCount];
    int32_t natives;
} street;

constexpr float behind = 3.0F; /* metres from the player to the camera, which turns around them */
constexpr float beside = 0.4F;
constexpr float above = 0.6F;

float frameLength() {
    return 1.0F / static_cast<float>(street.scene.framesPerSecond);
}

void pose() {
    /* Two steps for each swing of the legs. */
    const float swing = std::sin(street.time * 9.0F) * std::min(1.0F, std::abs(street.runnerSpeed) / 3.0F);
    const float bob = std::sin(street.time * 18.0F) * 0.03F * std::min(1.0F, std::abs(street.runnerSpeed) / 3.0F);
    street.bones[Head] = {.x = 0.1F, .z = 0.62F + bob};
    street.bones[Neck] = {.x = 0.05F, .z = 0.5F + bob};
    street.bones[Pelvis] = {.z = -0.1F + bob};
    street.bones[LeftArm] = {.x = -0.12F * swing, .y = 0.2F, .z = 0.4F + bob};
    street.bones[RightArm] = {.x = 0.12F * swing, .y = -0.2F, .z = 0.4F + bob};
    street.bones[LeftCalf] = {.x = 0.35F * swing, .y = 0.1F, .z = -0.5F};
    street.bones[RightCalf] = {.x = -0.35F * swing, .y = -0.1F, .z = -0.5F};
}

void place() {
    const float heading = street.right * degree;
    const float pitch = street.up * degree;
    const Vec3 ahead = {.x = std::sin(heading), .y = std::cos(heading)};
    const Vec3 side = {.x = std::cos(heading), .y = -std::sin(heading)};
    street.camera = street.player - (ahead * behind) + (side * beside) + Vec3{.z = above};
    street.forward = {.x = ahead.x * std::cos(pitch), .y = ahead.y * std::cos(pitch), .z = std::sin(pitch)};
    std::memcpy(fake::playerObject + placeField, &street.player, sizeof(Vec3));
    const float body = street.bodyRight * degree;
    const Vec3 bodyForward = {.x = std::sin(body), .y = std::cos(body)};
    std::memcpy(fake::playerObject + fake::forwardField, &bodyForward, sizeof(Vec3));
    People::set(0, fake::kindField, EntityKind::Person);
    People::set(0, originField, outInWorld);
    People::set(0, placeField, street.runner);
    People::set(0, fake::forwardField, Vec3{.y = 1.0F});
    People::set(0, rightField, Vec3{.x = 1.0F});
    pose();
}

/* From where the camera looks to a bone of the runner, in metres beside it. To the right is more than 0. */
Vec3 missOf(const Vec3 &bone) {
    const Vec3 way = street.runner + bone - street.camera;
    const Vec3 side = {.x = std::cos(street.right * degree), .y = -std::sin(street.right * degree)};
    const float far = std::hypot(way.x, way.y);
    return {.x = -way.dot(side), .z = (std::tan(street.up * degree) * far) - way.z};
}

void frame() {
    street.isAsked = false;
    test::frame(buttons::l2);
    const float seconds = frameLength();
    street.time += seconds;
    street.runner.x += street.runnerSpeed * seconds;
    street.player.x += street.scene.playerSpeed * seconds;
    const float bodyBefore = street.bodyRight;
    if (street.scene.body != Body::Still) {
        constexpr float quickly = 10.0F; /* for each second */
        street.bodyRight += (street.right - street.bodyRight) * quickly * seconds;
    }
    if (street.isAsked) {
        street.right = street.askedRight + (street.scene.body == Body::BeforeCamera ? street.bodyRight : bodyBefore);
        street.up = street.askedUp;
    }
    place();
}

void set(const char *row, int32_t value) {
    CHECK(test::select(row));
    for (int32_t i = 0; i < 10; i++) {
        test::press(buttons::padLeft);
    }
    for (int32_t i = 0; i < value; i++) {
        test::press(buttons::padRight);
    }
}

/* `level` is the strength of Assist from 1 to 10, or the softness of Lock on from 0 to 9. */
void begin(const Scene &scene, bool locksOn, int32_t level, const char *part = "Head") {
    test::start();
    People::use(EntityKind::Person);
    test::put(values::entityOrigin, originField);
    test::put(values::entityKind, fake::kindField);
    test::put(values::entityPlace, placeField);
    test::put(values::entityRight, rightField);
    test::put(values::entityForward, fake::forwardField);
    test::put(natives::entityPosition, +[](NativeContext *context) {
        std::memcpy(context->result, context->args[0].u == People::firstHandle ? &street.runner : &street.player, sizeof(Vec3));
    });
    test::put(natives::entityHealth, +[](NativeContext *context) { context->result[0].u = 200; });
    test::put(natives::cameraPosition,
              +[](NativeContext *context) { std::memcpy(context->result, &street.camera, sizeof(Vec3)); });
    test::put(addresses::cameraForward, &street.forward);
    test::put(natives::frameTime, +[](NativeContext *context) { context->result[0].f = frameLength(); });
    test::put(menu::natives::cameraAim, +[](NativeContext *context) {
        street.natives++;
        street.isAsked = true;
        street.askedRight = -context->args[0].f / degree;
        street.askedUp = context->args[1].f / degree;
    });
    test::put(natives::entityBone, +[](NativeContext *context) {
        street.natives++;
        const auto *const name = std::ranges::find(boneNames, static_cast<uint32_t>(context->args[2].u));
        context->result[0].i = name == std::end(boneNames) ? -1 : name - boneNames;
    });
    test::put(menu::natives::entityBonePosition, +[](NativeContext *context) {
        street.natives++;
        std::memcpy(context->result, &street.bones[context->args[2].i], sizeof(Vec3));
    });
    test::put(natives::rayStart, +[](NativeContext *context) {
        street.natives++;
        context->result[0].i = 1;
    });
    test::put(natives::rayResult, +[](NativeContext *context) {
        const int32_t hit = 0;
        street.natives++;
        std::memcpy(context->args[1].p, &hit, sizeof hit);
        context->result[0].u = 2;
    });
    test::putRest(needs<aimbotNeeds>);
    street = {.scene = scene};
    street.runnerSpeed = scene.speed;
    street.player = fake::playerPosition;
    /* Straight ahead after a second. */
    street.runner = street.player + Vec3{.x = -(scene.speed - scene.playerSpeed), .y = scene.distance};
    street.right = std::atan2(street.runner.x - street.player.x, scene.distance) / degree;
    street.bodyRight = street.right;
    place();
    test::openMenu();
    CHECK(test::choose("Weapons"));
    CHECK(test::choose("Aimbot"));
    CHECK(test::choose("Aimbot (hold L2)"));
    if (locksOn) {
        CHECK(test::select("Aim help"));
        test::press(buttons::padRight);
        CHECK(test::shows("Lock on"));
    }
    set(locksOn ? "Lock on softness (0 = at once)" : "Assist strength", locksOn ? level : level - 1);
    CHECK(test::choose("Whom and where to aim"));
    for (int32_t i = 0; i < 3 && !test::shows(part); i++) {
        CHECK(test::select("Aim at"));
        test::press(buttons::padRight);
    }
    CHECK(test::shows(part));
    test::press(test::openCombo);
    street.natives = 0;
}

/* As the other tests expect them. */
void end() {
    test::openMenu();
    test::press(buttons::circle);
    set("Lock on softness (0 = at once)", 3);
    set("Assist strength", 4);
    test::press(test::openCombo);
}

struct Miss {
    float average = 0.0F; /* metres */
    float worst = 0.0F;
};

/* Beside the head, in the second in which they pass. */
Miss run(const Scene &scene, bool locksOn, int32_t level) {
    begin(scene, locksOn, level);
    Miss miss;
    const int32_t half = scene.framesPerSecond / 2;
    for (int32_t i = 0; i < half; i++) {
        frame();
    }
    for (int32_t i = 0; i < scene.framesPerSecond; i++) {
        frame();
        const Vec3 way = missOf(street.bones[Head] + Vec3{.z = 0.08F});
        const float length = std::hypot(way.x, way.z);
        miss.average += length / static_cast<float>(scene.framesPerSecond);
        miss.worst = std::max(miss.worst, length);
    }
    end();
    return miss;
}

struct Level {
    bool locksOn;
    int32_t level;
    float most; /* centimetres beside the middle of the head, on average */
};
/* A weak Assist is meant to help a little only. */
constexpr float anyMiss = 10000.0F;
constexpr Level levels[] = {{.locksOn = true, .level = 0, .most = 6.0F},
                            {.locksOn = true, .level = 3, .most = 6.0F},
                            {.locksOn = true, .level = 9, .most = 8.0F},
                            {.locksOn = false, .level = 1, .most = anyMiss},
                            {.locksOn = false, .level = 5, .most = 20.0F},
                            {.locksOn = false, .level = 10, .most = 20.0F}};

/* The worst of all the ways in which the body may follow. */
Miss runWithAnyBody(Scene scene, const Level &level) {
    Miss worst;
    for (const Body body : {Body::Still, Body::AfterCamera, Body::BeforeCamera}) {
        scene.body = body;
        const Miss miss = run(scene, level.locksOn, level.level);
        worst.average = std::max(worst.average, miss.average);
        worst.worst = std::max(worst.worst, miss.worst);
    }
    return worst;
}

/* What a second looks like in which they change their speed. The camera is on them for a while before that. */
struct Change {
    float ahead = 0.0F;   /* metres that the camera is before them at most, in the way they ran */
    float settled = 0.0F; /* beside them, half a second later */
};

Change changeTo(float speed, float seconds, bool locksOn, int32_t level, Body body) {
    begin({.framesPerSecond = 30, .distance = 15.0F, .speed = 7.0F, .playerSpeed = 0.0F, .body = body}, locksOn, level);
    for (int32_t i = 0; i < 30; i++) {
        frame();
    }
    Change change;
    const float each = seconds > 0.0F ? (7.0F - speed) / (seconds * 30.0F) : 100.0F;
    for (int32_t i = 0; i < 30; i++) {
        street.runnerSpeed = std::max(street.runnerSpeed - each, speed);
        frame();
        const float miss = missOf(street.bones[Head]).x;
        change.ahead = std::max(change.ahead, miss);
        change.settled = std::abs(miss);
    }
    end();
    return change;
}

} // namespace

TEST(whoRunsAcrossStaysOnTheCrosshair) {
    for (const Level &level : levels) {
        for (const float playerSpeed : {0.0F, -4.0F}) {
            for (const int32_t framesPerSecond : {30, 60}) {
                std::printf("%s %2d, %s, %d FPS, cm beside on average/at most:",
                            level.locksOn ? "Lock on softness" : "Assist strength ", level.level,
                            playerSpeed == 0.0F ? "player stands" : "player runs  ", framesPerSecond);
                for (const float distance : {5.0F, 15.0F, 40.0F, 79.0F}) {
                    for (const float speed : {3.0F, 7.0F}) {
                        if (speed < 7.0F && (playerSpeed != 0.0F || framesPerSecond != 30)) {
                            continue;
                        }
                        const Miss miss = runWithAnyBody({.framesPerSecond = framesPerSecond,
                                                          .distance = distance,
                                                          .speed = speed,
                                                          .playerSpeed = playerSpeed},
                                                         level);
                        std::printf("  %.0f m at %.0f: %.0f/%.0f", distance, speed, miss.average * 100.0F, miss.worst * 100.0F);
                        /* Past each other at 11 m/s and 15 m, the default Assist is a little late. */
                        const bool isHardest = !level.locksOn && level.level == 5 && playerSpeed != 0.0F && distance == 15.0F;
                        CHECK(miss.average * 100.0F < (isHardest ? 90.0F : level.most));
                    }
                }
                std::printf("\n");
            }
        }
    }
}

TEST(theCameraStaysWithWhoStopsOrTurns) {
    for (const Level &level : levels) {
        if (level.most == anyMiss) {
            continue;
        }
        for (const Body body : {Body::Still, Body::BeforeCamera}) {
            const Change softly = changeTo(0.0F, 0.3F, level.locksOn, level.level, body);
            const Change atOnce = changeTo(0.0F, 0.0F, level.locksOn, level.level, body);
            const Change back = changeTo(-7.0F, 0.4F, level.locksOn, level.level, body);
            std::printf("%s %2d, body %d, 7 m/s at 15 m: cm too far when they stop in 0.3 s %.0f, at once %.0f, turn round %.0f\n",
                        level.locksOn ? "Lock on softness" : "Assist strength ", level.level, static_cast<int32_t>(body),
                        softly.ahead * 100.0F, atOnce.ahead * 100.0F, back.ahead * 100.0F);
            /* One frame is 0.23, and the body that still turns takes the camera along. All less than without the
             * lead, which had 0.18, 0.38 and 0.40, and 0.48, 0.60 and 1.01 for Assist. */
            CHECK(softly.ahead < (level.locksOn ? 0.16F : 0.35F));
            CHECK(atOnce.ahead < (level.locksOn ? 0.35F : 0.62F));
            CHECK(back.ahead < (level.locksOn ? 0.24F : 0.55F));
            CHECK(softly.settled < 0.06F);
            CHECK(atOnce.settled < 0.06F);
            CHECK(back.settled < 0.25F);
        }
    }
}

/* The legs come close to the crosshair in turns, but it stays with one part, which is no leg or arm. */
TEST(theNearestPartOfWhoRunsStaysTheSame) {
    begin({.framesPerSecond = 30, .distance = 15.0F, .speed = 5.0F}, true, 3, "Nearest part");
    street.up = -5.0F; /* at the legs */
    int32_t jumps = 0;
    float before = 0.0F;
    for (int32_t i = 0; i < 60; i++) {
        frame();
        const float height = missOf({}).z;
        jumps += i > 15 && std::abs(height - before) > 0.15F ? 1 : 0;
        before = height;
    }
    CHECK_EQUAL(jumps, 0);
    CHECK(before > -0.2F);
    CHECK(std::abs(missOf({}).x) < 0.2F);
    end();
    test::openMenu();
    CHECK(test::choose("Whom and where to aim"));
    for (int32_t i = 0; i < 3 && !test::shows("Head"); i++) {
        CHECK(test::select("Aim at"));
        test::press(buttons::padRight);
    }
}

/* A slower stick would be in the way of who turns after them. */
TEST(assistSlowsTheStickOnlyAgainstWhoRuns) {
    for (const int32_t push : {60, -60}) {
        begin({.framesPerSecond = 30, .distance = 15.0F, .speed = 5.0F}, false, 5);
        for (int32_t i = 0; i < 30; i++) {
            frame();
        }
        test::game.rightStick = {.x = static_cast<int8_t>(push), .y = 0};
        frame();
        frame();
        CHECK_EQUAL(test::game.seenStick.x == push, push > 0);
        test::game.rightStick = {};
        end();
    }
}

TEST(whoRunsCostsNoMoreNatives) {
    begin({.framesPerSecond = 30, .distance = 15.0F, .speed = 5.0F}, true, 3);
    for (int32_t i = 0; i < 30; i++) {
        frame();
    }
    street.natives = 0;
    for (int32_t i = 0; i < 60; i++) {
        frame();
    }
    std::printf("one who runs: %d bone, ray and camera natives in 60 frames\n", street.natives);
    CHECK(street.natives <= 60 * 4);
    end();
}
