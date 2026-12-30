#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"

#include "common/fight.hpp"
#include "common/topple.hpp"
#include "weapons/aim_targets.hpp"
#include "weapons/weapons.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace ol;

namespace {

using Bullet = test::Recorded<menu::natives::bullet>;
using RayStart = test::Recorded<natives::rayStart>;
using Health = test::Recorded<natives::entityHealth>;
using Push = test::Recorded<natives::explosion>;
using Shooting = test::Recorded<menu::natives::pedShooting>;
using IsDown = test::Recorded<menu::natives::pedIsDown>;
using People = test::FakeEntities<4>;

Vec3 cameraForward;
constexpr Vec3 ahead = fake::playerPosition + Vec3{.y = 20.0F};
constexpr size_t placeField = 0x70;
constexpr size_t originField = 0xe8;
constexpr uint32_t outInWorld = 4;

bool isHidden;     /* a wall is in the way */
bool isGunBlocked; /* something is in the way of the gun, but not of the camera */
bool isDead[4];
Vec3 rayTo; /* where the last ray ends */

void rayResult(NativeContext *context) {
    const bool isFromGun = RayStart::argument<Vec3>(0).distance(fake::playerPosition) > 0.1F; /* not the camera */
    const int32_t hit = isHidden || (isGunBlocked && isFromGun) ? 1 : 0;
    std::memcpy(context->args[1].p, &hit, sizeof hit);
    std::memcpy(context->args[2].p, &fake::playerPosition, sizeof(Vec3));
    context->result[0].u = 2;
}

/* Everybody but the player stands ahead of them. */
void position(NativeContext *context) {
    const bool isPlayer = std::memcmp(context->args, &fake::player, sizeof fake::player) == 0;
    std::memcpy(context->result, isPlayer ? &fake::playerPosition : &ahead, sizeof ahead);
}

void addPerson(int32_t slot, const Vec3 &place) {
    People::set(slot, fake::kindField, EntityKind::Person);
    People::set(slot, placeField, place);
    People::set(slot, originField, outInWorld);
}

void openAimbot() {
    cameraForward = {.y = 1.0F};
    test::start();
    Bullet::use();
    RayStart::use();
    Health::use();
    Shooting::use();
    Push::use();
    IsDown::use();
    Health::result = 200;
    isHidden = false;
    isGunBlocked = false;
    People::use(EntityKind::Person);
    test::put(values::entityOrigin, originField);
    addPerson(0, ahead);
    std::memcpy(fake::playerObject + placeField, &fake::playerPosition, sizeof(Vec3)); /* where the camera is too */
    test::put(values::entityKind, fake::kindField);
    test::put(values::entityPlace, placeField);
    test::put(natives::entityPosition, position);
    test::put(natives::rayResult, rayResult);
    test::put(
        natives::cameraPosition,
        +[](NativeContext *context) { std::memcpy(context->result, &fake::playerPosition, sizeof(Vec3)); });
    test::put(addresses::cameraForward, &cameraForward);
    test::put(
        natives::pedCurrentWeapon, +[](NativeContext *context) {
            constexpr Weapon held = Weapon::Duke556;
            std::memcpy(context->args[2].p, &held, sizeof held);
        });
    test::putRest(needs<targetNeeds, Topple::needs>);
    test::openMenu();
    CHECK(test::choose("Weapons"));
    CHECK(test::choose("Aimbot"));
}

/* A shot of the player's own gun: the game shows its sign for one frame. */
void shoot() {
    Shooting::result = 0;
    test::frames(3);
    Shooting::result = 1;
    test::frame(buttons::l2);
    Shooting::result = 0;
}

/* The last lines of the log. */
bool isInLog(const char *text) {
    const SharedBlock &shared = *test::game.host.shared;
    return std::ranges::any_of(shared.logLines, [&](const char *line) { return std::strstr(line, text) != nullptr; });
}

void openSilentAim() {
    openAimbot();
    CHECK(test::choose("Silent aim (shots find the target)"));
}

/*
 * The camera of the game: it goes where the menu asks for, and only turns with the stick in frames without that.
 * Angles are in degrees, to the right and up. The player looks north.
 */
class Camera {
  public:
    static constexpr float stickSpeed = 120.0F; /* for each second */

    static void use(int32_t framesPerSecond) {
        right = 0.0F;
        up = 0.0F;
        requests = 0;
        fastest = 0.0F;
        upBefore = 0.0F;
        frameLength = 1.0F / static_cast<float>(framesPerSecond);
        look();
        test::put(natives::frameTime, +[](NativeContext *context) { context->result[0].f = frameLength; });
        test::put(menu::natives::cameraAim, request);
    }

    static void frame(uint32_t held = buttons::l2) {
        isAsked = false;
        test::frame(held);
        const float before = right;
        if (isAsked) {
            right = askedRight;
            up = askedUp;
            requests++;
            fastest = std::max(fastest, std::hypot(right - before, up - upBefore) / frameLength);
        } else {
            right += static_cast<float>(test::game.seenStick.x) / 128.0F * stickSpeed * frameLength;
            up -= static_cast<float>(test::game.seenStick.y) / 128.0F * stickSpeed * frameLength;
        }
        upBefore = up;
        look();
    }

    static void run(float seconds) {
        const auto frames = static_cast<int32_t>(std::lround(seconds / frameLength));
        for (int32_t i = 0; i < frames; i++) {
            frame();
        }
    }

    static inline float right;
    static inline float up;
    static inline int32_t requests; /* frames in which the menu turned it */
    static inline float fastest;    /* that the menu turned it */

  private:
    static void request(NativeContext *context) {
        isAsked = true;
        askedRight = -context->args[0].f / degree;
        askedUp = context->args[1].f / degree;
    }

    static void look() {
        const float flat = std::cos(up * degree);
        cameraForward = {
            .x = std::sin(right * degree) * flat,
            .y = std::cos(right * degree) * flat,
            .z = std::sin(up * degree),
        };
    }

    static inline bool isAsked;
    static inline float askedRight;
    static inline float askedUp;
    static inline float upBefore;
    static inline float frameLength;
};

/* 20 metres away, with the head this many degrees from the start of the camera. */
void addPersonAt(int32_t slot, float right, float up = 0.0F) {
    constexpr float distance = 20.0F;
    constexpr float toHead = 0.62F;
    addPerson(slot, fake::playerPosition + Vec3{
                                               .x = std::sin(right * degree) * distance,
                                               .y = std::cos(right * degree) * distance,
                                               .z = (std::tan(up * degree) * distance) - toHead,
                                           });
}

void startAiming(const char *help, int32_t framesPerSecond = 60) {
    openAimbot();
    People::use(EntityKind::Person);
    test::put(
        natives::entityHealth, +[](NativeContext *context) {
            const uint64_t slot = context->args[0].u - People::firstHandle;
            context->result[0].u = slot < 4 && isDead[slot] ? 0 : 200;
        });
    std::memset(isDead, 0, sizeof isDead);
    test::putRest(needs<aimbotNeeds>);
    CHECK(test::choose("Aimbot (hold L2)"));
    if (std::strcmp(help, "Lock on") == 0) {
        CHECK(test::select("Aim help"));
        test::press(buttons::padRight);
    }
    CHECK(test::shows(help));
    test::press(test::openCombo);
    Camera::use(framesPerSecond);
}

void push(int32_t x, int32_t y) {
    test::game.rightStick = {.x = static_cast<int8_t>(x), .y = static_cast<int8_t>(y)};
}

void flick(int32_t x, int32_t y) {
    push(x, y);
    Camera::run(0.1F);
    push(0, 0);
    Camera::run(0.7F);
}

bool isNear(float value, float wanted, float most = 0.3F) {
    return std::abs(value - wanted) < most;
}

} // namespace

