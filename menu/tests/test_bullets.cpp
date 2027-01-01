#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_gfx.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"

#include "player/moves.hpp"
#include "weapons/aim_targets.hpp"
#include "weapons/bullets.hpp"
#include "weapons/rockets.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cstring>
#include <map>
#include <vector>

/* What the bullets of the player do, the triggerbot, the laser sight and slow motion while aiming. */

using namespace ol;

namespace {

using Bullet = test::Recorded<menu::natives::bullet>;
using Shooting = test::Recorded<menu::natives::pedShooting>;
using KnockOut = test::Recorded<menu::natives::pedKnockOut>;
using IsAsleep = test::Recorded<menu::natives::pedIsKnockedOut>;
using Velocity = test::Recorded<natives::entitySetVelocity>;
using Blast = test::Recorded<natives::vehicleExplode>;
using Light = test::Recorded<menu::natives::light>;
using CanBeHurt = test::Recorded<menu::natives::entityVulnerable>;
using SetHealth = test::Recorded<natives::entitySetHealth>;
using Speed = test::Recorded<menu::natives::timeScale>;
using Things = test::FakeEntities<4>;

constexpr int32_t person = 0;
constexpr int32_t vehicle = 1;
constexpr int32_t rocket = 2;
constexpr int32_t stranger = 3; /* another rocket */
constexpr size_t placeField = 0x70;
constexpr size_t originField = 0xe8;
constexpr size_t numberField = 0x9c;
constexpr size_t archetypeField = 0x20;
constexpr size_t speciesField = 0x64;
constexpr uint32_t human = 0xf6a70676;
constexpr uint32_t outInWorld = (4U << 18U) | 4U;
constexpr uint32_t ofMission = (6U << 18U) | 4U;
constexpr uint32_t playerNumber = 77;
constexpr float sleepPower = 0.001F;

Vec3 cameraWay;
Vec3 hitPlace;
Handle hitEntity;
bool isWallBetween; /* only for rays that ask what stops bullets */
Weapon held;
int32_t health;
Handle played;
std::map<uint64_t, std::map<int32_t, float>> powers; /* of each person, for each kind of damage */
int32_t powerCalls;
int32_t rays;
RayKind rayKind;
alignas(8) uint8_t archetype[0x80];
uint8_t missionFlag;

/* What the game remembers of the hits of one person, as in its memory. */
struct Hit {
    uint8_t unknown[8];
    uintptr_t attacker;
    uint8_t unknown2[12];
    Weapon weapon;
    uint8_t unknown3[0x10];
    uint32_t time;
    float damage;
    uint8_t unknown4[0x20];
};
static_assert(sizeof(Hit) == 0x58);

struct HitList {
    Hit hits[10];
    int32_t count;
};
static_assert(offsetof(HitList, count) == 0x370);

struct History {
    uint64_t unknown;
    uintptr_t owner;
    const HitList *hits;
};

HitList hitLists[4];
History histories[4];

/* The newest is the last one. */
void addHit(int32_t slot, uint32_t time, float damage, uintptr_t attacker = reinterpret_cast<uintptr_t>(fake::playerObject),
            Weapon weapon = Weapon::Duke556) {
    HitList &list = hitLists[slot];
    list.hits[list.count++] = {
        .unknown = {}, .attacker = attacker, .unknown2 = {}, .weapon = weapon, .unknown3 = {}, .time = time, .damage = damage, .unknown4 = {}};
    histories[slot] = {.unknown = 0, .owner = Things::object(slot) | 0x1, .hits = &list};
}

void answerRay(NativeContext *context) {
    const bool isWall = isWallBetween && rayKind == RayKind::Shots;
    const bool isHit = isWall || hitPlace.y != 0.0F;
    const int32_t hit = isHit && (rayKind != RayKind::Shots || isWall) ? 1 : 0;
    const Vec3 end = isWall ? fake::playerPosition + Vec3{.y = 1.0F} : hitPlace;
    const Handle entity = isWall ? Handle{} : hitEntity;
    std::memcpy(context->args[1].p, &hit, sizeof hit);
    std::memcpy(context->args[2].p, &end, sizeof end);
    std::memcpy(context->args[4].p, &entity, sizeof entity);
    context->result[0].u = 2;
}

void place(NativeContext *context) {
    Handle handle;
    std::memcpy(&handle, context->args, sizeof handle);
    const bool isPlayer = handle == fake::player;
    std::memcpy(context->result, isPlayer ? &fake::playerPosition : &hitPlace, sizeof(Vec3));
}

void aimAtNothing() {
    hitPlace = {};
    hitEntity = {};
}

void aimAt(int32_t slot, float distance = 20.0F) {
    hitPlace = fake::playerPosition + Vec3{.y = distance};
    hitEntity = Things::handle(slot);
    Things::set(slot, placeField, hitPlace);
}

void openBullets(const char *page = "Bullets") {
    test::start();
    Bullet::use();
    Shooting::use();
    KnockOut::use();
    IsAsleep::use();
    Velocity::use();
    Blast::use();
    Light::use();
    Speed::use();
    CanBeHurt::use();
    CanBeHurt::result = 1;
    SetHealth::use();
    missionFlag = 0;
    test::put(menu::addresses::missionFlag, &missionFlag);
    std::memset(hitLists, 0, sizeof hitLists);
    std::memset(histories, 0, sizeof histories);
    test::put(menu::values::damageHits, offsetof(History, hits));
    test::put(menu::values::damageHitCount, offsetof(HitList, count));
    test::put(menu::addresses::damageHistory, +[](uint32_t number) {
        return number < 4 ? reinterpret_cast<uintptr_t>(&histories[number]) : uintptr_t{0};
    });
    cameraWay = {.y = 1.0F};
    isWallBetween = false;
    held = Weapon::Duke556;
    health = 200;
    played = fake::player;
    powers.clear();
    powerCalls = 0;
    rays = 0;
    Things::use(EntityKind::Person);
    test::put(values::entityOrigin, originField);
    test::put(values::entityKind, fake::kindField);
    test::put(values::entityPlace, placeField);
    test::put(values::entityId, numberField);
    test::put(values::entityArchetype, archetypeField);
    test::put(values::archetypeSpecies, speciesField);
    std::memcpy(archetype + speciesField, &human, sizeof human);
    std::memcpy(fake::playerObject + placeField, &fake::playerPosition, sizeof(Vec3));
    std::memcpy(fake::playerObject + numberField, &playerNumber, sizeof playerNumber);
    const EntityKind kinds[] = {EntityKind::Person, EntityKind::Vehicle, EntityKind::Object, EntityKind::Object};
    for (int32_t slot = 0; slot < 4; slot++) {
        Things::set(slot, fake::kindField, kinds[slot]);
        Things::set(slot, originField, outInWorld);
        Things::set(slot, numberField, static_cast<uint32_t>(slot));
        Things::set(slot, archetypeField, reinterpret_cast<uintptr_t>(archetype));
    }
    aimAt(person);
    test::put(natives::playerHandle, +[](NativeContext *context) { std::memcpy(context->result, &played, sizeof played); });
    test::put(natives::entityPosition, place);
    test::put(natives::rayStart, +[](NativeContext *context) {
        rays++;
        std::memcpy(&rayKind, &context->args[4], sizeof rayKind);
        context->result[0].u = 1;
    });
    test::put(natives::rayResult, answerRay);
    test::put(natives::entityHealth, +[](NativeContext *context) { context->result[0].i = health; });
    test::put(natives::cameraPosition,
              +[](NativeContext *context) { std::memcpy(context->result, &fake::playerPosition, sizeof(Vec3)); });
    test::put(addresses::cameraForward, &cameraWay);
    test::put(natives::pedCurrentWeapon, +[](NativeContext *context) { std::memcpy(context->args[2].p, &held, sizeof held); });
    test::put(menu::natives::pedDamageDoneScale, +[](NativeContext *context) {
        powerCalls++;
        powers[context->args[0].u][context->args[2].i] = context->args[3].f;
    });
    test::putRest(needs<shotHitNeeds, aimbotNeeds, targetNeeds, bulletNeeds, Entity::velocityNeeds, natives::explosion, natives::pedExplosion,
                        natives::pedMaxHealth, laserNeeds>);
    test::openMenu();
    CHECK(test::choose("Weapons"));
    if (page) {
        CHECK(test::choose(page));
    }
}

void closeMenu() {
    test::press(test::openCombo);
    test::frames(5);
}

void hold(uint32_t buttons, int32_t frames) {
    for (int32_t i = 0; i < frames; i++) {
        test::frame(buttons);
    }
}

/* The game shows its sign for one frame. */
void shoot() {
    Shooting::result = 0;
    test::frames(12);
    Shooting::result = 1;
    test::frame();
    Shooting::result = 0;
}

bool havePower(const Handle &who, float power) {
    const std::map<int32_t, float> &each = powers[who.lo];
    return each.size() == 3 && std::ranges::all_of(each, [&](const auto &kind) {
        return kind.first >= 4 && kind.first <= 6 && kind.second == power;
    });
}

} // namespace

