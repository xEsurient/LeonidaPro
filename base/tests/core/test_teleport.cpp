#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

#include <initializer_list>

using namespace ol;

namespace {

using Freeze = test::Recorded<natives::entityFreeze>;
using Place = test::Recorded<natives::entityMove>;
using Stop = test::Recorded<natives::entitySetVelocity>;
using Focus = test::Recorded<natives::sceneFocus>;
using VehicleOf = test::Recorded<natives::pedVehicle>;

constexpr Vec3 target = {.x = 100.0F, .y = -200.0F, .z = 60.0F};

bool isWorldLoaded;
float ground;

void start() {
    test::start();
    Freeze::use();
    Place::use();
    Focus::use();
    VehicleOf::use();
    isWorldLoaded = false;
    ground = 42.0F;
    test::put(
        natives::surfaceHeight, +[](NativeContext *context) {
            if (isWorldLoaded) {
                std::memcpy(context->args[3].p, &ground, sizeof ground);
                context->result[0].u = 1;
            }
        });
}

Vec3 placedAt() {
    return Place::argument<Vec3>(2);
}

} // namespace

TEST(seatsThePlayerAndLetsGoWhenItFails) {
    using Seat = test::Recorded<natives::pedSeat>;
    using Clear = test::Recorded<natives::pedClearTasks>;
    using Cars = test::FakeEntities<2>;
    start();
    Cars::use(EntityKind::Vehicle);
    Cars::set(0, 0x100, 1);
    Seat::use();
    Clear::use();
    using Health = test::Recorded<natives::entityHealth>;
    Health::use();
    Health::result = 200;
    const Vehicle car(Cars::handle(0));

    Player::current().enter(car);
    test::frames(3);
    CHECK_EQUAL(Seat::count, 0); /* the vehicle is new */
    test::frames(9);
    CHECK_EQUAL(Seat::count, 2); /* asks again */
    CHECK_EQUAL(Seat::args[2].u, Cars::firstHandle);
    CHECK_EQUAL(Seat::args[4].i, seats::driver);
    test::put(
        natives::pedVehicle, +[](NativeContext *context) {
            context->result[0].u = Cars::handle(0).lo;
            context->result[1].u = Cars::handle(0).hi;
        });
    test::frames(200);
    CHECK_EQUAL(Seat::count, 2);
    CHECK_EQUAL(Clear::count, 0); /* what the player does in it is left alone */

    VehicleOf::use();
    Player::current().enter(car);
    test::frames(200);
    CHECK_EQUAL(Clear::count, 1); /* free again, once */
    CHECK_EQUAL(Clear::args[2].i, 0);
    CHECK_EQUAL(Clear::args[3].i, 0);
    CHECK(Seat::count > 10 && Seat::count < 40);
    const int32_t before = Seat::count;
    test::frames(100);
    CHECK_EQUAL(Seat::count, before);
}

TEST(teleportsToTheGround) {
    start();
    CHECK(Player::teleport(target, Arrival::Ground));
    CHECK(!Player::teleport(target)); /* one at a time */
    CHECK_EQUAL(Freeze::args[2].u, 1);
    CHECK_EQUAL(Place::count, 1); /* there at once, over the ground, so that the world loads */
    CHECK_EQUAL(placedAt().z, 90.0F);
    test::frames(30);
    CHECK_EQUAL(Place::count, 1);
    CHECK(Player::isTeleporting());

    isWorldLoaded = true;
    test::frame();
    CHECK_EQUAL(Place::count, 2);
    CHECK_EQUAL(Place::args[0].u, fake::player.lo);
    CHECK_EQUAL(placedAt().x, 100.0F);
    CHECK_EQUAL(placedAt().y, -200.0F);
    CHECK_EQUAL(placedAt().z, 43.0F);
    CHECK_EQUAL(Freeze::args[2].u, 0);
    CHECK_EQUAL(Focus::count, 0); /* they make the game stand still */
    CHECK(!Player::isTeleporting());
}

TEST(teleportsToAnExactPosition) {
    start();
    isWorldLoaded = true;
    CHECK(Player::teleport(target));
    test::frames(20);
    CHECK_EQUAL(placedAt().z, 60.0F);
}

TEST(goesBackAndForth) {
    start();
    isWorldLoaded = true;
    CHECK(Player::teleport(target));
    CHECK(!Player::teleportBack()); /* still on the way */
    test::frames(20);
    CHECK(!Player::isTeleporting());

    CHECK(Player::teleportBack());
    test::frames(300);
    CHECK(!Player::isTeleporting());
    CHECK_EQUAL(placedAt().x, fake::playerPosition.x);
    CHECK_EQUAL(placedAt().y, fake::playerPosition.y);
    CHECK_EQUAL(placedAt().z, fake::playerPosition.z);
}

TEST(aPlaceThatWasNotReachedIsNothingToGoBackFrom) {
    start();
    isWorldLoaded = true;
    CHECK(Player::teleport(target));
    test::frames(20);
    isWorldLoaded = false;
    test::put(
        natives::entityPosition, +[](NativeContext *context) {
            const Vec3 elsewhere = {.x = 7.0F, .y = 8.0F, .z = 9.0F};
            std::memcpy(context->result, &elsewhere, sizeof elsewhere);
        });
    CHECK(Player::teleport(target, Arrival::Ground)); /* finds nothing to stand on */
    test::frames(610);
    CHECK(!Player::isTeleporting());
    CHECK(Player::teleportBack());
    CHECK_EQUAL(placedAt().x, fake::playerPosition.x);
}

TEST(takesTheVehicleAlong) {
    start();
    VehicleOf::result = 0x101;
    isWorldLoaded = true;
    CHECK(Player::teleport(target));
    test::frames(20);
    CHECK_EQUAL(Place::args[0].u, 0x101);
}

TEST(doesNotWaitForeverForTheGround) {
    start();
    CHECK(Player::teleport(target, Arrival::Ground));
    test::frames(610);
    CHECK_EQUAL(Place::count, 5); /* there, three more heights, and back */
    CHECK_EQUAL(placedAt().x, fake::playerPosition.x);
    CHECK_EQUAL(placedAt().z, fake::playerPosition.z);
    CHECK(!Player::isTeleporting());
}

namespace {

/* How many frames of this length it takes to give up. Any other start of it is wrong. */
int32_t framesToGiveUp(uint64_t microseconds) {
    start();
    test::frame();
    CHECK(Player::teleport(target, Arrival::Ground));
    int32_t count = 0;
    while (Player::isTeleporting() && count < 5000) {
        test::game.clock += microseconds;
        test::frame();
        count++;
    }
    return count;
}

bool isAbout(int32_t value, int32_t wanted) {
    return value >= wanted - 3 && value <= wanted + 3;
}

} // namespace