TEST(assistPullsGentlyAndEndsAtTheSamePlace) {
    for (const int32_t framesPerSecond : {30, 60}) {
        startAiming("Assist", framesPerSecond);
        addPersonAt(0, 4.0F, 1.0F);
        Camera::run(0.1F);
        CHECK(Camera::right > 0.2F);
        CHECK(Camera::right < 2.0F);
        Camera::run(1.5F);
        CHECK(isNear(Camera::right, 4.0F));
        CHECK(isNear(Camera::up, 1.0F));
        CHECK(Camera::fastest < 30.5F); /* half of the full strength */
    }
}

TEST(assistTakesAsLongAtAnyFrameRate) {
    float after[2] = {};
    for (int32_t i = 0; i < 2; i++) {
        startAiming("Assist", 30 * (i + 1));
        addPersonAt(0, 5.0F);
        Camera::run(0.2F);
        after[i] = Camera::right;
    }
    CHECK(isNear(after[0], after[1], 0.4F));
}

TEST(assistNeverPullsAcrossTheScreen) {
    startAiming("Assist");
    addPersonAt(0, 9.0F);
    Camera::run(1.0F);
    CHECK_EQUAL(Camera::requests, 0);
}

TEST(theStickAlwaysWinsInAssist) {
    startAiming("Assist");
    addPersonAt(0, 2.0F);
    Camera::run(1.0F);
    CHECK(isNear(Camera::right, 2.0F));

    push(-60, 0);
    Camera::requests = 0;
    Camera::run(0.2F);
    CHECK_EQUAL(Camera::requests, 0);
    CHECK(Camera::right < -3.0F); /* a little slower than without anybody there */
    CHECK(Camera::right > 2.0F - (0.2F * Camera::stickSpeed * 60.0F / 128.0F));

    /* The pull comes back softly. */
    push(0, 0);
    Camera::fastest = 0.0F;
    Camera::run(0.05F);
    CHECK(Camera::fastest < 5.0F);
}

TEST(theStickIsOnlySlowerNearATarget) {
    startAiming("Assist");
    addPersonAt(0, 0.0F);
    Camera::run(0.2F);
    push(127, 0);
    Camera::frame();
    Camera::frame();
    CHECK(test::game.seenStick.x < 115);
    CHECK(test::game.seenStick.x > 80);
    Camera::run(0.5F);
    CHECK_EQUAL(test::game.seenStick.x, 127);
    push(0, 0);
}

TEST(assistFollowsWhoWalks) {
    startAiming("Assist");
    float place = 0.0F;
    for (int32_t i = 0; i < 120; i++) {
        addPersonAt(0, place);
        Camera::frame();
        place += 4.0F / 60.0F; /* degrees */
    }
    CHECK(isNear(Camera::right, place, 1.0F));
}

TEST(lockOnTurnsToTheTargetAndStays) {
    for (const int32_t framesPerSecond : {30, 60}) {
        startAiming("Lock on", framesPerSecond);
        addPersonAt(0, 12.0F, -3.0F);
        Camera::frame();
        CHECK(Camera::right > 0.0F);
        CHECK(Camera::right < 7.0F);
        Camera::run(0.8F);
        CHECK(isNear(Camera::right, 12.0F));
        CHECK(isNear(Camera::up, -3.0F));

        /* Nobody is on that side, so it stays. */
        flick(120, 0);
        CHECK(isNear(Camera::right, 12.0F));
    }
}

TEST(aFlickGoesToTheNextOnThatSide) {
    startAiming("Lock on");
    addPersonAt(0, 0.0F);
    addPersonAt(1, 8.0F);
    addPersonAt(2, 16.0F);
    addPersonAt(3, -8.0F, 6.0F);
    Camera::run(0.5F);
    CHECK(isNear(Camera::right, 0.0F));
    flick(120, 0);
    CHECK(isNear(Camera::right, 8.0F));
    flick(127, 20);
    CHECK(isNear(Camera::right, 16.0F));
    flick(-120, 0);
    CHECK(isNear(Camera::right, 8.0F));
    flick(-120, 0);
    CHECK(isNear(Camera::right, 0.0F));
    flick(0, -120); /* up */
    CHECK(isNear(Camera::right, -8.0F));
    CHECK(isNear(Camera::up, 6.0F));
    flick(0, 120);
    CHECK(isNear(Camera::right, 0.0F));
}

TEST(aHeldStickGoesOnAfterAPause) {
    startAiming("Lock on");
    addPersonAt(0, 0.0F);
    addPersonAt(1, 8.0F);
    addPersonAt(2, 16.0F);
    Camera::run(0.5F);
    push(120, 0);
    Camera::run(0.38F);
    CHECK(Camera::right < 8.5F);
    Camera::run(0.35F);
    CHECK(Camera::right > 12.0F);
    push(0, 0);
}

TEST(aStickThatWasPushedBeforeIsNoFlick) {
    startAiming("Lock on");
    addPersonAt(0, 0.0F);
    addPersonAt(1, 8.0F);
    push(120, 0);
    Camera::run(1.0F);
    CHECK(isNear(Camera::right, 0.0F));
    push(0, 0);
}

TEST(lockOnGoesToTheNextAfterADeath) {
    startAiming("Lock on");
    addPersonAt(0, 0.0F);
    addPersonAt(1, 8.0F);
    Camera::run(0.5F);
    isDead[0] = true;
    Camera::requests = 0;
    Camera::run(0.2F);
    CHECK_EQUAL(Camera::requests, 0);
    Camera::run(0.8F);
    CHECK(isNear(Camera::right, 8.0F));
}

TEST(lockOnCanWaitForTheStickAfterADeath) {
    startAiming("Lock on");
    test::openMenu();
    CHECK(test::choose("Lock on to the next after a kill"));
    test::press(test::openCombo);
    addPersonAt(0, 0.0F);
    addPersonAt(1, 8.0F);
    Camera::run(0.5F);
    isDead[0] = true;
    Camera::run(1.0F);
    CHECK(isNear(Camera::right, 0.0F));
    flick(120, 0);
    CHECK(isNear(Camera::right, 8.0F, 0.5F));
}

TEST(wallsAndDistanceLetGo) {
    for (const char *help : {"Assist", "Lock on"}) {
        startAiming(help);
        addPersonAt(0, 3.0F);
        Camera::run(1.0F);
        CHECK(isNear(Camera::right, 3.0F));

        isHidden = true;
        Camera::run(0.3F); /* only for a moment */
        addPersonAt(0, 2.0F);
        Camera::run(0.05F);
        CHECK(Camera::right < 2.99F);
        Camera::run(0.3F);
        Camera::requests = 0;
        Camera::run(0.5F);
        CHECK_EQUAL(Camera::requests, 0);

        isHidden = false;
        addPersonAt(0, 3.0F);
        Camera::run(1.0F);
        CHECK(isNear(Camera::right, 3.0F));
        addPerson(0, fake::playerPosition + Vec3{.y = 90.0F});
        Camera::run(0.2F);
        Camera::requests = 0;
        Camera::run(0.5F);
        CHECK_EQUAL(Camera::requests, 0);
    }
}

