#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

#include <cstring>

/* Moving on foot and flying. */

using namespace ol;

namespace {

using Move = test::Recorded<natives::entityMove>;
using Health = test::Recorded<natives::entityHealth>;

bool isJumping;
Vec3 north;

void begin(const char *settings) {
    test::start(settings);
    Move::use();
    Health::use();
    Health::result = 200;
    isJumping = false;
    north = {.y = 1.0F};
    test::put(addresses::cameraForward, &north);
    test::put(menu::natives::pedJumping, +[](NativeContext *context) { context->result[0].u = isJumping; });
    test::put(natives::entityHeight, +[](NativeContext *context) { context->result[0].f = isJumping ? 5.0F : 1.0F; });
    test::put(
        natives::rayResult, +[](NativeContext *context) { /* nothing is in the way */
            constexpr int32_t hit = 0;
            std::memcpy(context->args[1].p, &hit, sizeof hit);
            context->result[0].u = 2;
        });
    test::putRest(needs<Entity::moveNeeds, natives::entityFreeze, menu::natives::entityCollision>);
    test::frames(30);
}

/* Jumps with one button, and says whether another press in the air moves the player. */
bool movesInTheAir(uint32_t jump, uint32_t inTheAir) {
    test::press(jump);
    isJumping = true;
    test::frames(2);
    Move::count = 0;
    test::press(inTheAir);
    test::frames(2);
    const bool moved = Move::count > 0;
    isJumping = false;
    test::frames(60);
    return moved;
}

} // namespace

TEST(jumpsAgainWithTheButtonOfTheControlScheme) {
    begin("moves_air_jumps=1\n");
    CHECK(movesInTheAir(buttons::cross, buttons::cross));
    CHECK(!movesInTheAir(buttons::cross, buttons::square));
    CHECK(movesInTheAir(buttons::square, buttons::square));
    CHECK(!movesInTheAir(buttons::square, buttons::cross));
    CHECK(movesInTheAir(buttons::cross, buttons::cross));
}

TEST(dashesWithTheOtherButton) {
    begin("moves_air_dash=1\n");
    CHECK(movesInTheAir(buttons::cross, buttons::square));
    CHECK(!movesInTheAir(buttons::cross, buttons::cross));
    CHECK(movesInTheAir(buttons::square, buttons::cross));
    CHECK(!movesInTheAir(buttons::square, buttons::square));
}

namespace {

void startDash() {
    begin("moves_air_dash=1\n");
    test::press(buttons::cross);
    isJumping = true;
    test::frames(2);
    test::press(buttons::square);
    test::frame();
    CHECK(Move::count > 0);
    Move::count = 0;
}

} // namespace

TEST(anAirDashStopsAtTheGround) {
    startDash();
    isJumping = false;
    test::frames(3);
    CHECK_EQUAL(Move::count, 0);
}

TEST(anAirDashDoesNotResumeAfterLoading) {
    startDash();
    test::game.loading = 1;
    test::frames(2);
    test::game.loading = 0;
    test::frames(60);
    CHECK(isInPlay());
    CHECK_EQUAL(Move::count, 0);
}

TEST(aGlideNeedsANewFallAfterLoading) {
    using Push = test::Recorded<natives::entitySetVelocity>;
    begin("moves_wingsuit=1\n");
    Push::use();
    static Vec3 speed;
    speed = {.z = -10.0F};
    test::put(
        natives::entityVelocity, +[](NativeContext *context) { std::memcpy(context->result, &speed, sizeof speed); });
    isJumping = true;
    test::frame();
    CHECK(Push::count > 0);
    test::game.loading = 1;
    test::frames(2);
    test::game.loading = 0;
    speed = {};
    Push::count = 0;
    test::frames(60);
    CHECK(isInPlay());
    CHECK_EQUAL(Push::count, 0);
}

TEST(theGameDoesNotSeeTheFlyingButtons) {
    constexpr uint32_t flying = buttons::l2 | buttons::r2 | buttons::r1;
    begin("");
    CHECK_EQUAL(test::frame(flying), 0);
    test::frame();
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Moves"));
    CHECK(test::choose("Fly through walls"));
    test::press(test::openCombo);
    test::frames(2);
    CHECK_EQUAL(test::frame(flying | buttons::l1), flying);
    const float height = Move::argument<Vec3>(2).z;
    test::frames(2);
    test::frame(buttons::r2);
    test::frame(buttons::r2);
    CHECK(Move::argument<Vec3>(2).z > height); /* the menu still does */

    test::openMenu();
    CHECK(test::choose("Fly through walls"));
    test::press(test::openCombo);
    test::frames(2);
    CHECK_EQUAL(test::frame(flying), 0);
}