TEST(oneShotKillMakesBulletsDeadlyAndGivesThemBack) {
    openBullets();
    test::frames(5);
    CHECK_EQUAL(powerCalls, 0);
    CHECK(test::choose("One shot kill"));
    test::frame();
    CHECK(havePower(fake::player, 100.0F));
    const int32_t calls = powerCalls;
    test::frames(200);
    CHECK(powerCalls > calls); /* the game may forget it */
    CHECK(powerCalls <= calls + 12);

    CHECK(test::choose("One shot kill"));
    test::frame();
    CHECK(havePower(fake::player, 1.0F));
    const int32_t after = powerCalls;
    test::frames(200);
    CHECK_EQUAL(powerCalls, after);
}

TEST(turningEverythingOffGivesTheBulletsBack) {
    openBullets();
    CHECK(test::choose("One shot kill"));
    test::frame();
    turnFeaturesOff();
    test::frames(2);
    CHECK(havePower(fake::player, 1.0F));
}

TEST(theBulletsOfTheOtherCharacterAreGivenBackToo) {
    openBullets();
    CHECK(test::choose("Sleep bullets"));
    test::frame();
    CHECK(havePower(fake::player, sleepPower));
    played = Things::handle(person);
    test::frame();
    CHECK(havePower(fake::player, 1.0F));
    CHECK(havePower(Things::handle(person), sleepPower));
}