TEST(leavesThoseAloneWhomTheGunCannotHit) {
    for (const char *help : {"Assist", "Lock on"}) {
        startAiming(help);
        isGunBlocked = true;
        addPersonAt(0, 3.0F);
        Camera::run(0.5F);
        CHECK_EQUAL(Camera::requests, 0);
        isGunBlocked = false;
        Camera::run(1.0F);
        CHECK(isNear(Camera::right, 3.0F));
    }
}

TEST(nothingTurnsTheCameraWithoutL2) {
    startAiming("Lock on");
    addPersonAt(0, 3.0F);
    Camera::run(0.5F);
    Camera::requests = 0;
    push(100, 0);
    Camera::frame(0);
    Camera::frame(0);
    CHECK_EQUAL(Camera::requests, 0);
    CHECK_EQUAL(test::game.seenStick.x, 100);
    push(0, 0);
}

TEST(whoShootsAtThePlayerComesFirst) {
    startAiming("Lock on");
    addPersonAt(0, 4.0F);
    addPersonAt(1, -5.0F);
    test::put(
        menu::natives::pedGroup, +[](NativeContext *context) {
            constexpr uint64_t hatesPlayer = 0x4bad542c;
            context->result[0].u = context->args[0].u == People::firstHandle + 1 ? hatesPlayer : 0;
        });
    Camera::run(1.0F);
    CHECK(isNear(Camera::right, -5.0F));
}

TEST(shotsFindTheTarget) {
    openSilentAim();
    test::frame();
    CHECK_EQUAL(Bullet::count, 0);

    Shooting::result = 1;
    test::frame(buttons::l2);
    CHECK_EQUAL(Bullet::count, 1);
    CHECK_EQUAL(Bullet::args[6].u, static_cast<uint64_t>(Weapon::Duke556));
    CHECK(Bullet::argument<Vec3>(0).y < ahead.y);
    CHECK(Bullet::argument<Vec3>(2).y > ahead.y);
}

TEST(silentShotsCanOnlyKnockDown) {
    openSilentAim();
    CHECK(test::select("Silent shots"));
    test::press(buttons::padRight);
    Shooting::result = 1;
    test::frame(buttons::l2);
    CHECK_EQUAL(Bullet::count, 0);
    CHECK_EQUAL(Push::count, 1);
    CHECK(Push::argument<Vec3>(0).y < ahead.y);
    Shooting::result = 0;
    test::frames(12);
    CHECK_EQUAL(Push::count, 2); /* they still stand */
    IsDown::result = 1;
    test::frames(30);
    CHECK_EQUAL(Push::count, 2);
    test::press(buttons::padLeft);
}

TEST(shotsFindWhomTheGunCannotHit) {
    openSilentAim();
    isGunBlocked = true;
    Shooting::result = 1;
    test::frame(buttons::l2);
    CHECK_EQUAL(Bullet::count, 1);
}

TEST(shotsDoNotFindWhoIsBehindAWall) {
    openSilentAim();
    isHidden = true;
    Shooting::result = 1;
    test::frame(buttons::l2);
    CHECK_EQUAL(Bullet::count, 0);
}

TEST(helpsPassengersButNotDrivers) {
    using PedVehicle = test::Recorded<natives::pedVehicle>;
    using Seat = test::Recorded<menu::natives::pedSeat>;
    constexpr float slope = 10.0F * degree;
    constexpr int32_t vehicle = 3;
    startAiming("Lock on");
    PedVehicle::use();
    Seat::use();
    PedVehicle::result = People::firstHandle + vehicle;
    People::set(vehicle, fake::forwardField, Vec3{.y = std::cos(slope), .z = std::sin(slope)});
    People::set(vehicle, fake::kindField, EntityKind::Vehicle);
    addPersonAt(0, 0.0F);
    Seat::result = static_cast<uint64_t>(seats::driver);
    Camera::run(0.2F);
    CHECK_EQUAL(Camera::requests, 0);

    /* The game adds the slope that the vehicle stands on. */
    Seat::result = seats::passenger;
    Camera::frame();
    CHECK_EQUAL(Camera::requests, 1);
    CHECK(isNear(Camera::up, -10.0F));
}

TEST(aimSnapTurnsAtOnceAndThenLetsGo) {
    startAiming("Lock on");
    test::openMenu();
    CHECK(test::choose("Aimbot (hold L2)")); /* off */
    test::press(test::openCombo);
    test::openMenu();
    CHECK(test::choose("Aim snap"));
    test::press(test::openCombo);
    addPersonAt(0, 12.0F);
    Camera::run(0.5F);
    CHECK(isNear(Camera::right, 12.0F));
    CHECK(Camera::requests <= 6);
}

/* --- Shots as the console has them -------------------------------------------------------------- */

namespace {

/* What a bullet does to the one ahead, and what the menu does besides. */
struct Body {
    int32_t health = 200;
    int32_t hurtBy = 50; /* a bullet of the menu */
    bool canBeHurt = true;
    int32_t setTo = -1;  /* by the menu */
    bool bringsSign = false; /* a bullet of the menu does, one frame later, as it is the player's too */
    bool isSignNext = false;
} body;

void openAiming(bool knocksDown = false) {
    openSilentAim();
    body = {};
    test::put(natives::entityHealth, +[](NativeContext *context) { context->result[0].i = body.health; });
    test::put(menu::natives::entityVulnerable, +[](NativeContext *context) { context->result[0].u = body.canBeHurt; });
    test::put(natives::entitySetHealth, +[](NativeContext *context) { body.health = body.setTo = context->args[2].i; });
    test::put(menu::natives::bullet, +[](NativeContext *context) {
        Bullet::count++;
        std::memcpy(Bullet::args, context->args, sizeof(NativeSlot) * static_cast<size_t>(context->argumentCount));
        body.health -= body.hurtBy;
        body.isSignNext = body.bringsSign;
    });
    test::put(menu::natives::pedShooting, +[](NativeContext *context) {
        const bool isPlayer = context->args[0].u == fake::player.lo;
        context->result[0].u = Shooting::result != 0 || (isPlayer && body.isSignNext) ? 1 : 0;
        body.isSignNext = body.isSignNext && !isPlayer;
    });
    test::putRest(needs<Entity::velocityNeeds, natives::pedMaxHealth>);
    if (knocksDown) {
        CHECK(test::select("Silent shots"));
        test::press(buttons::padRight);
    }
    test::press(test::openCombo);
    test::frames(5);
}

void hold(uint32_t buttons, int32_t frames) {
    for (int32_t i = 0; i < frames; i++) {
        test::frame(buttons);
    }
}

} // namespace

/* The game takes its sign for a shot away before the menu gets to look. */
TEST(aPullOfTheTriggerCountsWhenTheGameShowsNoSign) {
    openAiming();
    hold(buttons::l2, 10);
    CHECK_EQUAL(Bullet::count, 0);
    hold(buttons::l2 | buttons::r2, 2);
    hold(buttons::l2, 20);
    CHECK_EQUAL(Bullet::count, 1);
    CHECK_EQUAL(body.health, 150);
    CHECK_EQUAL(body.setTo, -1);
    CHECK(isInLog("by the trigger"));
    CHECK(isInLog("health 200 before and 150 after"));

    /* An automatic gun goes on. */
    body.health = 5000;
    hold(buttons::l2 | buttons::r2, 60);
    CHECK(Bullet::count >= 5);
}

TEST(theTriggerAloneIsNoShotWhenNobodyAims) {
    openAiming();
    hold(buttons::r2, 60);
    CHECK_EQUAL(Bullet::count, 0);
}