namespace {

Vec3 place;            /* of the player */
float ground;          /* below them, at the start */
float slope;           /* metres up for each metre north */
float edge;            /* the ground ends north of it */
bool isLoaded;         /* there is ground */
bool isBlocked;        /* by a wall */

/* A player who really goes where the menu puts them, on ground that is the same from west to east. */
void standOnGround(const char *settings) {
    begin(settings);
    place = {.z = 1.0F};
    ground = slope = 0.0F;
    edge = 10000.0F;
    isLoaded = true;
    isBlocked = false;
    test::put(natives::entityPosition, +[](NativeContext *context) {
        std::memcpy(context->result, &place, sizeof(float) * 3);
    });
    test::put(natives::entityMove, +[](NativeContext *context) {
        std::memcpy(&place, &context->args[2], sizeof(float) * 3);
    });
    test::put(natives::surfaceHeight, +[](NativeContext *context) {
        Vec3 at;
        std::memcpy(&at, &context->args[0], sizeof at);
        const float y = at.y;
        const float height = y > edge ? -50.0F : ground + (y * slope);
        std::memcpy(context->args[3].p, &height, sizeof height);
        context->result[0].u = isLoaded ? 1 : 0;
    });
    test::put(natives::rayResult, +[](NativeContext *context) {
        const int32_t hit = isBlocked ? 1 : 0;
        std::memcpy(context->args[1].p, &hit, sizeof hit);
        context->result[0].u = 2;
    });
    test::putRest(needs<Entity::velocityNeeds, menu::natives::pedSwimming>);
}

/* How far north they get in these frames. */
float distanceIn(int32_t frames) {
    const float before = place.y;
    test::frames(frames);
    return place.y - before;
}

} // namespace

TEST(sprintsAfterAClickOnTheStick) {
    standOnGround("player_super_run=1\n");
    const auto runs = [](uint32_t button) {
        test::press(button);
        return distanceIn(3) > 0.0F;
    };
    test::game.leftStick = {.y = -120};
    CHECK(!runs(0));
    CHECK(!runs(buttons::cross));
    CHECK(runs(buttons::l3));  /* also after the stick is not pressed any more */
    CHECK(!runs(buttons::l3)); /* the second click */
    CHECK(runs(buttons::l3));

    test::game.leftStick = {};
    CHECK(!runs(0));
    test::game.leftStick = {.y = -120};
    CHECK(!runs(0)); /* not again by itself */
}

TEST(sprintsAsFastAsItIsSet) {
    standOnGround("player_super_run=1\nplayer_run_speed=30\n");
    test::game.leftStick = {.y = -120};
    test::press(buttons::l3);
    test::frames(60);
    const float metres = distanceIn(30);
    const float expected = 30.0F * 30.0F * frameSeconds();
    CHECK(metres > expected * 0.95F);
    CHECK(metres < expected * 1.05F);
    test::openMenu();
    CHECK_EQUAL(distanceIn(5), 0.0F);
}

TEST(sprintsUpAndDownHills) {
    for (const float hill : {0.5F, -0.5F}) {
        standOnGround("player_super_run=1\n");
        slope = hill;
        test::game.leftStick = {.y = -120};
        test::press(buttons::l3);
        CHECK(distanceIn(60) > 10.0F);
        const float error = place.z - (place.y * hill) - 1.0F;
        CHECK(error < 0.3F && error > -0.3F); /* neither in the ground nor above it */
    }
}

TEST(sprintsNotThroughWallsOrWithoutGround) {
    standOnGround("player_super_run=1\n");
    test::game.leftStick = {.y = -120};
    isBlocked = true;
    test::press(buttons::l3);
    CHECK_EQUAL(distanceIn(30), 0.0F);
    isBlocked = false;
    isLoaded = false;
    CHECK_EQUAL(distanceIn(30), 0.0F);
    isLoaded = true;
    slope = 4.0F; /* a cliff */
    CHECK_EQUAL(distanceIn(30), 0.0F);
    slope = 0.0F;
    edge = place.y + 3.0F;
    test::frames(10);
    CHECK_EQUAL(place.z, 1.0F); /* they fall by themselves */
}

TEST(aHighJumpGoesAsHighAsItIsSet) {
    standOnGround("player_super_jump=1\nplayer_jump_height=12\n");
    test::frames(5);
    CHECK_EQUAL(place.z, 1.0F);
    isJumping = true;
    float highest = 0.0F;
    for (int32_t i = 0; i < 120; i++) {
        test::frame();
        highest = place.z > highest ? place.z : highest;
    }
    CHECK(highest > 12.0F);
    CHECK(highest < 14.5F);
    CHECK_EQUAL(place.z, highest); /* one jump, and the game lets them fall */

    isJumping = false;
    test::frames(5);
    test::openMenu();
    isJumping = true;
    const float before = place.z;
    test::frames(5);
    CHECK_EQUAL(place.z, before); /* a press in the menu */
}

TEST(aHighJumpEndsAtTheCeiling) {
    standOnGround("player_super_jump=1\nplayer_jump_height=12\n");
    isBlocked = true;
    isJumping = true;
    test::frames(3);
    isBlocked = false;
    test::frames(30);
    CHECK_EQUAL(place.z, 1.0F);
}

TEST(aHighJumpDoesNotGoOnAfterADrive) {
    static bool drives;
    drives = false;
    standOnGround("player_super_jump=1\nplayer_jump_height=12\n");
    test::put(natives::pedVehicle, +[](NativeContext *context) {
        context->result[0].u = drives ? fake::player.lo : 0;
        context->result[1].u = drives ? fake::player.hi : 0;
    });
    isJumping = true;
    test::frames(3);
    isJumping = false;
    drives = true;
    test::frames(3);
    drives = false;
    const float before = place.z;
    test::frames(10);
    CHECK_EQUAL(place.z, before);
}

TEST(freeFlightDoesNotMoveANewSaveToTheOldPosition) {
    begin("");
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Moves"));
    CHECK(test::choose("Fly through walls"));
    test::press(test::openCombo);
    test::frames(20);
    CHECK(Move::count > 0);
    test::game.loading = 1;
    test::frame();
    const auto before = Move::count;
    test::game.loading = 0;
    test::frames(60);
    CHECK_EQUAL(Move::count, before);
}