TEST(oneShotBlowsUpAVehicleThatIsFarEnough) {
    openBullets();
    CHECK(test::choose("One shot kill"));
    closeMenu();
    shoot();
    CHECK_EQUAL(Blast::count, 0); /* a person: the bullet does it */
    aimAt(vehicle, 5.0F);
    shoot();
    CHECK_EQUAL(Blast::count, 0);
    Things::set(vehicle, originField, ofMission);
    aimAt(vehicle);
    shoot();
    CHECK_EQUAL(Blast::count, 0);
    Things::set(vehicle, originField, outInWorld);
    shoot();
    CHECK_EQUAL(Blast::count, 1);
}

TEST(sleepBulletsKnockOutAndHurtNobody) {
    openBullets();
    CHECK(test::choose("Sleep bullets"));
    closeMenu();
    CHECK(havePower(fake::player, sleepPower));
    CHECK_EQUAL(KnockOut::count, 0);
    shoot();
    CHECK_EQUAL(KnockOut::count, 1);
    CHECK(KnockOut::argument<Handle>(0) == Things::handle(person));
    CHECK_EQUAL(KnockOut::args[2].i, 60'000);
    CHECK_EQUAL(KnockOut::args[3].u, 0U);

    IsAsleep::result = 1;
    shoot();
    CHECK_EQUAL(KnockOut::count, 1);
    IsAsleep::result = 0;
    health = 0;
    shoot();
    CHECK_EQUAL(KnockOut::count, 1);
    health = 200;
    aimAtNothing();
    shoot();
    CHECK_EQUAL(KnockOut::count, 1);
}

/* The list of the game tells whom the bullets hit, wherever the crosshair is. */
TEST(everybodyWhoIsHitFallsAsleep) {
    openBullets();
    Things::set(vehicle, fake::kindField, EntityKind::Person); /* two more people */
    Things::set(rocket, fake::kindField, EntityKind::Person);
    addHit(person, 1000, 22.0F); /* from before */
    CHECK(test::choose("Sleep bullets"));
    closeMenu();
    aimAtNothing();
    test::frames(10);
    CHECK_EQUAL(KnockOut::count, 0);

    addHit(vehicle, 1100, 0.022F); /* the pellets of one shot, in the same moment */
    addHit(vehicle, 1100, 0.022F);
    addHit(rocket, 1100, 0.022F);
    test::frames(10);
    CHECK_EQUAL(KnockOut::count, 2);
    CHECK_EQUAL(SetHealth::count, 0);

    addHit(person, 1200, 22.0F, Things::object(stranger)); /* somebody else did it */
    addHit(person, 1200, 0.03F, reinterpret_cast<uintptr_t>(fake::playerObject), Weapon::None); /* a fist */
    test::frames(10);
    CHECK_EQUAL(KnockOut::count, 2);
    addHit(person, 1300, 0.022F);
    test::frames(10);
    CHECK_EQUAL(KnockOut::count, 3);
    CHECK(KnockOut::argument<Handle>(0) == Things::handle(person));

    aimAt(vehicle); /* now that the list is known to work, a shot beside them does nothing */
    shoot();
    test::frames(10);
    CHECK_EQUAL(KnockOut::count, 3);
}

/* The clock of the game may be earlier in another save. */
TEST(sleepBulletsWorkAfterAnotherSave) {
    openBullets();
    CHECK(test::choose("Sleep bullets"));
    closeMenu();
    aimAtNothing();
    test::frames(10);
    addHit(person, 900'000, 0.022F);
    test::frames(10);
    CHECK_EQUAL(KnockOut::count, 1);

    std::memset(hitLists, 0, sizeof hitLists);
    std::memset(histories, 0, sizeof histories);
    test::game.loading = 1;
    test::frames(3);
    test::game.loading = 0;
    test::frames(40);
    addHit(person, 5'000, 0.022F);
    test::frames(10);
    CHECK_EQUAL(KnockOut::count, 2);
}

/* What the function gives has to belong to that person, or the menu does not touch it. */
TEST(aWrongListOfHitsIsNotRead) {
    openBullets();
    CHECK(test::choose("Sleep bullets"));
    closeMenu();
    aimAtNothing();
    test::frames(10);
    addHit(person, 1100, 0.022F);
    histories[person].owner = Things::object(stranger);
    test::frames(10);
    CHECK_EQUAL(KnockOut::count, 0);
    histories[person].owner = Things::object(person);
    hitLists[person].count = 11;
    test::frames(10);
    CHECK_EQUAL(KnockOut::count, 0);
    hitLists[person].count = 1;
    test::frames(10);
    CHECK_EQUAL(KnockOut::count, 1);
}

/* It may want them dead. */
TEST(sleepBulletsHurtThePeopleOfAMission) {
    openBullets();
    CHECK(test::choose("Sleep bullets"));
    closeMenu();
    aimAtNothing();
    test::frames(10);
    Things::set(person, originField, ofMission);
    addHit(person, 1100, 0.022F);
    test::frames(10);
    CHECK_EQUAL(KnockOut::count, 1); /* no mission is on */

    missionFlag = 1;
    addHit(person, 1200, 0.022F);
    addHit(person, 1200, 0.022F);
    test::frames(10);
    CHECK_EQUAL(KnockOut::count, 1);
    CHECK_EQUAL(SetHealth::count, 1);
    CHECK_EQUAL(SetHealth::args[2].i, 156); /* 200 without 44 */
    addHit(person, 1300, 0.3F);
    test::frames(10);
    CHECK_EQUAL(SetHealth::args[2].i, 0);
    const int32_t calls = SetHealth::count;
    CanBeHurt::result = 0; /* whom the game protects */
    addHit(person, 1400, 0.022F);
    test::frames(10);
    CHECK_EQUAL(SetHealth::count, calls);

    aimAt(person);
    shoot();
    CHECK_EQUAL(KnockOut::count, 1);
    missionFlag = 0;
}

/* Each of them takes a place in a list of the game. */
TEST(onlySoManyPeopleSleepAtOnce) {
    openBullets();
    CHECK(test::choose("Sleep bullets"));
    closeMenu();
    for (int32_t i = 0; i < 20; i++) {
        shoot();
    }
    CHECK_EQUAL(KnockOut::count, 16);
    test::frames(120 * 60 + 60); /* two minutes, the first ones are awake again */
    shoot();
    CHECK_EQUAL(KnockOut::count, 17);
}

TEST(sleepAndOneShotTakeTurns) {
    openBullets();
    CHECK(test::choose("One shot kill"));
    CHECK(test::choose("Sleep bullets"));
    test::frame();
    CHECK(sleepBullets && !oneShotKill);
    CHECK(havePower(fake::player, sleepPower));
    CHECK(test::choose("One shot kill"));
    test::frame();
    CHECK(!sleepBullets && oneShotKill);
    CHECK(havePower(fake::player, 100.0F));
}

TEST(forcefieldBulletsThrowAwayWhatNoMissionNeeds) {
    openBullets();
    CHECK(test::choose("Forcefield bullets"));
    closeMenu();
    shoot();
    CHECK_EQUAL(Velocity::count, 1);
    CHECK(Velocity::argument<Vec3>(2).y > 20.0F);
    Things::set(vehicle, originField, ofMission);
    aimAt(vehicle);
    shoot();
    CHECK_EQUAL(Velocity::count, 1);
    Things::set(vehicle, originField, outInWorld);
    shoot();
    CHECK_EQUAL(Velocity::count, 2);
}

TEST(rapidFireShootsOnlyWhileAimingAndPulling) {
    openBullets();
    CHECK(test::choose("Rapid fire"));
    closeMenu();
    hold(buttons::r2, 60);
    hold(buttons::l2, 60);
    CHECK_EQUAL(Bullet::count, 0);
    hold(buttons::l2 | buttons::r2, 60);
    CHECK(Bullet::count >= 8);
    CHECK(Bullet::count <= 21);
    CHECK(Bullet::argument<Vec3>(2).distance(hitPlace) < 0.01F);

    const int32_t before = Bullet::count;
    held = Weapon::HaunersHAT;
    hold(buttons::l2 | buttons::r2, 60);
    held = Weapon::None;
    hold(buttons::l2 | buttons::r2, 60);
    CHECK_EQUAL(Bullet::count, before);
}

/* A silent shot takes them to the target, and they do what the page says. */
TEST(rapidFireAndSleepWorkWithSilentShots) {
    openBullets();
    CHECK(test::choose("Rapid fire"));
    test::press(buttons::circle);
    CHECK(test::choose("Aimbot"));
    CHECK(test::choose("Silent aim (shots find the target)"));
    closeMenu();
    aimAt(person);
    hitEntity = {}; /* the crosshair is on a wall beside them */
    hold(buttons::l2 | buttons::r2, 60);
    CHECK(Bullet::count >= 8);
    CHECK(Bullet::argument<Vec3>(0).distance(Bullet::argument<Vec3>(2)) < 2.0F); /* starts right before them */

    sleepBullets = true;
    const int32_t before = Bullet::count;
    hold(buttons::l2 | buttons::r2, 60);
    CHECK_EQUAL(Bullet::count, before);
    CHECK(KnockOut::count > 0);
    CHECK(KnockOut::argument<Handle>(0) == Things::handle(person));
    sleepBullets = false;
}

namespace {

/* In how many of these frames the game sees R2 held, while the player only aims. `pulls` is how often it goes down. */
int32_t pulledFrames(int32_t frames, int32_t *pulls = nullptr) {
    int32_t held = 0;
    bool wasHeld = false;
    for (int32_t i = 0; i < frames; i++) {
        const bool isHeld = (test::frame(buttons::l2) & buttons::r2) != 0;
        held += isHeld ? 1 : 0;
        if (pulls && isHeld && !wasHeld) {
            ++*pulls;
        }
        wasHeld = isHeld;
    }
    return held;
}

} // namespace

/* The gun shoots, not the menu. */
TEST(theTriggerbotPullsTheTriggerAtWhomTheRulesAllow) {
    openBullets("Aimbot");
    CHECK(test::choose("Triggerbot"));
    closeMenu();
    for (int32_t i = 0; i < 30; i++) {
        CHECK_EQUAL(test::frame() & buttons::r2, 0U); /* they do not aim */
    }
    CHECK(pulledFrames(60) >= 57); /* an automatic one goes on */
    CHECK_EQUAL(Bullet::count, 0);

    aimAt(vehicle);
    test::frames(2);
    CHECK_EQUAL(pulledFrames(30), 0);
    aimAt(person);
    isWallBetween = true;
    test::frames(2);
    CHECK_EQUAL(pulledFrames(30), 0);
    isWallBetween = false;
    targetRules.enemiesOnly = true;
    test::frames(2);
    CHECK_EQUAL(pulledFrames(30), 0);
    targetRules.enemiesOnly = false;
    aimAt(person, 140.0F); /* further than the aimbot may */
    test::frames(2);
    CHECK_EQUAL(pulledFrames(30), 0);
    aimAt(person);
    held = Weapon::HaunersHAT;
    test::frames(2);
    CHECK_EQUAL(pulledFrames(30), 0);
    held = Weapon::None;
    CHECK_EQUAL(pulledFrames(30), 0);
}

/* Most guns shoot once for a pull. */
TEST(theTriggerbotPullsAgainAndAgain) {
    openBullets("Aimbot");
    CHECK(test::choose("Triggerbot"));
    closeMenu();
    held = Weapon::Duke1922;
    test::frames(2);
    int32_t pulls = 0;
    pulledFrames(120, &pulls);
    CHECK_EQUAL(pulls, 17); /* three frames down, four up */

    test::frame(buttons::l2 | buttons::r2); /* the player shoots: nothing is added */
    test::frame(buttons::l2 | buttons::r2);
    test::frame(buttons::l2 | buttons::r2);
    CHECK_EQUAL(test::frame(buttons::l2 | buttons::r2) & buttons::r2, 0U);

    turnSwitchesOff(true);
    turnFeaturesOff();
    test::frames(2);
    CHECK_EQUAL(pulledFrames(30), 0);
}

/* A shot of the triggerbot is one of the player, also when the game shows no sign. */
TEST(silentShotsWorkWithTheTriggerbot) {
    openBullets("Aimbot");
    CHECK(test::choose("Triggerbot"));
    CHECK(test::choose("Silent aim (shots find the target)"));
    closeMenu();
    CHECK_EQUAL(Bullet::count, 0);
    hold(buttons::l2, 120);
    CHECK(Bullet::count > 0);
    CHECK(Bullet::argument<Vec3>(0).distance(Bullet::argument<Vec3>(2)) < 2.0F);
}

/* With everything on, the crosshair is asked once a frame. */
TEST(oneRayAFrameIsEnoughForAll) {
    openBullets();
    CHECK(test::choose("One shot kill"));
    CHECK(test::choose("Forcefield bullets"));
    CHECK(test::choose("Rapid fire"));
    test::press(buttons::circle);
    CHECK(test::select("Laser sight"));
    test::press(buttons::padRight);
    closeMenu();
    test::frames(5);
    rays = 0;
    hold(buttons::l2 | buttons::r2, 60);
    CHECK_EQUAL(rays, 60);
    CHECK_EQUAL(Light::count, 60);
    CHECK_EQUAL(Light::args[2].i, 255);
    CHECK_EQUAL(Light::args[3].i, 0);
    rays = 0;
    test::frames(60);
    CHECK_EQUAL(rays, 0);
    CHECK_EQUAL(Light::count, 60);
}

TEST(slowMotionWhileAimingEndsWithIt) {
    openBullets(nullptr);
    CHECK(test::select("Slow motion while aiming"));
    test::press(buttons::padRight);
    closeMenu();
    test::frames(30);
    CHECK_EQUAL(Speed::count, 0);
    hold(buttons::l2, 10);
    CHECK_EQUAL(Speed::args[0].f, 0.25F);
    test::frames(3);
    CHECK_EQUAL(Speed::args[0].f, 1.0F);
    const int32_t calls = Speed::count;
    test::frames(100);
    CHECK_EQUAL(Speed::count, calls);

    /* The slowest of the two counts, and the other one comes back. */
    moves::slowness = 1;
    test::frames(3);
    CHECK_EQUAL(Speed::args[0].f, 0.75F);
    hold(buttons::l2, 5);
    CHECK_EQUAL(Speed::args[0].f, 0.25F);
    test::frames(3);
    CHECK_EQUAL(Speed::args[0].f, 0.75F);

    /* Another version takes over while the player aims. */
    hold(buttons::l2, 5);
    turnSwitchesOff(true);
    turnFeaturesOff();
    hold(buttons::l2, 3);
    CHECK_EQUAL(Speed::args[0].f, 1.0F);
    CHECK_EQUAL(slowAim, 0);
}

TEST(slowMotionOnlyWhileShooting) {
    openBullets(nullptr);
    CHECK(test::select("Slow motion while aiming"));
    test::press(buttons::padRight);
    test::press(buttons::padRight);
    closeMenu();
    hold(buttons::l2, 10);
    CHECK_EQUAL(Speed::count, 0);
    hold(buttons::l2 | buttons::r2, 5);
    CHECK_EQUAL(Speed::args[0].f, 0.25F);
    held = Weapon::None;
    hold(buttons::l2 | buttons::r2, 5);
    CHECK_EQUAL(Speed::args[0].f, 1.0F);
}

/* --- The dot of the laser ---------------------------------------------------------------------- */

namespace {

struct DotPart {
    float x, y, width, height;
    uint32_t color;
};
std::vector<DotPart> dotParts; /* of the last frame */

void openLaser(int32_t color) {
    openBullets(nullptr);
    test::put(menu::natives::drawBar, +[](NativeContext *context) {
        dotParts.push_back({.x = context->args[1].f, .y = context->args[2].f, .width = context->args[3].f, .height = context->args[4].f,
                            .color = static_cast<uint32_t>((context->args[6].u << 16U) | (context->args[7].u << 8U) | context->args[8].u)});
        fake::DrawList &list = fake::drawList();
        std::memcpy(&list.drawings[list.count++], &dotParts.back(), sizeof(DotPart));
    });
    CHECK(test::select("Laser sight"));
    for (int32_t i = 0; i < color; i++) {
        test::press(buttons::padRight);
    }
    closeMenu();
}

bool showsDot(uint32_t buttons) {
    dotParts.clear();
    fake::drawLists[0].count = fake::drawLists[1].count = 0;
    test::frame(buttons);
    CHECK_EQUAL(fake::drawList().count, dotParts.size());
    return !dotParts.empty();
}

} // namespace

/* Without a single shot, in each frame, and in the middle of the picture. */
TEST(theLaserShowsForAsLongAsThePlayerAims) {
    constexpr uint32_t green = 0x20FF40;
    openLaser(2);
    CHECK(!showsDot(0));
    CHECK(!showsDot(buttons::r2)); /* a shot from the hip */
    Light::count = 0;
    for (int32_t i = 0; i < 90; i++) {
        CHECK(showsDot(buttons::l2));
        CHECK_EQUAL(Light::count, i + 1);
        for (const DotPart &part : dotParts) {
            CHECK_EQUAL(part.x, 0.5F);
            CHECK_EQUAL(part.y, 0.5F);
            CHECK(part.width * stageWidth <= 40.0F && part.height * stageHeight <= 40.0F);
        }
        CHECK_EQUAL(dotParts.front().color, green);
    }
    CHECK(showsDot(buttons::l2 | buttons::r2));
    CHECK(!showsDot(0));
}

/* The game gives no answer to the ray, or there is only the sky: the light has no place then, but the dot has. */
TEST(theDotDoesNotWaitForTheRay) {
    openLaser(1);
    aimAtNothing();
    Light::count = 0;
    CHECK(showsDot(buttons::l2));
    test::put(natives::rayResult, +[](NativeContext *context) { context->result[0].u = 0; });
    CHECK(showsDot(buttons::l2));
    CHECK_EQUAL(Light::count, 0);
}

TEST(theDotGoesWithTheAim) {
    openLaser(3);
    const auto endsWith = [](void (*begin)(), void (*end)()) {
        CHECK(showsDot(buttons::l2));
        begin();
        CHECK(!showsDot(buttons::l2));
        end();
        test::frames(100);
        CHECK(showsDot(buttons::l2));
    };
    endsWith([] { held = Weapon::None; }, [] { held = Weapon::Duke556; });
    endsWith([] { health = 0; }, [] { health = 200; });
    endsWith([] { test::game.loading = 1; }, [] { test::game.loading = 0; });
    endsWith([] { test::press(test::openCombo); }, [] { test::press(test::openCombo); });
    turnSwitchesOff(true);
    turnFeaturesOff();
    CHECK(!showsDot(buttons::l2));
}

/* The list of the frame is empty again when the game draws, as in a frame without the menu. */
TEST(theDotIsDrawnAgainWhereTheMenuHadNoTurn) {
    openLaser(1);
    CHECK(showsDot(buttons::l2));
    const auto parts = static_cast<uint32_t>(dotParts.size());
    fake::drawLists[0].count = fake::drawLists[1].count = 0;
    test::game.hud->render(1);
    CHECK_EQUAL(fake::drawList().count, parts);
    CHECK(!showsDot(0));
    test::game.hud->render(1);
    CHECK_EQUAL(fake::drawList().count, 0U);
}

/* --- The speed of the game while it is slowed -------------------------------------------------- */

namespace {

/* The game's main script, which may set the speed itself. */
struct MainScript {
    const uintptr_t *functions;
    uint8_t rest[0x400];
} mainScript;
uintptr_t scriptWords[2 + 14];
const void *scriptList[16] = {&mainScript};
const void *scriptListAt = scriptList;

float scriptSpeed;    /* the number in the game's memory */
float scriptWants;    /* what the script sets in every frame, or 0 */
int32_t ownSpeedCalls;

void runMainScript(void * /*script*/) {
    if (scriptWants > 0.0F) {
        scriptSpeed = scriptWants;
    }
}

/* One frame of the game: the menu, then the script. Returns how fast the next one is, as the game looks at its start. */
float play(uint32_t buttons) {
    test::frame(buttons);
    reinterpret_cast<void (*)(void *)>(mainScript.functions[4])(&mainScript);
    return scriptSpeed;
}

float play(uint32_t buttons, int32_t frames) {
    float speed = 0.0F;
    for (int32_t i = 0; i < frames; i++) {
        speed = play(buttons);
    }
    return speed;
}

bool isInLog(const char *text) {
    const SharedBlock &shared = *test::game.host.shared;
    return std::ranges::any_of(shared.logLines, [&](const char *line) { return std::strstr(line, text) != nullptr; });
}

/* `choice` is that of the row: 1 while aiming, 2 while shooting. */
void openSlowAim(int32_t choice) {
    openBullets(nullptr);
    scriptSpeed = 1.0F;
    scriptWants = 0.0F;
    ownSpeedCalls = 0;
    std::memset(&mainScript, 0, sizeof mainScript);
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
    test::put(menu::addresses::scriptTimeScale, &scriptSpeed);
    test::put(menu::natives::timeScale, +[](NativeContext *context) {
        ownSpeedCalls++;
        scriptSpeed = context->args[0].f;
    });
    CHECK(test::select("Slow motion while aiming"));
    for (int32_t i = 0; i < choice; i++) {
        test::press(buttons::padRight);
    }
    closeMenu();
    play(0, 5);
}

} // namespace

TEST(slowMotionHasThreeSpeeds) {
    constexpr float speeds[] = {0.5F, 0.25F, 0.1F};
    openSlowAim(1);
    CHECK_EQUAL(slowAimSpeed, 1);
    for (int32_t i = 0; i < 3; i++) {
        slowAimSpeed = i;
        CHECK_EQUAL(play(buttons::l2), speeds[i]);
        CHECK_EQUAL(play(0), 1.0F);
    }
    test::press(test::openCombo); /* where they left it */
    CHECK(test::select("Slow motion speed"));
    test::press(buttons::padLeft);
    CHECK_EQUAL(slowAimSpeed, 1);
}

/* The wish counts in the same frame, and the normal speed is back in the first one without L2. */
TEST(slowMotionBeginsAndEndsAtOnce) {
    openSlowAim(1);
    CHECK_EQUAL(ownSpeedCalls, 0);
    CHECK_EQUAL(play(buttons::l2), 0.25F);
    CHECK_EQUAL(play(buttons::l2, 50), 0.25F);
    CHECK_EQUAL(play(0), 1.0F);
    const int32_t calls = ownSpeedCalls;
    CHECK_EQUAL(play(0, 100), 1.0F);
    CHECK_EQUAL(ownSpeedCalls, calls);
}

/* A script that sets the normal speed in every frame, after the menu had its turn. */
TEST(slowMotionStaysWhereTheGameResetsIt) {
    openSlowAim(1);
    scriptWants = 1.0F;
    play(buttons::l2, 20); /* the look after the script comes a few frames later the first time */
    for (int32_t i = 0; i < 300; i++) {
        CHECK_EQUAL(play(buttons::l2), 0.25F);
    }
    CHECK(isInLog("slow motion: 300 frames, now 25 percent, the game wants 100"));
    CHECK_EQUAL(play(0), 1.0F);
}

/* The same where nothing can run after the script: each turn of the menu puts it back. */
TEST(slowMotionComesBackInEveryFrame) {
    openSlowAim(1);
    test::remove(addresses::scriptRoutine);
    for (int32_t i = 0; i < 60; i++) {
        test::frame(buttons::l2);
        CHECK_EQUAL(scriptSpeed, 0.25F);
        scriptSpeed = 1.0F;
    }
    test::frame();
    CHECK_EQUAL(scriptSpeed, 1.0F);
}

TEST(slowMotionEndsWithTheAimWhateverEndsIt) {
    openSlowAim(1);
    CHECK_EQUAL(play(buttons::l2, 5), 0.25F);
    held = Weapon::None;
    CHECK_EQUAL(play(buttons::l2), 1.0F);
    held = Weapon::Duke556;
    CHECK_EQUAL(play(buttons::l2, 5), 0.25F);
    health = 0; /* they die */
    CHECK_EQUAL(play(buttons::l2), 1.0F);
    health = 200;
    CHECK_EQUAL(play(buttons::l2, 5), 0.25F);
    test::press(test::openCombo); /* the menu */
    CHECK_EQUAL(play(buttons::l2), 1.0F);
    test::press(test::openCombo);
    play(0, 5);
    CHECK_EQUAL(play(buttons::l2, 5), 0.25F);
    turnSwitchesOff(true);
    turnFeaturesOff();
    CHECK_EQUAL(play(buttons::l2), 1.0F);
}

/* No native is called there, and the new world begins at the normal speed. */
TEST(aLoadingScreenGivesTheSpeedBack) {
    openSlowAim(1);
    CHECK_EQUAL(play(buttons::l2, 5), 0.25F);
    const int32_t calls = ownSpeedCalls;
    test::game.loading = 1;
    test::frame(buttons::l2);
    CHECK_EQUAL(scriptSpeed, 1.0F);
    hold(buttons::l2, 20);
    CHECK_EQUAL(scriptSpeed, 1.0F);
    CHECK_EQUAL(ownSpeedCalls, calls);
    test::game.loading = 0;
    test::frames(100);
    CHECK_EQUAL(scriptSpeed, 1.0F);
    CHECK_EQUAL(play(buttons::l2, 5), 0.25F);
}

/* A scene that is slower than ours stays so, and one that begins meanwhile is not lost. */
TEST(slowMotionKeepsWhatTheGameWants) {
    openSlowAim(1);
    scriptSpeed = 0.2F;
    CHECK_EQUAL(play(buttons::l2, 5), 0.2F);
    CHECK_EQUAL(play(0), 0.2F);
    scriptSpeed = 1.0F;
    CHECK_EQUAL(play(buttons::l2, 5), 0.25F);
    scriptSpeed = 0.8F;
    CHECK_EQUAL(play(buttons::l2, 5), 0.25F);
    CHECK_EQUAL(play(0), 0.8F);
    scriptSpeed = 0.0F; /* what the pause menu leaves is never given back */
    CHECK_EQUAL(play(buttons::l2, 5), 0.25F);
    CHECK_EQUAL(play(0), 1.0F);
}

TEST(slowMotionWhileShootingFollowsTheTrigger) {
    openSlowAim(2);
    scriptWants = 1.0F;
    CHECK_EQUAL(play(buttons::l2, 20), 1.0F);
    play(buttons::l2 | buttons::r2, 20);
    CHECK_EQUAL(play(buttons::l2 | buttons::r2), 0.25F);
    CHECK_EQUAL(play(buttons::l2), 1.0F);
}

/* The slow motion of the page of the world goes the same way. */
TEST(slowMotionOfTheWorldStaysToo) {
    openSlowAim(0);
    scriptWants = 1.0F;
    moves::slowness = 3;
    play(0, 20);
    CHECK_EQUAL(play(0), 0.25F);
    test::game.loading = 1;
    test::frame();
    CHECK_EQUAL(scriptSpeed, 1.0F);
    test::game.loading = 0;
    play(0, 100);
    CHECK_EQUAL(play(0), 0.25F);
    moves::slowness = 0;
    CHECK_EQUAL(play(0), 1.0F);
}

/* --- Guided rockets --------------------------------------------------------------------------- */

namespace {

struct Flying {
    uint8_t unknown[8];
    uintptr_t object;
    uint8_t unknown2[0x10];
    uint8_t state;
    uint8_t unknown3[0xb];
    uint32_t owner;
    uint8_t rest[0x2e0];
};
static_assert(sizeof(Flying) == 0x310); /* as in the memory of the game */
static_assert(offsetof(Flying, state) == 0x20 && offsetof(Flying, owner) == 0x2c);

struct List {
    const Flying *items;
    uint32_t stride;
    uint32_t size;
    uint64_t unknown[2];
    const uint32_t *flags;
};

Flying flying[3];
uint32_t flags[3];
List list;
const List *listPointer;

void useRockets() {
    std::memset(flying, 0, sizeof flying);
    constexpr uintptr_t mark = 0x1;
    flying[0].object = Things::object(rocket) | mark;
    flying[0].owner = playerNumber;
    flying[1].object = Things::object(stranger);
    flying[1].owner = 0x1ffff; /* nobody */
    flying[2].object = Things::object(rocket);
    flying[2].owner = playerNumber;
    flags[0] = flags[1] = 0x3ffff;
    flags[2] = 0x40004; /* a free one */
    list = {.items = flying, .stride = sizeof(Flying), .size = 3, .unknown = {}, .flags = flags};
    listPointer = &list;
    test::put(menu::addresses::projectiles, &listPointer);
    test::put(menu::values::projectileObject, offsetof(Flying, object));
    test::put(menu::values::projectileState, offsetof(Flying, state));
    test::put(menu::values::projectileOwner, offsetof(Flying, owner));
    test::putRest(needs<guidedRocketNeeds>);
}

} // namespace

TEST(onlyTheRocketsOfThePlayerAreGuided) {
    openBullets();
    useRockets();
    CHECK(test::choose("Guided rockets"));
    closeMenu();
    held = Weapon::Duke556;
    test::frames(5);
    CHECK_EQUAL(Velocity::count, 0);

    held = Weapon::HaunersHAT;
    aimAtNothing();
    hitPlace = fake::playerPosition;
    Velocity::count = 0;
    test::frame();
    CHECK_EQUAL(Velocity::count, 1);
    CHECK(Velocity::argument<Handle>(0) == Things::handle(rocket));
    CHECK(Velocity::argument<Vec3>(2).y > 44.0F);
    cameraWay = {.x = 1.0F};
    test::frame();
    CHECK(Velocity::argument<Vec3>(2).x > 44.0F);

    flying[0].state = 0x20; /* it is over */
    test::frame();
    CHECK_EQUAL(Velocity::count, 2);
    flying[0].state = 0;
    listPointer = nullptr;
    test::frame();
    CHECK_EQUAL(Velocity::count, 2);
}