/* The sign comes: then every shot counts once, however the trigger is held. */
TEST(aShotCountsOnceWhenTheGameShowsTheSign) {
    openAiming();
    hold(buttons::l2 | buttons::r2, 1);
    Shooting::result = 1;
    hold(buttons::l2 | buttons::r2, 1);
    Shooting::result = 0;
    hold(buttons::l2 | buttons::r2, 60);
    CHECK_EQUAL(Bullet::count, 1);
    hold(buttons::l2, 5);
    hold(buttons::l2 | buttons::r2, 30); /* nothing left in the gun */
    CHECK_EQUAL(Bullet::count, 1);
}

/* The bullet of the menu is one of the player too, so its sign must not bring the next one. */
TEST(theMenusOwnBulletBringsNoOther) {
    openAiming();
    body.bringsSign = true;
    body.hurtBy = 1;
    shoot();
    test::frames(60);
    CHECK_EQUAL(Bullet::count, 1);
}

/* After some shots without the sign there is nothing to wait for. */
TEST(thePullCountsAtOnceWhenTheSignNeverComes) {
    openAiming();
    body.health = 5000;
    for (int32_t i = 0; i < 3; i++) {
        hold(buttons::l2 | buttons::r2, 1);
        CHECK_EQUAL(Bullet::count, i); /* it waits for the sign */
        hold(buttons::l2, 20);
        CHECK_EQUAL(Bullet::count, i + 1);
    }
    hold(buttons::l2 | buttons::r2, 1);
    CHECK_EQUAL(Bullet::count, 4);
    hold(buttons::l2, 4);
    Shooting::result = 1; /* now it comes after all, for the same shot */
    hold(buttons::l2, 1);
    Shooting::result = 0;
    hold(buttons::l2, 10);
    CHECK_EQUAL(Bullet::count, 4);
    hold(buttons::l2 | buttons::r2, 30); /* so a pull without it is no shot */
    CHECK_EQUAL(Bullet::count, 4);
}

TEST(aSignThatStaysIsOneShot) {
    openAiming();
    test::put(
        natives::pedCurrentWeapon, +[](NativeContext *context) {
            constexpr Weapon held = Weapon::GirardiES9;
            std::memcpy(context->args[2].p, &held, sizeof held);
        });
    hold(buttons::l2, 5);
    Shooting::result = 1;
    hold(buttons::l2, 12);
    Shooting::result = 0;
    CHECK_EQUAL(Bullet::count, 1);
}

namespace {

/* The game's main script, for tasks that run after it. */
struct MainScript {
    const uintptr_t *functions;
    uint8_t rest[0x400];
} mainScript;
uintptr_t scriptWords[2 + 14];
const void *scriptList[16] = {&mainScript};
const void *scriptListAt = scriptList;

void runMainScript(void * /*script*/) {}

} // namespace

/* As on the console: when the controller is read, the sign is gone. */
TEST(aLookAfterTheScriptFindsTheSign) {
    openAiming();
    scriptWords[2 + 4] = reinterpret_cast<uintptr_t>(&runMainScript);
    mainScript.functions = &scriptWords[2];
    constexpr uint32_t number = 7;
    auto *const bytes = reinterpret_cast<uint8_t *>(&mainScript);
    std::memcpy(bytes + 0x350, &number, sizeof number);
    std::memcpy(bytes + 0x380, &scriptListAt, sizeof scriptListAt);
    bytes[0x34c] = 2;
    test::put(addresses::scriptThreads, &scriptListAt);
    test::put(addresses::scriptThreadClass, mainScript.functions);
    test::put(addresses::scriptRoutine, &runMainScript);
    const auto game = [](bool shoots) {
        test::frame(buttons::l2);
        Shooting::result = shoots ? 1 : 0;
        reinterpret_cast<void (*)(void *)>(mainScript.functions[4])(&mainScript);
        Shooting::result = 0;
    };
    for (int32_t i = 0; i < 20; i++) {
        game(false);
    }
    CHECK(doTasksFollowScript());
    CHECK_EQUAL(Bullet::count, 0);
    game(true);
    game(false);
    CHECK_EQUAL(Bullet::count, 1);
    for (int32_t i = 0; i < 20; i++) {
        game(false);
    }
    CHECK_EQUAL(Bullet::count, 1);
    CHECK(isInLog("by the sign"));
}

TEST(whoIsHurtOnlyALittleLosesTheRest) {
    openAiming();
    body.hurtBy = 1;
    shoot();
    test::frames(30);
    CHECK_EQUAL(body.health, 150);
    CHECK(isInLog("hurt only a little"));
}

TEST(aSniperRifleTakesMore) {
    openAiming();
    test::put(
        natives::pedCurrentWeapon, +[](NativeContext *context) {
            constexpr Weapon held = Weapon::FairviewFF50;
            std::memcpy(context->args[2].p, &held, sizeof held);
        });
    body.hurtBy = 0;
    shoot();
    test::frames(30);
    CHECK_EQUAL(body.health, 50);
}

TEST(noShotFindsAnybodyWithoutAiming) {
    openAiming();
    Shooting::result = 1;
    test::frame();
    Shooting::result = 0;
    test::frames(10);
    CHECK_EQUAL(Bullet::count, 0);
}

TEST(whoIsNotHurtByTheBulletLosesHealthAnotherWay) {
    openAiming();
    body.hurtBy = 0;
    shoot();
    test::frames(30);
    CHECK_EQUAL(body.health, 150);
    CHECK(isInLog("the health was lowered"));
    test::frames(60);
    CHECK_EQUAL(body.health, 150);
}

TEST(whomTheGameProtectsStaysUnhurt) {
    openAiming();
    body.hurtBy = 0;
    body.canBeHurt = false;
    shoot();
    test::frames(60);
    CHECK_EQUAL(body.setTo, -1);
}

TEST(whoStillStandsAfterTheJetsIsPushed) {
    openAiming(true);
    using Velocity = test::Recorded<natives::entitySetVelocity>;
    Velocity::use();
    shoot();
    test::frames(120);
    CHECK(Push::count >= 3);
    CHECK_EQUAL(Velocity::count, 1);
    CHECK(Velocity::argument<Vec3>(2).y > 1.0F);
    test::openMenu();
    CHECK(test::select("Silent shots"));
    test::press(buttons::padLeft);
}

/* --- Walls as the console has them ------------------------------------------------------------- */

namespace {

/* A wall halfway. Far from the player the game has only what stops bullets of a building, and a ray that goes through
 * glass also goes through some walls. */
struct Wall {
    bool isFar = false;
    bool isLikeGlass = false;
    bool isAbout = false; /* it is there */
    int32_t kind = 0;
    int64_t options = 0;
    float behind = 0.0F; /* what the ray met, in metres before its end; 0 for the middle */
    int32_t names = 0;   /* rays whose answer may name a building */
} wall;

void useWall(const Wall &with) {
    wall = with;
    test::put(natives::rayStart, +[](NativeContext *context) {
        std::memcpy(&wall.kind, &context->args[4], sizeof wall.kind);
        std::memcpy(&rayTo, &context->args[2], sizeof rayTo);
        wall.options = context->args[7].i;
        context->result[0].i = 1;
    });
    test::put(natives::rayResult, +[](NativeContext *context) {
        constexpr int32_t whatPeopleBumpInto = 0x1;
        constexpr int32_t whatStopsBullets = 0x1000;
        const bool isMet = wall.isAbout && (wall.kind & (wall.isFar ? whatStopsBullets : whatPeopleBumpInto)) != 0 &&
                           (!wall.isLikeGlass || wall.options == 0);
        const int32_t hit = isMet ? 1 : 0;
        const Vec3 place = wall.behind > 0.0F ? rayTo - Vec3{.y = wall.behind} : (fake::playerPosition + rayTo) * 0.5F;
        const Handle building = {.lo = 0x7777, .hi = 1};
        std::memcpy(context->args[1].p, &hit, sizeof hit);
        std::memcpy(context->args[2].p, &place, sizeof place);
        if (isMet && context->args[5].u == 0) {
            wall.names++;
            std::memcpy(context->args[4].p, &building, sizeof building);
        }
        context->result[0].u = 2;
    });
}

} // namespace