TEST(waitsAsLongAtAnyFrameRate) {
    CHECK(isAbout(framesToGiveUp(33'333), 600));   /* 20 seconds */
    CHECK(isAbout(framesToGiveUp(16'667), 1200));
    CHECK(isAbout(framesToGiveUp(8'333), 2400));
    CHECK(isAbout(framesToGiveUp(100'000), 600)); /* the game also needs frames */
    CHECK(isAbout(framesToGiveUp(0), 600));       /* without a clock */
}

TEST(aStopOfTheGameDoesNotUseUpTheWait) {
    start();
    test::frame();
    CHECK(Player::teleport(target, Arrival::Ground));
    test::game.clock += 60'000'000; /* a minute */
    test::frame();
    const uint32_t before = pacedFrames();
    test::game.clock += 60'000'000;
    test::frame();
    CHECK_EQUAL(pacedFrames(), before + 1);
    CHECK(Player::isTeleporting());
}

TEST(triesHigherWhenTheWorldDoesNotLoad) {
    start();
    CHECK(Player::teleport(target, Arrival::Ground));
    CHECK_EQUAL(placedAt().z, 90.0F);
    test::frames(160);
    CHECK_EQUAL(placedAt().z, 150.0F);
    CHECK_EQUAL(Freeze::args[2].u, 1); /* held in the air */
    isWorldLoaded = true;
    test::frame();
    CHECK_EQUAL(placedAt().z, 43.0F);
    CHECK_EQUAL(Freeze::args[2].u, 0);
    CHECK(!Player::isTeleporting());
}

TEST(standsOnAFloorFurtherDown) {
    start();
    isWorldLoaded = true;
    ground = 59.0F;
    CHECK(Player::teleport(target, Arrival::OnFloor));
    test::frames(20);
    CHECK_EQUAL(placedAt().z, 60.0F); /* the position itself */
    CHECK(!Player::isTeleporting());

    ground = 56.1F; /* as at a statue that was seen on a console */
    CHECK(Player::teleport(target, Arrival::OnFloor));
    test::frames(60);
    CHECK(Player::isTeleporting()); /* a nearer floor may still load */
    test::frames(40);
    CHECK(!Player::isTeleporting());
    CHECK_EQUAL(placedAt().x, 100.0F);
    CHECK(__builtin_fabsf(placedAt().z - 57.1F) < 0.01F);
    CHECK_EQUAL(Freeze::args[2].u, 0);
}

/* Seen on a console: the floor of a booth was there at once, the booth itself was not. */
TEST(waitsForTheRoomAroundTheFloor) {
    static int32_t room;
    static bool isRoomLoaded;
    const auto go = [](int32_t number) {
        room = number;
        isRoomLoaded = false;
        start();
        isWorldLoaded = true;
        ground = 59.0F;
        test::put(natives::interiorAt, +[](NativeContext *context) { context->result[0].u = static_cast<uint32_t>(room); });
        test::put(natives::interiorReady, +[](NativeContext *context) {
            context->result[0].u = static_cast<int32_t>(context->args[0].u) == room && isRoomLoaded ? 1 : 0;
        });
        CHECK(Player::teleport(target, Arrival::OnFloor));
    };
    go(0x1234);
    test::frames(100);
    CHECK(Player::isTeleporting());
    CHECK_EQUAL(Freeze::args[2].u, 1);
    isRoomLoaded = true;
    test::frames(5); /* its walls */
    CHECK(Player::isTeleporting());
    test::frames(10);
    CHECK(!Player::isTeleporting());
    CHECK_EQUAL(Freeze::args[2].u, 0);
    CHECK_EQUAL(placedAt().z, 60.0F);

    go(0x1234); /* one that never loads does not hold the player for good */
    test::frames(300);
    CHECK(!Player::isTeleporting());

    go(0); /* outside */
    test::frames(20);
    CHECK(!Player::isTeleporting());
}

namespace {

struct Box {
    Vec3 least;
    Vec3 most;
};
Box boxes[8];
int32_t boxCount;

/* As in the game: a box is met from outside only. */
void useBoxes() {
    static RayEnd found;
    test::put(
        natives::rayStart, +[](NativeContext *context) {
            Vec3 from;
            Vec3 to;
            std::memcpy(&from, context->args, sizeof from);
            std::memcpy(&to, static_cast<const void *>(&context->args[2]), sizeof to);
            const Vec3 way = to - from;
            float nearest = 2.0F;
            for (int32_t i = 0; i < boxCount; i++) {
                const float starts[] = {from.x, from.y, from.z};
                const float ways[] = {way.x, way.y, way.z};
                const float least[] = {boxes[i].least.x, boxes[i].least.y, boxes[i].least.z};
                const float most[] = {boxes[i].most.x, boxes[i].most.y, boxes[i].most.z};
                float first = -1.0F;
                float last = 1.0F;
                for (int32_t axis = 0; axis < 3; axis++) {
                    if (__builtin_fabsf(ways[axis]) < 0.0001F) {
                        if (starts[axis] < least[axis] || starts[axis] > most[axis]) {
                            first = 3.0F;
                        }
                        continue;
                    }
                    const float a = (least[axis] - starts[axis]) / ways[axis];
                    const float b = (most[axis] - starts[axis]) / ways[axis];
                    first = __builtin_fmaxf(first, __builtin_fminf(a, b));
                    last = __builtin_fminf(last, __builtin_fmaxf(a, b));
                }
                if (first >= 0.0F && first <= last && first < nearest) {
                    nearest = first;
                }
            }
            found = {.hit = nearest <= 1.0F, .position = from + (way * nearest)};
            context->result[0].i = 1;
        });
    test::put(
        natives::rayResult, +[](NativeContext *context) {
            const int32_t hit = found.hit ? 1 : 0;
            std::memcpy(context->args[1].p, &hit, sizeof hit);
            std::memcpy(context->args[2].p, &found.position, sizeof found.position);
            context->result[0].i = 2;
        });
}

/* Around the target, whose floor is at 59. */
Box boxAt(float west, float east, float south, float north) {
    return {.least = target + Vec3{.x = west, .y = south, .z = -1.0F}, .most = target + Vec3{.x = east, .y = north, .z = 1.5F}};
}

float goAmong(std::initializer_list<Box> things, int32_t frames = 40) {
    start();
    isWorldLoaded = true;
    ground = 59.0F;
    boxCount = 0;
    for (const Box &box : things) {
        boxes[boxCount++] = box;
    }
    useBoxes();
    CHECK(Player::teleport(target, Arrival::OnFloor));
    test::frames(frames);
    CHECK(!Player::isTeleporting());
    CHECK_EQUAL(placedAt().z, 60.0F);
    return (placedAt() - target).horizontalLength();
}

} // namespace

TEST(standsInFrontOfAThingAndNotInIt) {
    CHECK_EQUAL(goAmong({}), 0.0F);
    const float away = goAmong({boxAt(-0.5F, 0.5F, -0.5F, 0.5F)});
    CHECK(away > 1.5F && away < 1.7F);
    const float further = goAmong({boxAt(-2.0F, 2.0F, -2.0F, 2.0F)}); /* bigger */
    CHECK(further > 3.0F && further < 5.1F);

    /* On the south side of a wall, and something else stands to the south-east. */
    goAmong({boxAt(-0.4F, 0.4F, -0.1F, 0.4F), boxAt(-20.0F, 20.0F, 0.4F, 0.8F), boxAt(0.6F, 3.0F, -3.0F, -0.6F)});
    CHECK(placedAt().y < target.y - 1.0F);
    CHECK(placedAt().x < target.x + 0.1F);
}

/* A lever on the south wall of a house: in the wall, or on its inner side by some centimetres. */
TEST(standsOutsideForALeverOnTheOuterWall) {
    for (const float north : {0.0F, -0.4F}) {
        for (const bool isKnownHouse : {true, false}) {
            start();
            isWorldLoaded = true;
            static float wall;
            wall = target.y + north;
            boxCount = 0;
            boxes[boxCount++] = {.least = {.x = target.x - 6.0F, .y = wall - 0.15F, .z = 59.0F},
                                 .most = {.x = target.x + 6.0F, .y = wall + 0.15F, .z = 62.0F}};
            useBoxes();
            test::put(
                natives::surfaceHeight, +[](NativeContext *context) {
                    Vec3 from;
                    std::memcpy(&from, context->args, sizeof from);
                    const bool isHouse = from.y > wall - 0.3F && from.y < wall + 8.0F && __builtin_fabsf(from.x - target.x) < 6.0F;
                    const float height = isHouse && from.z > 62.5F ? 62.5F : 59.0F;
                    std::memcpy(context->args[3].p, &height, sizeof height);
                    context->result[0].u = 1;
                });
            CHECK(Player::teleport(target, isKnownHouse ? Arrival::Outside : Arrival::OnFloor));
            test::frames(60);
            CHECK(!Player::isTeleporting());
            CHECK_EQUAL(placedAt().z, 60.0F);
            if (isKnownHouse) {
                CHECK(placedAt().y < wall - 0.6F);
            }
        }
    }
    start(); /* already under the sky, and free */
    isWorldLoaded = true;
    ground = 59.0F;
    boxCount = 0;
    useBoxes();
    CHECK(Player::teleport(target, Arrival::Outside));
    test::frames(60);
    CHECK_EQUAL((placedAt() - target).horizontalLength(), 0.0F);
}

TEST(staysInANarrowRoomAndNextToAWall) {
    CHECK_EQUAL(goAmong({boxAt(-0.9F, -0.6F, -0.9F, 0.9F), boxAt(0.6F, 0.9F, -0.9F, 0.9F), boxAt(-0.9F, 0.9F, -0.9F, -0.6F),
                         boxAt(-0.9F, 0.9F, 0.6F, 0.9F)}),
                0.0F);
    CHECK_EQUAL(goAmong({boxAt(-20.0F, 20.0F, 0.5F, 0.8F)}), 0.0F);
}

TEST(stepsOutOfAThingThatLoadsLater) {
    static Vec3 player;
    const auto stand = [](const Vec3 &where) {
        player = where;
        test::put(natives::entityPosition, +[](NativeContext *context) { std::memcpy(context->result, &player, sizeof player); });
    };
    for (const bool walks : {false, true}) {
        start();
        stand(target);
        isWorldLoaded = true;
        ground = 59.0F;
        boxCount = 0;
        useBoxes();
        CHECK(Player::teleport(target, Arrival::OnFloor));
        test::frames(30);
        CHECK(!Player::isTeleporting());
        if (walks) {
            stand(target + Vec3{.x = 2.0F});
        }
        test::frames(20);
        boxes[boxCount++] = boxAt(-0.5F, 0.5F, -0.5F, 0.5F);
        stand(player);
        test::frames(40);
        const float away = (placedAt() - target).horizontalLength();
        CHECK(walks ? away == 0.0F : away > 1.5F);
    }
}

TEST(goesOutsideWhenThereIsNoFloor) {
    start();
    isWorldLoaded = true;
    ground = 10.0F; /* far below */
    CHECK(Player::teleport(target, Arrival::OnFloor));
    CHECK_EQUAL(Place::count, 1); /* there at once, so that the floor loads */
    test::frames(310);
    CHECK_EQUAL(placedAt().x, 100.0F);
    CHECK_EQUAL(placedAt().z, 11.0F);
    CHECK(!Player::isTeleporting());

    isWorldLoaded = false; /* nothing at all there */
    CHECK(Player::teleport(target, Arrival::OnFloor));
    test::frames(710);
    CHECK_EQUAL(placedAt().x, fake::playerPosition.x);
    CHECK(test::game.help.find("nothing to stand on") != std::string::npos);
    CHECK(!Player::isTeleporting());
}

TEST(goesAlongTheGround) {
    constexpr float slope = 0.4F;
    constexpr Vec3 start = {.x = 10.0F, .z = 5.0F}; /* the middle of a person */
    static float cliff;
    cliff = 1000.0F;
    test::start();
    test::put(
        natives::surfaceHeight, +[](NativeContext *context) {
            Vec3 from;
            std::memcpy(&from, context->args, sizeof from);
            const float height = from.x > cliff ? -80.0F : from.x * slope;
            std::memcpy(context->args[3].p, &height, sizeof height);
            context->result[0].u = height <= from.z ? 1 : 0;
        });
    const Vec3 up = alongGround(start, {.x = 6.0F});
    CHECK(__builtin_fabsf(up.x - 16.0F) < 0.01F);
    CHECK(__builtin_fabsf(up.z - (16.0F * slope)) < 0.01F);

    const Vec3 down = alongGround(start, {.x = -6.0F});
    CHECK(__builtin_fabsf(down.z - (4.0F * slope)) < 0.01F);

    cliff = 13.0F;
    CHECK(alongGround(start, {.x = 6.0F}).z > 4.0F); /* not to the bottom */

    const Vec3 inTheAir = alongGround({.x = 10.0F, .z = 50.0F}, {.x = 6.0F});
    CHECK_EQUAL(inTheAir.z, 50.0F);
}

namespace {

/* A building of 60 by 60 m around the target, 30 m high, with a lower part to the east and another building to the
 * north of it. The street goes up to the west. */
struct Town {
    float half = 30.0F;
    float street = 5.0F;
    float slope = 0.0F;
    float seen = 1000.0F; /* how far the world is loaded */
};
Town town;
int32_t looks;

float townHeight(const Vec3 &place) {
    const float x = place.x - target.x;
    const float y = place.y - target.y;
    const float street = town.street - (x * town.slope);
    if (town.half == 0.0F) {
        return street;
    }
    const bool isTower = __builtin_fabsf(x) < town.half && __builtin_fabsf(y) < town.half;
    const bool isAnnex = x >= town.half && x < town.half + 20.0F && __builtin_fabsf(y) < town.half;
    const bool isOther = y > town.half + 6.0F && y < 120.0F;
    return isTower ? town.street + 30.0F : isAnnex ? town.street + 10.0F : isOther ? town.street + 20.0F : street;
}

void startTown(const Town &with, Arrival arrival = Arrival::Beside) {
    start();
    town = with;
    Stop::use();
    looks = 0;
    test::put(
        natives::surfaceHeight, +[](NativeContext *context) {
            Vec3 from;
            std::memcpy(&from, context->args, sizeof from);
            looks++;
            if ((from - target).horizontalLength() < town.seen) {
                const float height = townHeight(from);
                std::memcpy(context->args[3].p, &height, sizeof height);
                context->result[0].u = 1;
            }
        });
    CHECK(Player::teleport(target, arrival));
    int32_t most = 0;
    int32_t frames = 0;
    float speed = 0.0F; /* falls although it is frozen, as on a console */
    float lowest = 0.0F;
    int32_t stops = Stop::count;
    int32_t moves = Place::count;
    float fallen = 0.0F;
    for (int32_t i = 0; i < 400 && Player::isTeleporting(); i++) {
        const int32_t before = looks;
        test::frame();
        most = looks - before > most ? looks - before : most;
        frames++;
        speed = Stop::count > stops ? 0.0F : speed + (gravity / 30.0F);
        fallen = Place::count > moves ? 0.0F : fallen + (speed / 30.0F);
        lowest = fallen > lowest ? fallen : lowest;
        stops = Stop::count;
        moves = Place::count;
    }
    CHECK(!Player::isTeleporting());
    CHECK(most <= 41); /* not too much in one frame */
    CHECK(frames < (with.street > 0.0F ? 60 : 150)); /* it looks three times when all is water */
    CHECK(lowest < 1.0F);
    CHECK_EQUAL(Stop::argument<Vec3>(2).length(), 0.0F);
    CHECK_EQUAL(Freeze::args[2].u, 0);
}

} // namespace

TEST(landsBesideABuilding) {
    startTown({});
    Vec3 way = placedAt() - target;
    CHECK(__builtin_fabsf(placedAt().z - 6.0F) < 0.01F);
    CHECK(way.horizontalLength() > 31.0F && way.horizontalLength() < 45.0F); /* at the wall, but not in it */

    startTown({}, Arrival::View);
    way = placedAt() - target;
    CHECK(__builtin_fabsf(placedAt().z - 6.0F) < 0.01F);
    CHECK(way.horizontalLength() > 40.0F && way.horizontalLength() < 80.0F); /* off the roof, with a view of it */
    CHECK(test::game.help.find("m ") != std::string::npos);

    startTown({.slope = 0.2F}, Arrival::View); /* a hill is not a wall */
    way = placedAt() - target;
    CHECK(__builtin_fabsf(placedAt().z - 1.0F - townHeight(placedAt())) < 0.01F);
    CHECK(placedAt().z < 25.0F && way.horizontalLength() > 40.0F && way.horizontalLength() < 80.0F);
}

TEST(landsInTheMiddleWithoutABuilding) {
    for (const float slope : {0.0F, 0.3F}) {
        startTown({.half = 0.0F, .slope = slope});
        CHECK_EQUAL(placedAt().x, target.x);
        CHECK_EQUAL(placedAt().y, target.y);
        CHECK_EQUAL(placedAt().z, 6.0F);
    }
}

TEST(landsOnTheRoofWhenThereIsNoStreet) {
    startTown({.seen = 20.0F}); /* only the roof is loaded, so it looks like the ground */
    CHECK_EQUAL(placedAt().z, 36.0F);
    startTown({.street = 0.0F}); /* water all around, only the roofs are dry */
    CHECK(placedAt().z > 10.0F);
}

namespace {

/* Goes on until it has arrived. */
void travel(const Vec3 &place, Arrival arrival, Floor floor = Floor::Street) {
    CHECK(Player::teleport(place, arrival, floor));
    for (int32_t i = 0; i < 700 && Player::isTeleporting(); i++) {
        test::frame();
    }
    CHECK(!Player::isTeleporting());
}

/* A house of 40 by 40 m with a cellar, three floors and a roof, on a street at 5 m. */
constexpr float houseFloors[] = {17.0F, 13.0F, 9.0F, 5.2F, 1.0F};

void startHouse() {
    start();
    test::put(
        natives::surfaceHeight, +[](NativeContext *context) {
            Vec3 from;
            std::memcpy(&from, context->args, sizeof from);
            const Vec3 way = from - target;
            float height = 5.0F;
            if (__builtin_fabsf(way.x) < 20.0F && __builtin_fabsf(way.y) < 20.0F) {
                height = -1000.0F;
                for (const float floor : houseFloors) {
                    if (floor <= from.z && floor > height) {
                        height = floor;
                    }
                }
            }
            if (height < from.z && height > -1000.0F) {
                std::memcpy(context->args[3].p, &height, sizeof height);
                context->result[0].u = 1;
            }
        });
}

using Heading = test::Recorded<natives::entitySetHeading>;

} // namespace

TEST(standsOnTheRightFloorOfAHouse) {
    constexpr struct {
        Floor floor;
        float height;
    } cases[] = {{Floor::Street, 5.2F}, {Floor::Second, 9.0F}, {Floor::Third, 13.0F}, {Floor::Top, 13.0F}, {Floor::Below, 1.0F}};
    for (const auto &one : cases) {
        startHouse();
        travel(target, Arrival::Inside, one.floor);
        CHECK_EQUAL(placedAt().x, target.x);
        CHECK_EQUAL(placedAt().y, target.y);
        CHECK(__builtin_fabsf(placedAt().z - one.height - 1.0F) < 0.01F);
    }
    startHouse();
    travel(target + Vec3{.x = 60.0F}, Arrival::Inside, Floor::Second); /* no house there */
    CHECK(__builtin_fabsf(placedAt().z - 6.0F) < 0.01F);
}

TEST(standsBesideASolidHouse) {
    startTown({}); /* nothing below its roof */
    test::frames(5);
    travel(target, Arrival::Inside);
    CHECK((placedAt() - target).horizontalLength() > 30.0F);
    CHECK(__builtin_fabsf(placedAt().z - 6.0F) < 0.01F);
}

TEST(looksAtAThingFromSomeMetresAway) {
    startHouse();
    Heading::use();
    const Vec3 thing = target + Vec3{.x = 90.0F};
    travel(thing, Arrival::View);
    Vec3 way = thing - placedAt();
    CHECK(__builtin_fabsf(way.horizontalLength() - 8.0F) < 0.1F);
    CHECK_EQUAL(Heading::count, 2); /* also while it looks around */
    CHECK(__builtin_fabsf(Heading::argument<float>(2) - (withinTurn(headingOf(way.x, way.y)) / degree)) < 0.1F);

    /* Inside, on the second floor. */
    startHouse();
    travel({.x = target.x, .y = target.y, .z = 10.5F}, Arrival::ViewOnFloor);
    way = target - placedAt();
    CHECK(__builtin_fabsf(way.horizontalLength() - 8.0F) < 0.1F);
    CHECK(__builtin_fabsf(placedAt().z - 10.0F) < 0.01F);
}

TEST(waitsWhereAThingIsMostOftenSeenFrom) {
    startHouse();
    const Vec3 thing = target + Vec3{.x = 90.0F};
    CHECK(Player::teleport(thing, Arrival::View));
    const Vec3 first = placedAt();
    CHECK(__builtin_fabsf((first - thing).horizontalLength() - 8.0F) < 0.01F);
    Vec3 onGround;
    for (int32_t i = 0; i < 200 && Player::isTeleporting(); i++) {
        test::frame();
        CHECK((placedAt() - first).horizontalLength() < 0.1F); /* no second jump */
        onGround = i == 20 ? placedAt() : onGround;
    }
    CHECK(!Player::isTeleporting());
    CHECK(placedAt().distance(onGround) < 0.1F);
}

TEST(aSmallThingOnAMountainIsSeenFromNearby) {
    for (const bool isSmall : {false, true}) {
        start();
        test::put(
            natives::surfaceHeight, +[](NativeContext *context) {
                Vec3 from;
                std::memcpy(&from, context->args, sizeof from);
                const float away = (from - target).horizontalLength();
                /* An arch on a top of 25 m, with a cliff around it. */
                const float height = away < 2.0F ? 48.0F : away < 25.0F ? 40.0F : 26.0F;
                std::memcpy(context->args[3].p, &height, sizeof height);
                context->result[0].u = 1;
            });
        travel(target, isSmall ? Arrival::NearView : Arrival::View);
        const float away = (placedAt() - target).horizontalLength();
        CHECK(isSmall ? away < 12.1F : away > 25.0F);
        CHECK(__builtin_fabsf(placedAt().z - (isSmall ? 41.0F : 27.0F)) < 0.01F);
    }
}

TEST(staysAtATinyIsland) {
    static float sand; /* how far the island goes to the east */
    for (const float size : {14.0F, 0.0F}) {
        start();
        sand = size;
        test::put(
            natives::surfaceHeight, +[](NativeContext *context) {
                Vec3 from;
                std::memcpy(&from, context->args, sizeof from);
                const Vec3 way = from - target;
                const float away = way.horizontalLength();
                const bool isSand = way.x > 3.0F && way.x < sand && __builtin_fabsf(way.y) < 5.0F;
                /* Low ground in the middle, a bit higher to the south, and dry land 100 m away. */
                const float height = away > 95.0F ? 2.0F : isSand ? 0.9F : way.y < -3.0F && away < 20.0F ? 0.4F : 0.1F;
                std::memcpy(context->args[3].p, &height, sizeof height);
                context->result[0].u = 1;
            });
        travel(target, Arrival::View);
        CHECK((placedAt() - target).horizontalLength() < 20.1F);
        CHECK((placedAt() - target).horizontalLength() > 3.0F);
        CHECK(__builtin_fabsf(placedAt().z - (size > 0.0F ? 1.9F : 1.4F)) < 0.01F);
    }
}

TEST(aWallIsNoGoodForAView) {
    startHouse();
    static Vec3 thing;
    thing = target + Vec3{.x = 90.0F};
    /* A wall just north of it. */
    static RayEnd found;
    test::put(
        natives::rayStart, +[](NativeContext *context) {
            Vec3 from;
            std::memcpy(&from, context->args, sizeof from);
            found = {.hit = from.y > thing.y - 1.0F, .position = from};
            context->result[0].i = 1;
        });
    test::put(
        natives::rayResult, +[](NativeContext *context) {
            const int32_t hit = found.hit ? 1 : 0;
            std::memcpy(context->args[1].p, &hit, sizeof hit);
            std::memcpy(context->args[2].p, &found.position, sizeof found.position);
            context->result[0].i = 2;
        });
    travel(thing, Arrival::View);
    CHECK(placedAt().y < thing.y - 1.0F);
}

namespace {

/* Where the way from one place to the other enters the house of startHouse(), or false. */
bool entersHouse(const Vec3 &from, const Vec3 &to, Vec3 &where) {
    constexpr float half = 20.0F;
    const Vec3 start = from - target;
    const Vec3 way = to - from;
    float first = 0.0F;
    float last = 1.0F;
    const float starts[] = {start.x, start.y};
    const float ways[] = {way.x, way.y};
    for (int32_t i = 0; i < 2; i++) {
        if (__builtin_fabsf(ways[i]) < 0.0001F) {
            if (__builtin_fabsf(starts[i]) > half) {
                return false;
            }
            continue;
        }
        const float a = (-half - starts[i]) / ways[i];
        const float b = (half - starts[i]) / ways[i];
        first = __builtin_fmaxf(first, __builtin_fminf(a, b));
        last = __builtin_fminf(last, __builtin_fmaxf(a, b));
    }
    where = from + (way * first);
    return first <= last;
}

} // namespace

/* On the south wall, below the edge of the roof: seen from the sky, the roof is what is there. */
TEST(standsInFrontOfArtOnAWall) {
    startHouse();
    Heading::use();
    static RayEnd found;
    test::put(
        natives::rayStart, +[](NativeContext *context) {
            Vec3 from;
            Vec3 to;
            std::memcpy(&from, context->args, sizeof from);
            std::memcpy(&to, static_cast<const void *>(&context->args[2]), sizeof to);
            found = {};
            found.hit = entersHouse(from, to, found.position);
            context->result[0].i = 1;
        });
    test::put(
        natives::rayResult, +[](NativeContext *context) {
            const int32_t hit = found.hit ? 1 : 0;
            std::memcpy(context->args[1].p, &hit, sizeof hit);
            std::memcpy(context->args[2].p, &found.position, sizeof found.position);
            context->result[0].i = 2;
        });
    const Vec3 art = {.x = target.x + 3.0F, .y = target.y - 19.9F, .z = 6.6F};
    travel(art, Arrival::ArtView);
    const Vec3 way = art - placedAt();
    CHECK(__builtin_fabsf(way.horizontalLength() - 8.0F) < 0.1F);
    CHECK(way.y > 7.0F); /* in front of it, not along the wall */
    CHECK(__builtin_fabsf(placedAt().z - 6.0F) < 0.01F);
    CHECK(__builtin_fabsf(Heading::argument<float>(2) - (withinTurn(headingOf(way.x, way.y)) / degree)) < 0.1F);

    /* Nothing is known of what is in the way, or there is no floor: still somewhere near it. */
    startHouse();
    travel(target + Vec3{.x = 90.0F, .z = 200.0F}, Arrival::ArtView);
    CHECK((placedAt() - target - Vec3{.x = 90.0F}).horizontalLength() < 20.1F);
    CHECK(__builtin_fabsf(placedAt().z - 6.0F) < 0.01F);
}

TEST(loadingStopsSeatRetriesAndDoesNotMoveTheNewPlayer) {
    using Seat = test::Recorded<natives::pedSeat>;
    using Cars = test::FakeEntities<2>;
    using Health = test::Recorded<natives::entityHealth>;
    start();
    Cars::use(EntityKind::Vehicle);
    Cars::set(0, 0x100, 1);
    Seat::use();
    Health::use();
    Health::result = 200;
    test::frame();
    Player::current().enter(Vehicle(Cars::handle(0)));
    CHECK(Player::teleport(target, Arrival::Ground));
    test::frames(2);
    test::game.loading = 1;
    test::frame();
    isWorldLoaded = true;
    test::game.loading = 0;
    test::frames(100);
    CHECK_EQUAL(Seat::count, 0);
    CHECK_EQUAL(Place::count, 1);
    CHECK_EQUAL(Freeze::args[2].u, 0);
    CHECK(!Player::isTeleporting());
    CHECK(!Player::teleportBack());
}

TEST(loadingForgetsThePreviousTeleportDestination) {
    start();
    isWorldLoaded = true;
    CHECK(Player::teleport(target, Arrival::Ground));
    test::frames(80);
    CHECK(!Player::isTeleporting());
    test::game.loading = 1;
    test::frame();
    test::game.loading = 0;
    test::frames(40);
    CHECK(!Player::teleportBack());
}

/* --- With a vehicle ---------------------------------------------------------------------------- */

namespace {

using Rig = test::FakeEntities<3>;
constexpr int32_t car = 0;
constexpr int32_t trailer = 1;
alignas(8) uint8_t shapes[3][0x80]; /* what each was made from */
Vec3 places[3];
bool isHooked;
int32_t hooks;
bool letsGo; /* the game does so in its next frame */
bool isTrailerFrozen;
int32_t detached;

int32_t slotOf(const NativeContext *context) {
    return static_cast<int32_t>(context->args[0].u - Rig::firstHandle);
}

void addVehicle(int32_t slot, VehicleModel model, const Vec3 &half, const Vec3 &place) {
    const auto hash = static_cast<uint64_t>(model);
    const Vec3 least = half * -1.0F;
    std::memcpy(shapes[slot] + 0x30, &least, sizeof least);
    std::memcpy(shapes[slot] + 0x40, &half, sizeof half);
    std::memcpy(shapes[slot] + 0x60, &hash, sizeof hash);
    Rig::set(slot, 0x20, static_cast<const uint8_t *>(shapes[slot]));
    Rig::set(slot, fake::kindField, EntityKind::Vehicle);
    Rig::set(slot, fake::forwardField, Vec3{.y = 1.0F});
    Rig::set(slot, 0x100, place);
    Rig::set(slot, 0x120, slot + 1);
    places[slot] = place;
}

/* A car at 0 on flat ground at 59, in the direction north. */
void startDriving(std::initializer_list<Box> things) {
    start();
    isWorldLoaded = true;
    ground = 59.0F;
    boxCount = 0;
    boxes[boxCount++] = {.least = {.x = -5000.0F, .y = -5000.0F, .z = 0.0F}, .most = {.x = 5000.0F, .y = 5000.0F, .z = 59.0F}};
    for (const Box &box : things) {
        boxes[boxCount++] = box;
    }
    useBoxes();
    Rig::use(EntityKind::Vehicle);
    test::put(values::entityArchetype, 0x20);
    test::put(values::archetypeModel, 0x60);
    test::put(values::entityPlace, 0x100);
    test::put(values::entityCell, 0x118);
    test::put(values::entityId, 0x120);
    addVehicle(car, VehicleModel::Granger, {.x = 1.0F, .y = 2.5F, .z = 1.0F}, {.z = 60.0F});
    test::put(natives::pedVehicle, +[](NativeContext *context) {
        const Handle handle = Rig::handle(car);
        std::memcpy(context->result, &handle, sizeof handle);
    });
    test::put(natives::entityPosition, +[](NativeContext *context) {
        const int32_t slot = slotOf(context);
        const Vec3 place = slot >= 0 && slot < 3 ? places[slot] : Vec3{};
        std::memcpy(context->result, &place, sizeof place);
    });
    test::put(natives::entityMove, +[](NativeContext *context) {
        Vec3 place;
        std::memcpy(&place, &context->args[2], sizeof place);
        const int32_t slot = slotOf(context);
        if (slot >= 0 && slot < 3) {
            places[slot] = place;
            Rig::set(slot, 0x100, place);
        }
    });
    test::put(natives::entityFreeze, +[](NativeContext *context) {
        if (slotOf(context) == trailer) {
            isTrailerFrozen = context->args[2].u != 0;
        }
    });
    test::put(natives::entityDetach, +[](NativeContext *) { detached++; });
    test::putRest(needs<natives::entitySetVelocity, natives::entityWake, natives::entityVelocity, natives::vehicleOnGround>);
    detached = 0;
}

void addTrailer() {
    addVehicle(trailer, VehicleModel::BoatTrailer, {.x = 1.0F, .y = 3.0F, .z = 0.5F}, {.y = -6.0F, .z = 59.5F});
    isHooked = letsGo = true;
    isTrailerFrozen = false;
    hooks = 0;
    test::put(natives::vehicleHasTrailer, +[](NativeContext *context) { context->result[0].u = isHooked ? 1 : 0; });
    test::put(natives::vehicleDetachTrailer, +[](NativeContext *) { isHooked = !letsGo; });
    test::put(natives::vehicleAttachTrailer, +[](NativeContext *context) {
        hooks++;
        isHooked = context->args[2].u == Rig::handle(trailer).lo;
    });
}

void arrive(int32_t most = 400) {
    CHECK(Player::isTeleporting());
    for (int32_t i = 0; i < most && Player::isTeleporting(); i++) {
        test::frame();
    }
    CHECK(!Player::isTeleporting());
}

/* Whether the body of the car, which points to the north or the east, is in a box. */
bool isInAnything(const Vec3 &place) {
    for (int32_t i = 1; i < boxCount; i++) {
        if (place.x + 1.0F > boxes[i].least.x && place.x - 1.0F < boxes[i].most.x && place.y + 1.0F > boxes[i].least.y &&
            place.y - 1.0F < boxes[i].most.y) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST(aVehicleStaysAtAFreePlace) {
    startDriving({});
    CHECK(Player::teleport(target, Arrival::OnFloor));
    arrive();
    CHECK_EQUAL((places[car] - target).horizontalLength(), 0.0F);
    CHECK(__builtin_fabsf(places[car].z - 60.15F) < 0.01F); /* its wheels on the ground, whatever its size */
    CHECK_EQUAL(detached, 0);
}

TEST(aVehicleGoesBesideWhatIsThere) {
    startDriving({boxAt(-1.5F, 1.5F, -1.5F, 1.5F)});
    CHECK(Player::teleport(target, Arrival::Ground));
    arrive();
    const float away = (places[car] - target).horizontalLength();
    CHECK(away > 2.4F && away < 12.0F);
    CHECK(!isInAnything(places[car]));

    /* A pole is thin, and is met too. */
    using Heading = test::Recorded<natives::entitySetHeading>;
    startDriving({boxAt(-0.1F, 0.1F, 1.9F, 2.1F)});
    Heading::use();
    CHECK(Player::teleport(target, Arrival::OnFloor));
    arrive();
    CHECK_EQUAL((places[car] - target).horizontalLength(), 0.0F);
    CHECK_EQUAL(static_cast<int32_t>(Heading::args[2].f + 0.5F), 270); /* turned to the east, there is room */
}

TEST(aVehicleDoesNotGoBehindAWall) {
    /* The target is close to the west side of a long wall. */
    startDriving({{.least = target + Vec3{.x = 0.5F, .y = -80.0F, .z = -1.0F}, .most = target + Vec3{.x = 0.8F, .y = 80.0F, .z = 3.0F}}});
    CHECK(Player::teleport(target, Arrival::OnFloor));
    arrive();
    CHECK(places[car].x < target.x - 0.4F);
}

TEST(aVehicleWithoutAnyRoomArrivesAllTheSame) {
    startDriving({{.least = target + Vec3{.x = -90.0F, .y = -90.0F, .z = -0.8F}, .most = target + Vec3{.x = 90.0F, .y = 90.0F, .z = 0.4F}}});
    CHECK(Player::teleport(target, Arrival::OnFloor));
    arrive();
    CHECK_EQUAL((places[car] - target).horizontalLength(), 0.0F);
}

namespace {

/* What is below a place are the tops of the boxes, so that the rays and the heights agree. */
void useTops() {
    test::put(natives::surfaceHeight, +[](NativeContext *context) {
        Vec3 from;
        std::memcpy(&from, context->args, sizeof from);
        float height = -1000.0F;
        for (int32_t i = 0; i < boxCount; i++) {
            const Box &box = boxes[i];
            const bool isOver = from.x >= box.least.x && from.x <= box.most.x && from.y >= box.least.y && from.y <= box.most.y;
            height = isOver && box.most.z <= from.z && box.most.z > height ? box.most.z : height;
        }
        if (height > -1000.0F) {
            std::memcpy(context->args[3].p, &height, sizeof height);
            context->result[0].u = 1;
        }
    });
}

/* From `bottom` to `top` over the ground at 59. */
Box blockAt(float west, float east, float south, float north, float bottom, float top) {
    return {.least = {.x = target.x + west, .y = target.y + south, .z = 59.0F + bottom},
            .most = {.x = target.x + east, .y = target.y + north, .z = 59.0F + top}};
}

float awayFromTarget(const Vec3 &place) {
    return (place - target).horizontalLength();
}

} // namespace

namespace {

/* The sea at 0 instead of the ground, and a low coast in the east. */
void useSea(float coast, float height = 2.0F) {
    boxes[0] = {.least = {.x = -5000.0F, .y = -5000.0F, .z = -9.0F}, .most = {.x = 5000.0F, .y = 5000.0F, .z = 0.0F}};
    boxes[boxCount++] = {.least = {.x = target.x + coast, .y = -5000.0F, .z = -9.0F}, .most = {.x = 5000.0F, .y = 5000.0F, .z = height}};
    useTops();
}

} // namespace

/* The loot crate of 1.53.0 test 4: 10 m over the water, which made the coast some 150 m away the only street. */
TEST(aVehicleDoesNotGoToAFarCoast) {
    for (const Arrival arrival : {Arrival::Inside, Arrival::Beside}) {
        startDriving({blockAt(-30.0F, 30.0F, -30.0F, 30.0F, -59.0F, -47.0F)});
        useSea(150.0F);
        CHECK(Player::teleport(target, arrival));
        arrive();
        CHECK(awayFromTarget(places[car]) < 1.0F);
        CHECK(__builtin_fabsf(places[car].z - 13.15F) < 0.01F);

        /* With a pier around it, which is nearer and lower. */
        startDriving({blockAt(-10.0F, 10.0F, -10.0F, 10.0F, -59.0F, -47.0F), blockAt(-30.0F, 30.0F, -30.0F, 30.0F, -59.0F, -55.0F)});
        useSea(150.0F);
        CHECK(Player::teleport(target, arrival));
        arrive();
        CHECK(awayFromTarget(places[car]) > 10.0F && awayFromTarget(places[car]) < 30.0F);
        CHECK(__builtin_fabsf(places[car].z - 5.15F) < 0.01F);
    }
}

/* The same on land: a large plateau. */
TEST(aVehicleDoesNotEndFarFromAPlaceWithoutAHeight) {
    for (const Arrival arrival : {Arrival::Inside, Arrival::Beside}) {
        startDriving({blockAt(-100.0F, 100.0F, -100.0F, 100.0F, 0.0F, 10.0F)});
        useTops();
        CHECK(Player::teleport(target, arrival));
        arrive();
        CHECK(awayFromTarget(places[car]) < 1.0F);
        CHECK(__builtin_fabsf(places[car].z - 70.15F) < 0.01F);

        /* A yard next to it that is lower, though not as low as the street. */
        startDriving({blockAt(-100.0F, 10.0F, -100.0F, 100.0F, 0.0F, 10.0F), blockAt(10.0F, 100.0F, -100.0F, 100.0F, 0.0F, 6.0F)});
        useTops();
        CHECK(Player::teleport(target, arrival));
        arrive();
        CHECK(awayFromTarget(places[car]) > 10.0F && awayFromTarget(places[car]) < 50.0F);
        CHECK(__builtin_fabsf(places[car].z - 66.15F) < 0.01F);
        CHECK(test::game.help.find("m ") != std::string::npos); /* says where the place is */
    }
}

TEST(aStreetThatIsNearIsStillTaken) {
    startDriving({blockAt(-40.0F, 40.0F, -40.0F, 40.0F, 0.0F, 10.0F)});
    useTops();
    CHECK(Player::teleport(target, Arrival::Inside));
    arrive();
    CHECK(awayFromTarget(places[car]) > 40.0F && awayFromTarget(places[car]) < 60.0F);
    CHECK(__builtin_fabsf(places[car].z - 60.15F) < 0.01F);
}

TEST(aPersonDoesNotEndFarFromAPlaceWithoutAHeight) {
    for (const Arrival arrival : {Arrival::Beside, Arrival::View, Arrival::NearView}) {
        start();
        boxCount = 0;
        boxes[boxCount++] = {.least = {.x = -5000.0F, .y = -5000.0F}, .most = {.x = 5000.0F, .y = 5000.0F, .z = 59.0F}};
        boxes[boxCount++] = blockAt(-100.0F, 100.0F, -100.0F, 100.0F, 0.0F, 10.0F);
        useTops();
        travel(target, arrival);
        CHECK(awayFromTarget(placedAt()) < 30.0F);
        CHECK_EQUAL(placedAt().z, 70.0F);
    }

    /* A large hall: the floor below its roof is still the one that is as high as the street outside. */
    start();
    boxes[1] = blockAt(-100.0F, 100.0F, -100.0F, 100.0F, 9.0F, 10.0F);
    useTops();
    travel(target, Arrival::Inside);
    CHECK_EQUAL(awayFromTarget(placedAt()), 0.0F);
    CHECK_EQUAL(placedAt().z, 60.0F);
}

/* A waypoint in the sea: for a car nothing is nearer than the shore. A boat stays on the water. */
TEST(aPlaceInTheSeaEndsAtTheNearestShore) {
    for (const float height : {2.0F, 10.0F}) {
        startDriving({});
        useSea(82.0F, height);
        CHECK(Player::teleport(target, Arrival::Beside));
        arrive();
        CHECK(awayFromTarget(places[car]) > 82.0F && awayFromTarget(places[car]) < 95.0F);
        CHECK(__builtin_fabsf(places[car].z - height - 1.15F) < 0.01F);
    }
    startDriving({});
    addVehicle(car, VehicleModel::Speeder700GT, {.x = 1.0F, .y = 2.5F, .z = 1.0F}, {.z = 60.0F});
    useSea(82.0F);
    CHECK(Player::teleport(target, Arrival::Beside));
    arrive();
    CHECK_EQUAL(awayFromTarget(places[car]), 0.0F);
}

TEST(aVehicleInTheAirStaysThere) {
    startDriving({});
    CHECK(Player::teleport(target + Vec3{.z = 150.0F}));
    arrive();
    CHECK_EQUAL(places[car].z, target.z + 150.0F);
}

TEST(theTrailerComesAlong) {
    startDriving({});
    addTrailer();
    CHECK(Player::teleport(target, Arrival::OnFloor));
    test::frames(5);
    CHECK(!isHooked);
    CHECK(isTrailerFrozen);
    CHECK((places[trailer] - places[car]).horizontalLength() < 1.0F); /* near, or the game may take it away */
    arrive();
    CHECK_EQUAL((places[car] - target).horizontalLength(), 0.0F);
    CHECK(__builtin_fabsf(places[trailer].y - (target.y - 6.0F)) < 0.01F);
    CHECK(__builtin_fabsf(places[trailer].z - 59.65F) < 0.01F);
    CHECK(!isTrailerFrozen);
    CHECK(isHooked);
    test::frames(60);
    CHECK_EQUAL(hooks, 1);
}

TEST(theTrailerNeedsRoomToo) {
    startDriving({boxAt(-3.0F, 3.0F, -9.0F, -5.0F)});
    addTrailer();
    CHECK(Player::teleport(target, Arrival::OnFloor));
    arrive();
    CHECK(isHooked);
    CHECK(!isInAnything(places[trailer]));
    CHECK(!isInAnything(places[car]));
}

TEST(aTrailerWithoutRoomStaysWhereItWas) {
    /* Walls all round, with room for the car only. */
    startDriving({boxAt(-60.0F, 60.0F, 3.0F, 60.0F), boxAt(-60.0F, 60.0F, -60.0F, -3.0F), boxAt(-60.0F, -2.0F, -60.0F, 60.0F),
                  boxAt(2.0F, 60.0F, -60.0F, 60.0F)});
    addTrailer();
    test::put(natives::surfaceHeight, +[](NativeContext *context) { /* the walls are houses */
        Vec3 from;
        std::memcpy(&from, context->args, sizeof from);
        const Vec3 way = from - target;
        const bool isHouse = __builtin_fabsf(way.x) < 60.0F && __builtin_fabsf(way.y) < 60.0F &&
                             (__builtin_fabsf(way.x) > 2.0F || __builtin_fabsf(way.y) > 3.0F);
        const float height = isHouse && from.z > 61.5F ? 61.5F : 59.0F;
        std::memcpy(context->args[3].p, &height, sizeof height);
        context->result[0].u = 1;
    });
    CHECK(Player::teleport(target, Arrival::OnFloor));
    arrive();
    CHECK_EQUAL((places[car] - target).horizontalLength(), 0.0F);
    CHECK_EQUAL(places[trailer].y, -6.0F);
    CHECK(!isTrailerFrozen);
    CHECK(!isHooked);
    CHECK(test::game.help.find("trailer") != std::string::npos);
}

TEST(aTrailerThatIsNotLetGoIsLeftToTheGame) {
    startDriving({});
    addTrailer();
    letsGo = false;
    CHECK(Player::teleport(target, Arrival::OnFloor));
    test::frames(5);
    CHECK_EQUAL(places[car].y, 0.0F); /* still waits */
    arrive();
    CHECK_EQUAL((places[car] - target).horizontalLength(), 0.0F);
    CHECK_EQUAL(places[trailer].y, -6.0F);
    CHECK(!isTrailerFrozen);
}

TEST(theTrailerGoesHomeWithTheVehicle) {
    startDriving({});
    addTrailer();
    isWorldLoaded = false;
    CHECK(Player::teleport(target, Arrival::Ground));
    arrive(800);
    CHECK_EQUAL(places[car].y, 0.0F);
    CHECK(__builtin_fabsf(places[trailer].y + 6.0F) < 0.01F);
    CHECK(isHooked);
    CHECK(!isTrailerFrozen);
}

TEST(aLoadLetsGoOfTheTrailer) {
    startDriving({});
    addTrailer();
    isWorldLoaded = false;
    CHECK(Player::teleport(target, Arrival::Ground));
    test::frames(5);
    CHECK(isTrailerFrozen);
    test::game.loading = 1;
    test::frame();
    CHECK(!isTrailerFrozen);
    test::game.loading = 0;
    test::frames(60);
    CHECK_EQUAL(hooks, 0);
}

TEST(aVehicleThatFallsThroughTheGroundComesBackUp) {
    static Vec3 speed;
    startDriving({});
    speed = {};
    test::put(natives::entityVelocity, +[](NativeContext *context) { std::memcpy(context->result, &speed, sizeof speed); });
    test::put(natives::entitySetVelocity, +[](NativeContext *context) { std::memcpy(&speed, &context->args[2], sizeof speed); });
    CHECK(Player::teleport(target, Arrival::OnFloor));
    arrive();
    places[car].z = 52.0F;
    speed = {.z = -9.0F};
    boxes[0].least.z = 58.0F; /* the ground is thin */
    test::frame();
    CHECK(__builtin_fabsf(places[car].z - 60.15F) < 0.01F);
    CHECK_EQUAL(speed.z, 0.0F);
    test::frames(200);
    places[car].z = 52.0F; /* much later it is what the player wants */
    speed = {.z = -9.0F};
    test::frame();
    CHECK_EQUAL(places[car].z, 52.0F);
}

TEST(letsGoOfWhatThePlayerStandsOn) {
    using Detach = test::Recorded<natives::entityDetach>;
    start();
    Detach::use();
    isWorldLoaded = true;
    CHECK(Player::teleport(target));
    CHECK_EQUAL(Detach::count, 1);
    CHECK_EQUAL(Detach::args[0].u, fake::player.lo);
    CHECK_EQUAL(Detach::args[2].u, 1);
    CHECK_EQUAL(Detach::args[3].u, 1);
    test::frames(20);
    CHECK_EQUAL(Detach::count, 2);
}