TEST(noWallIsMissed) {
    const Wall walls[] = {{.isFar = false}, {.isFar = true}, {.isLikeGlass = true}, {.isFar = true, .isLikeGlass = true},
                          {.behind = 0.4F}};
    for (const char *help : {"Assist", "Lock on"}) {
        for (Wall each : walls) {
            startAiming(help);
            useWall(each);
            addPersonAt(0, 3.0F);
            Camera::run(1.0F);
            CHECK(isNear(Camera::right, 3.0F)); /* nothing there yet */
            wall.isAbout = true;
            Camera::run(1.0F);
            addPersonAt(0, 5.0F);
            Camera::requests = 0;
            Camera::run(1.0F);
            CHECK_EQUAL(Camera::requests, 0);
            CHECK_EQUAL(wall.names, 0);
            Camera::frame(0);
            CHECK(isInLog("in the way"));
        }
    }
}

TEST(silentShotsMissNoWallEither) {
    for (const bool isFar : {false, true}) {
        openSilentAim();
        useWall({.isFar = isFar, .isLikeGlass = true, .isAbout = true});
        shoot();
        CHECK_EQUAL(Bullet::count, 0);
        CHECK(isInLog("no target that can be seen"));
        wall.isAbout = false;
        shoot();
        CHECK_EQUAL(Bullet::count, 1);
    }
}

/* --- Parts of somebody --------------------------------------------------------------------------- */

namespace {

/* Head, neck, pelvis, upper arms and calves, in metres above the middle and to the side. */
constexpr Vec3 bones[] = {{.z = 0.62F}, {.z = 0.5F}, {.z = -0.1F}, {.x = -0.2F, .z = 0.4F}, {.x = 0.2F, .z = 0.4F},
                          {.x = -0.1F, .z = -0.6F}, {.x = 0.1F, .z = -0.6F}};
constexpr uint32_t boneNames[] = {textKeyOf("SKEL_Head"),       textKeyOf("SKEL_Neck_1"),     textKeyOf("SKEL_Pelvis"),
                                  textKeyOf("SKEL_L_UpperArm"), textKeyOf("SKEL_R_UpperArm"), textKeyOf("SKEL_L_Calf"),
                                  textKeyOf("SKEL_R_Calf")};
float wallUpTo;   /* nothing can be seen below this height, in metres from the middle */
float wallDownTo; /* nor above this one */
Vec3 rayEnd;
int32_t rays;
int32_t boneNatives;

void useBones() {
    wallUpTo = -10.0F;
    wallDownTo = 10.0F;
    rays = boneNatives = 0;
    test::put(values::entityRight, 0x40);
    test::put(values::entityForward, fake::forwardField);
    test::put(natives::entityBone, +[](NativeContext *context) {
        boneNatives++;
        const auto *const name = std::ranges::find(boneNames, static_cast<uint32_t>(context->args[2].u));
        context->result[0].i = name == std::end(boneNames) ? -1 : name - boneNames;
    });
    test::put(menu::natives::entityBonePosition, +[](NativeContext *context) {
        boneNatives++;
        std::memcpy(context->result, &bones[context->args[2].i], sizeof(Vec3));
    });
    test::put(natives::rayStart, +[](NativeContext *context) {
        rays++;
        std::memcpy(&rayEnd, &context->args[2], sizeof rayEnd);
        context->result[0].i = 1;
    });
    test::put(natives::rayResult, +[](NativeContext *context) {
        const float height = rayEnd.z - fake::playerPosition.z;
        const int32_t hit = height < wallUpTo || height > wallDownTo ? 1 : 0;
        std::memcpy(context->args[1].p, &hit, sizeof hit);
        std::memcpy(context->args[2].p, &fake::playerPosition, sizeof(Vec3));
        context->result[0].u = 2;
    });
}

/* Their middle is at the height of the camera, so a height is an angle. */
void addWithBones(int32_t slot, float right) {
    addPerson(slot, fake::playerPosition + Vec3{.x = std::sin(right * degree) * 20.0F, .y = std::cos(right * degree) * 20.0F});
    People::set(slot, fake::forwardField, Vec3{.y = 1.0F});
    People::set(slot, 0x40, Vec3{.x = 1.0F});
}

float heightOnTarget() {
    return std::tan(Camera::up * degree) * 20.0F;
}

void startWithBones(const char *part) {
    startAiming("Lock on");
    useBones();
    test::openMenu();
    CHECK(test::choose("Whom and where to aim"));
    for (int32_t i = 0; i < 3 && !test::shows(part); i++) {
        CHECK(test::select("Aim at"));
        test::press(buttons::padRight);
    }
    CHECK(test::shows(part));
    test::press(test::openCombo);
    addWithBones(0, 3.0F);
}

} // namespace

TEST(aCoveredHeadMeansTheNearestPartUntilItIsFree) {
    startWithBones("Head");
    Camera::run(1.0F);
    CHECK(isNear(heightOnTarget(), 0.7F, 0.05F));
    wallDownTo = 0.45F; /* only the arms and what is below */
    Camera::run(1.0F);
    CHECK(isNear(heightOnTarget(), 0.4F, 0.05F));
    /* Free for a moment only: it does not jump. */
    wallDownTo = 10.0F;
    Camera::run(0.15F);
    wallDownTo = 0.45F;
    Camera::run(0.3F);
    CHECK(isNear(heightOnTarget(), 0.4F, 0.05F));
    wallDownTo = 10.0F;
    Camera::run(1.0F);
    CHECK(isNear(heightOnTarget(), 0.7F, 0.05F));
    CHECK(isNear(Camera::right, 3.0F));
}

TEST(theNearestPartIsAChoiceOfItsOwn) {
    startWithBones("Nearest part");
    Camera::up = -1.6F; /* near the legs */
    Camera::frame(0);
    Camera::run(1.0F);
    CHECK(isNear(heightOnTarget(), -0.6F, 0.05F));
    wallUpTo = -0.3F;
    Camera::run(1.0F);
    CHECK(isNear(heightOnTarget(), -0.1F, 0.05F));
}

TEST(nobodyBehindAWallUnlessThePlayerWantsIt) {
    startWithBones("Head");
    wallDownTo = -10.0F;
    Camera::run(1.0F);
    CHECK_EQUAL(Camera::requests, 0);
    CHECK(rays > 0);
    test::openMenu();
    CHECK(test::choose("Only who you can see"));
    test::press(test::openCombo);
    rays = 0;
    Camera::run(1.0F);
    CHECK_EQUAL(rays, 0);
    CHECK(isNear(heightOnTarget(), 0.7F, 0.05F));
}

/* Rays and bones cost the game time, so a crowd behind a wall must not ask for more of them. */
TEST(aCrowdCostsFewNativesPerFrame) {
    startWithBones("Head");
    for (int32_t i = 1; i < 4; i++) {
        addWithBones(i, static_cast<float>(i) * 4.0F);
    }
    for (const float wall : {10.0F, -10.0F}) {
        wallDownTo = wall;
        Camera::run(0.5F);
        int32_t mostRays = 0;
        int32_t mostBones = 0;
        for (int32_t i = 0; i < 60; i++) {
            rays = boneNatives = 0;
            Camera::frame();
            mostRays = std::max(mostRays, rays);
            mostBones = std::max(mostBones, boneNatives);
        }
        CHECK(mostRays <= 4);
        CHECK(mostBones <= (wall > 0.0F ? 12 : 40));
        std::printf("wall %d: at most %d rays and %d bone natives a frame\n", wall < 0.0F, mostRays, mostBones);
    }
}

TEST(aShotFindsThePartThatSticksOut) {
    openSilentAim();
    useBones();
    addWithBones(0, 0.0F);
    wallUpTo = 0.55F; /* the head only, and the shots go for the head */
    Shooting::result = 1;
    test::frame(buttons::l2);
    CHECK_EQUAL(Bullet::count, 1);
    wallUpTo = -10.0F;
    wallDownTo = -0.5F; /* the legs only */
    shoot();
    CHECK_EQUAL(Bullet::count, 2);
    CHECK(Bullet::argument<Vec3>(2).z < fake::playerPosition.z - 0.4F);
}

/* --- People in vehicles, and the vehicle itself ---------------------------------------------------- */

namespace {

/* Slot 0 is at the wheel of the car in slot 3, 20 metres ahead. The car looks north too, so its back is here. */
constexpr int32_t car = 3;
constexpr int32_t passenger = 1;
constexpr uint64_t groupOfPlayer = 0x6f0783f5;

enum class Around : uint8_t { Air, Glass, Metal };

struct Part {
    const char *name;
    Vec3 place;
};
/* In the order of the spots, and the numbers of the wheels. */
constexpr Part parts[] = {
    {.name = "wheel_lf", .place = {.x = -0.8F, .y = 1.4F, .z = -0.4F}},
    {.name = "wheel_rf", .place = {.x = 0.8F, .y = 1.4F, .z = -0.4F}},
    {.name = "wheel_lr", .place = {.x = -0.8F, .y = -1.4F, .z = -0.4F}},
    {.name = "wheel_rr", .place = {.x = 0.8F, .y = -1.4F, .z = -0.4F}},
    {.name = "engine", .place = {.y = 1.8F}},
    {.name = "petroltank", .place = {.x = -0.6F, .y = -1.5F}},
};
constexpr int32_t wheelNumbers[] = {0, 1, 4, 5};
constexpr int32_t engine = 4;
constexpr int32_t tank = 5;
constexpr float toTyre = 0.25F;

struct Car {
    Around around;       /* what is in front of the person */
    bool isBurst[6];     /* the tyres, by the game's numbers */
    bool isHidden[6];    /* the parts, behind a wall */
    bool canBurst;
    float engineHealth;
    float tankHealth;
    float speed;         /* metres per second */
    Vec3 place;
    float distance;
    uint64_t groups[4];
    int64_t options;     /* of the last ray */
    bool isCarIgnored;   /* by the last ray */
    bool isWallLikeGlass; /* rays through glass go through the walls */
    int32_t natives;     /* all that the game was asked about the car or a ray */
    int32_t rays;
} ride;

Handle rideOf(NativeContext *context) {
    const uint64_t slot = context->args[0].u - People::firstHandle;
    return slot < car && slot != 2 ? People::handle(car) : Handle{};
}

/* Which part of the car a ray goes for, or -1 for the person. */
int32_t partAt(const Vec3 &point) {
    const Vec3 local = point - ride.place;
    for (int32_t i = 0; i < 6; i++) {
        const Vec3 place = parts[i].place - Vec3{.z = i < engine ? toTyre : 0.0F};
        if (local.distance(place) < 0.05F) {
            return i;
        }
    }
    return -1;
}

void moveCar(const Vec3 &place) {
    ride.place = place;
    for (const int32_t slot : {0, car}) {
        People::set(slot, placeField, place);
        People::set(slot, fake::forwardField, Vec3{.y = 1.0F});
        People::set(slot, 0x40, Vec3{.x = 1.0F});
    }
    People::set(car, fake::kindField, EntityKind::Vehicle);
}

void startWithCar(const char *aim, const char *part = "Automatic") {
    startAiming("Lock on");
    useBones();
    ride = {.around = Around::Air, .isBurst = {}, .isHidden = {}, .canBurst = true, .engineHealth = 1.0F, .tankHealth = 1.0F,
            .speed = 15.0F, .place = {}, .distance = 30.0F, .groups = {}, .options = 0, .isCarIgnored = false, .isWallLikeGlass = false, .natives = 0, .rays = 0};
    test::put(natives::pedVehicle, +[](NativeContext *context) {
        const Handle handle = rideOf(context);
        std::memcpy(context->result, &handle, sizeof handle);
    });
    test::put(menu::natives::pedGroup, +[](NativeContext *context) {
        const uint64_t slot = context->args[0].u - People::firstHandle;
        context->result[0].u = slot < 4 ? ride.groups[slot] : groupOfPlayer;
    });
    test::put(natives::entityVelocity, +[](NativeContext *context) {
        ride.natives++;
        const Vec3 velocity = {.y = ride.speed};
        std::memcpy(context->result, &velocity, sizeof velocity);
    });
    test::put(menu::natives::vehicleTyreBurst, +[](NativeContext *context) {
        ride.natives++;
        CHECK_EQUAL(context->args[0].u, People::handle(car).lo);
        CHECK_EQUAL(context->args[3].u, 0);
        context->result[0].u = ride.isBurst[context->args[2].i] ? 1 : 0;
    });
    test::put(menu::natives::vehicleTyresCanBurst, +[](NativeContext *context) {
        ride.natives++;
        context->result[0].u = ride.canBurst ? 1 : 0;
    });
    test::put(menu::natives::vehicleEngineHealth, +[](NativeContext *context) {
        ride.natives++;
        context->result[0].f = ride.engineHealth;
    });
    test::put(menu::natives::vehicleTankHealth, +[](NativeContext *context) {
        ride.natives++;
        context->result[0].f = ride.tankHealth;
    });
    test::put(natives::entityBone, +[](NativeContext *context) {
        boneNatives++;
        const auto name = static_cast<uint32_t>(context->args[2].u);
        context->result[0].i = -1;
        if (context->args[0].u == People::handle(car).lo) {
            for (int32_t i = 0; i < 6; i++) {
                context->result[0].i = textKeyOf(parts[i].name) == name ? i : context->result[0].i;
            }
            return;
        }
        const auto *const bone = std::ranges::find(boneNames, name);
        context->result[0].i = bone == std::end(boneNames) ? -1 : bone - boneNames;
    });
    test::put(menu::natives::entityBonePosition, +[](NativeContext *context) {
        boneNatives++;
        const bool isCar = context->args[0].u == People::handle(car).lo;
        std::memcpy(context->result, isCar ? &parts[context->args[2].i].place : &bones[context->args[2].i], sizeof(Vec3));
    });
    test::put(natives::rayStart, +[](NativeContext *context) {
        ride.rays++;
        std::memcpy(&rayEnd, &context->args[2], sizeof rayEnd);
        ride.options = context->args[7].i;
        ride.isCarIgnored = context->args[5].u == People::handle(car).lo;
        context->result[0].i = 1;
    });
    test::put(natives::rayResult, +[](NativeContext *context) {
        const int32_t part = partAt(rayEnd);
        const float height = rayEnd.z - ride.place.z;
        const bool isWall = (part >= 0 ? ride.isHidden[part] : height < wallUpTo || height > wallDownTo) &&
                            !(ride.isWallLikeGlass && ride.options != 0);
        const bool isCar = !isWall && !ride.isCarIgnored && (part >= 0 || ride.around == Around::Metal ||
                                       (ride.around == Around::Glass && ride.options == 0));
        const int32_t hit = isWall || isCar ? 1 : 0;
        const Vec3 place = isCar ? rayEnd - Vec3{.y = part >= 0 ? 0.12F : 0.4F} : fake::playerPosition;
        const Handle entity = isCar ? People::handle(car) : Handle{};
        std::memcpy(context->args[1].p, &hit, sizeof hit);
        std::memcpy(context->args[2].p, &place, sizeof place);
        std::memcpy(context->args[4].p, &entity, sizeof entity);
        context->result[0].u = 2;
    });
    test::putRest(needs<aimbotNeeds, rideNeeds>);
    test::openMenu();
    CHECK(test::choose("Whom and where to aim"));
    for (int32_t i = 0; i < 3 && !test::shows(aim); i++) {
        CHECK(test::select("In vehicles, aim at"));
        test::press(buttons::padRight);
    }
    for (int32_t i = 0; i < 4 && !test::shows(part); i++) {
        CHECK(test::select("Part of the vehicle"));
        test::press(buttons::padRight);
    }
    CHECK(test::shows(aim));
    CHECK(test::shows(part));
    test::press(buttons::circle);
    test::press(test::openCombo);
    addPerson(0, {});
    Camera::use(60);
    Camera::right = 3.0F; /* not at any part of the car */
    moveCar(fake::playerPosition + Vec3{.y = ride.distance});
}

/* Whether the camera looks at a place in the car. */
bool looksAt(const Vec3 &local, float most = 0.12F) {
    const Vec3 way = ride.place + local - fake::playerPosition;
    const float length = way.y;
    return std::abs((std::tan(Camera::right * degree) * length) - way.x) < most &&
           std::abs((std::tan(Camera::up * degree) * std::hypot(way.x, way.y)) - way.z) < most;
}

bool looksAtPart(int32_t part) {
    return looksAt(parts[part].place - Vec3{.z = part < engine ? toTyre : 0.0F});
}

bool looksAtAnyTyre() {
    return looksAtPart(0) || looksAtPart(1) || looksAtPart(2) || looksAtPart(3);
}

constexpr Vec3 head = {.z = 0.7F};

} // namespace

TEST(seesPeopleThroughGlassButNotThroughMetal) {
    startWithCar("The person");
    ride.around = Around::Glass;
    Camera::run(1.0F);
    CHECK(looksAt(head));
    ride.around = Around::Metal;
    Camera::run(1.0F);
    Camera::requests = 0;
    Camera::run(0.5F);
    CHECK_EQUAL(Camera::requests, 0);
}

/* A ray through glass goes through that wall too. */
TEST(aWallBehindTheGlassIsAWall) {
    startWithCar("The person");
    ride.around = Around::Glass;
    ride.isWallLikeGlass = true;
    wallDownTo = -10.0F;
    Camera::run(1.0F);
    CHECK_EQUAL(Camera::requests, 0);
    wallDownTo = 10.0F;
    Camera::run(1.0F);
    CHECK(looksAt(head));
}

TEST(aimsAtWhatSticksOutOfTheVehicle) {
    startWithCar("The person");
    wallDownTo = 0.45F; /* the roof covers the head, the door the rest, and the window shows an arm */
    wallUpTo = 0.3F;
    Camera::run(1.5F);
    CHECK(looksAt({.x = -0.2F, .z = 0.4F}) || looksAt({.x = 0.2F, .z = 0.4F}));
}

TEST(theVehicleComesFirstOnlyWhenThePlayerWantsIt) {
    startWithCar("The person");
    Camera::run(1.0F);
    CHECK(looksAt(head));
    CHECK_EQUAL(ride.natives, 0);
    startWithCar("The vehicle first", "Tyres");
    Camera::run(1.0F);
    CHECK(looksAtAnyTyre());
}

TEST(aBurstTyreIsNoTargetAnyMore) {
    startWithCar("Only the vehicle", "Tyres");
    Camera::run(1.0F);
    for (int32_t shot = 0; shot < 4; shot++) {
        int32_t aimed = -1;
        for (int32_t i = 0; i < 4; i++) {
            aimed = looksAtPart(i) && !ride.isBurst[wheelNumbers[i]] ? i : aimed;
        }
        CHECK(aimed >= 0);
        ride.isBurst[wheelNumbers[aimed < 0 ? 0 : aimed]] = true;
        Camera::run(1.5F);
    }
    Camera::requests = 0;
    Camera::run(0.5F);
    CHECK_EQUAL(Camera::requests, 0); /* nothing is left */
}

TEST(aDeadEngineMeansThePeople) {
    startWithCar("The vehicle first", "Engine");
    Camera::run(1.0F);
    CHECK(looksAtPart(engine));
    ride.engineHealth = 0.0F;
    Camera::run(1.5F);
    CHECK(looksAt(head));
    startWithCar("Only the vehicle", "Engine");
    Camera::run(1.0F);
    CHECK(looksAtPart(engine));
    ride.engineHealth = 0.0F;
    Camera::run(0.5F);
    Camera::requests = 0;
    Camera::run(0.5F);
    CHECK_EQUAL(Camera::requests, 0);
}

TEST(aVehicleThatStandsMeansThePeopleUntilItDrivesAgain) {
    startWithCar("The vehicle first", "Tyres");
    Camera::run(1.0F);
    CHECK(looksAtAnyTyre());
    ride.speed = 0.5F;
    Camera::run(0.5F); /* for a moment only */
    CHECK(looksAtAnyTyre());
    Camera::run(2.0F);
    CHECK(looksAt(head));
    ride.speed = 2.5F; /* rolls: no jumping back and forth */
    Camera::run(2.0F);
    CHECK(looksAt(head));
    ride.speed = 12.0F;
    Camera::run(3.5F);
    CHECK(looksAtAnyTyre());
}

TEST(aHiddenVehicleMeansThePeopleUntilItCanBeSeen) {
    startWithCar("The vehicle first", "Tyres");
    Camera::run(1.0F);
    std::ranges::fill(ride.isHidden, true);
    Camera::run(3.0F);
    CHECK(looksAt(head));
    ride.isHidden[3] = false;
    Camera::run(4.0F);
    CHECK(looksAtPart(3));
}

TEST(theFuelTankIsForAFarVehicleOrWhoAsksForIt) {
    for (const float distance : {30.0F, 12.0F}) {
        startWithCar("Only the vehicle");
        moveCar(fake::playerPosition + Vec3{.y = distance});
        std::ranges::fill(ride.isHidden, true);
        ride.isHidden[tank] = false;
        Camera::run(3.0F);
        CHECK_EQUAL(looksAtPart(tank), distance > 20.0F);
    }
    startWithCar("Only the vehicle", "Fuel tank");
    moveCar(fake::playerPosition + Vec3{.y = 12.0F});
    Camera::run(1.5F);
    CHECK(looksAtPart(tank));
}

TEST(bulletproofTyresAreLeftAlone) {
    startWithCar("Only the vehicle");
    ride.canBurst = false;
    std::ranges::fill(ride.isHidden, true);
    ride.isHidden[0] = ride.isHidden[1] = ride.isHidden[engine] = false;
    Camera::run(2.0F);
    CHECK(looksAtPart(engine));
    startWithCar("The vehicle first", "Tyres");
    ride.canBurst = false;
    Camera::run(1.5F);
    CHECK(looksAt(head));
}

TEST(friendsAndTheirVehiclesAreNoTargets) {
    for (const char *aim : {"The person", "The vehicle first", "Only the vehicle"}) {
        startWithCar(aim);
        ride.groups[0] = groupOfPlayer; /* such as the hired driver */
        Camera::run(1.0F);
        CHECK_EQUAL(Camera::requests, 0);

        startWithCar(aim);
        addPerson(passenger, ride.place + Vec3{.x = 0.6F});
        ride.groups[passenger] = groupOfPlayer;
        Camera::run(1.5F);
        CHECK(!looksAtAnyTyre());
        CHECK(Camera::requests == 0 || !looksAtPart(engine));
        CHECK_EQUAL(looksAt(head), std::strcmp(aim, "Only the vehicle") != 0);
    }
}

TEST(thePlayersLastVehicleIsNoTarget) {
    startWithCar("Only the vehicle");
    test::put(natives::lastVehicle, +[](NativeContext *context) {
        const Handle handle = People::handle(car);
        std::memcpy(context->result, &handle, sizeof handle);
    });
    Camera::run(1.0F);
    CHECK_EQUAL(Camera::requests, 0);
}

TEST(emptyVehiclesAreNoTargets) {
    startWithCar("Only the vehicle");
    isDead[0] = true;
    Camera::run(1.0F);
    CHECK_EQUAL(Camera::requests, 0);
}

/* The picture shows the vehicle one step further than the menu sees it. */
TEST(aimsWhereAFastVehicleWillBe) {
    startWithCar("The vehicle first", "Engine");
    test::openMenu();
    CHECK(test::select("Lock on softness (0 = at once)"));
    for (int32_t i = 0; i < 3; i++) {
        test::press(buttons::padLeft);
    }
    test::press(test::openCombo);
    const Vec3 step = {.x = 0.4F}; /* 24 metres per second */
    for (int32_t i = 0; i < 40; i++) {
        moveCar(ride.place + step);
        Camera::frame();
    }
    CHECK(looksAt(parts[engine].place + step, 0.05F));
    for (int32_t i = 0; i < 3; i++) {
        Camera::frame(); /* it stands at once */
    }
    CHECK(looksAt(parts[engine].place, 0.05F));
    test::openMenu();
    for (int32_t i = 0; i < 3; i++) {
        test::press(buttons::padRight);
    }
}

TEST(silentShotsHitTheVehicleToo) {
    startWithCar("The vehicle first", "Tyres");
    test::openMenu();
    CHECK(test::choose("Aimbot (hold L2)"));
    CHECK(test::choose("Silent aim (shots find the target)"));
    test::press(test::openCombo);
    Bullet::count = 0;
    Shooting::result = 1;
    test::frame(buttons::l2);
    CHECK_EQUAL(Bullet::count, 1);
    const Vec3 end = Bullet::argument<Vec3>(2) - ride.place;
    CHECK(std::abs(std::abs(end.x) - 0.8F) < 0.1F);
    std::ranges::fill(ride.isBurst, true);
    shoot();
    CHECK_EQUAL(Bullet::count, 2);
    CHECK((Bullet::argument<Vec3>(2) - ride.place).z > 0.5F);
    ride.isBurst[4] = false;
    ride.speed = 0.0F;
    shoot();
    CHECK_EQUAL(Bullet::count, 3);
    CHECK((Bullet::argument<Vec3>(2) - ride.place).z > 0.5F);
}

TEST(aVehicleCostsFewNativesPerFrame) {
    for (const char *aim : {"The person", "The vehicle first", "Only the vehicle"}) {
        for (const bool isHiddenAway : {false, true}) {
            startWithCar(aim);
            addPerson(passenger, ride.place + Vec3{.x = 0.6F});
            std::ranges::fill(ride.isHidden, isHiddenAway);
            wallUpTo = isHiddenAway ? 10.0F : -10.0F;
            Camera::run(0.5F);
            int32_t most[3] = {};
            int32_t all = 0;
            for (int32_t i = 0; i < 60; i++) {
                ride.natives = ride.rays = boneNatives = 0;
                Camera::frame();
                most[0] = std::max(most[0], ride.rays);
                most[1] = std::max(most[1], boneNatives);
                most[2] = std::max(most[2], ride.natives);
                all += (ride.rays * 2) + boneNatives + ride.natives;
            }
            CHECK(most[0] <= 4);
            CHECK(most[2] <= 8);
            std::printf("%s, hidden %d: at most %d rays, %d bone and %d vehicle natives, %d on average\n", aim,
                        isHiddenAway, most[0], most[1], most[2], all / 60);
        }
    }
}

/* Whoever likes the player is spared, but the police only while the player has no stars, so they never are. */
TEST(whoLikesThePlayerIsNoTargetButThePoliceAre) {
    struct GroupInfo {
        uint8_t index;
        uint8_t opinions[15];
    };
    struct Pair {
        uint32_t name;
        GroupInfo *group;
    };
    struct List {
        Pair *pairs;
        uint32_t count;
    };
    static GroupInfo groups[3];
    static Pair pairs[3];
    static List list;
    constexpr uint32_t gang = 0x1234567;
    const auto police = static_cast<uint32_t>(PersonGroup::Police);
    for (const uint8_t opinion : {1, 2, 4}) {
        for (const uint32_t group : {gang, police}) {
            startWithCar("Only the vehicle");
            ride.groups[0] = group;
            groups[0] = {.index = 7, .opinions = {}};
            groups[1] = {.index = 1, .opinions = {}};
            groups[2] = {.index = 2, .opinions = {}};
            groups[1].opinions[7] = groups[2].opinions[7] = opinion;
            pairs[0] = {.name = gang, .group = &groups[1]};
            pairs[1] = {.name = groupOfPlayer, .group = &groups[0]};
            pairs[2] = {.name = police, .group = &groups[2]};
            list = {.pairs = pairs, .count = 3};
            test::put(menu::addresses::personGroups, &list);
            test::put(menu::values::groupIndex, offsetof(GroupInfo, index));
            test::put(menu::values::groupOpinions, offsetof(GroupInfo, opinions));
            Camera::run(1.0F);
            CHECK_EQUAL(Camera::requests > 0, group == police || opinion == 4);
        }
    }
}

/* A motorcycle has two wheels, and some boats have no part with a name at all. */
TEST(vehiclesWithFewPartsWorkToo) {
    static bool isBoat;
    for (const bool boat : {false, true}) {
        startWithCar("The vehicle first");
        isBoat = boat;
        test::put(natives::entityBone, +[](NativeContext *context) {
            const auto name = static_cast<uint32_t>(context->args[2].u);
            const bool isCar = context->args[0].u == People::handle(car).lo;
            context->result[0].i = -1;
            if (name == textKeyOf(isCar ? "wheel_lf" : "SKEL_Head") && !(isCar && isBoat)) {
                context->result[0].i = 0;
            } else if (isCar && !isBoat && name == textKeyOf("wheel_lr")) {
                context->result[0].i = 2;
            }
        });
        Camera::run(1.5F);
        CHECK(isBoat ? looksAt({}) : looksAtPart(0) || looksAtPart(2) || looksAt({}));
        ride.engineHealth = 0.0F;
        Camera::run(1.5F);
        CHECK(looksAt(head));
    }
}
