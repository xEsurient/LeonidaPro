#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"

#include "camera/camera.hpp"

#include "ol/ol.hpp"

#include <cmath>
#include <cstring>

using namespace ol;

/* --- Player Camera --------------------------------------------------------------------------- */

namespace {

using FirstPersonSet = test::Recorded<menu::natives::firstPersonSet>;
using FirstPersonOn = test::Recorded<menu::natives::firstPersonOn>;
using GameCameraShown = test::Recorded<menu::natives::gameCameraShown>;
using PedVehicle = test::Recorded<natives::pedVehicle>;
using Entities = test::FakeEntities<4>;

/* The camera of the game, which looks north and is widened by the menu. */
struct FakeCamera {
    using Finish = void(void *camera);

    static constexpr size_t viewField = 0x20;
    static constexpr float normalField = 50.0F;

    const void *functions;
    alignas(16) uint8_t unknown[viewField - 16];
    Vec3 right, forward, up, position;
    float unknown2[4];
    float fieldOfView;

    static void finish(void *camera) {
        auto &self = *static_cast<FakeCamera *>(camera);
        const float angle = heading * degree;
        self.forward = {.x = -sin(angle), .y = cos(angle)};
        constexpr int16_t square[] = {-187, 140}; /* of 32 metres, and the rest */
        self.position = {.x = 5.0F, .y = 5.0F, .z = 5.0F};
        std::memcpy(&self.position.w, square, sizeof square);
        self.fieldOfView = normalField;
    }

    /* Where it is in the world, as the game reads it. */
    [[nodiscard]] Vec3 place() const {
        int16_t square[2];
        std::memcpy(square, &position.w, sizeof square);
        return {.x = position.x + (32.0F * square[0]), .y = position.y + (32.0F * square[1]), .z = position.z};
    }

    /* As the game does in each frame. */
    void update() { static_cast<Finish *const *>(functions)[14](this); }

    [[nodiscard]] bool isNormal() const { return functions == normalTable + 2; }

    static inline float heading; /* degrees; the right stick turns it, and the game walks the player by it */

    static inline Finish *normalTable[26];

    static FakeCamera &use() {
        static FakeCamera camera;
        heading = 0.0F;
        static const FakeCamera *pointer = &camera;
        normalTable[2 + 14] = finish;
        camera.functions = normalTable + 2;
        test::put(menu::addresses::gameCamera, &pointer);
        test::put(menu::addresses::gameCameraClass, normalTable + 2);
        test::put(menu::values::gameCameraView, viewField);
        FirstPersonSet::use();
        FirstPersonOn::use();
        GameCameraShown::use();
        GameCameraShown::result = 1;
        PedVehicle::use();
        Entities::use(EntityKind::Vehicle);
        return camera;
    }
};

} // namespace

TEST(widensTheView) {
    test::start("field_of_view=150");
    FakeCamera &camera = FakeCamera::use();
    test::frame();
    CHECK(!camera.isNormal());
    camera.update();
    CHECK_EQUAL(camera.fieldOfView, 75.0F);
    CHECK_EQUAL(camera.position.y, 5.0F);
}

TEST(givesTheCameraBack) {
    test::start("field_of_view=150");
    FakeCamera &camera = FakeCamera::use();
    test::openMenu();
    CHECK(test::choose("Camera"));
    CHECK(!camera.isNormal());
    CHECK(test::choose("Reset field of view"));
    test::frame();
    CHECK(camera.isNormal());
}

/* Its memory goes, so the camera must not lead there any more. */
TEST(theCameraIsGivenBackWhenAnotherVersionTakesOver) {
    test::start("field_of_view=150");
    FakeCamera &camera = FakeCamera::use();
    test::frame();
    CHECK(!camera.isNormal());
    test::game.host.shared->leave.isAsked = 1;
    test::frames(200);
    CHECK(test::game.host.shared->leave.stage == LeaveBox::Stage::Gone);
    CHECK(camera.isNormal());
}

TEST(movesBackOnlyBehindVehicles) {
    test::start("driving_view=2");
    FakeCamera &camera = FakeCamera::use();
    test::frame();
    CHECK(camera.isNormal());

    PedVehicle::result = Entities::handle(0).lo;
    test::frame();
    for (int32_t i = 0; i < 200; i++) {
        camera.update();
    }
    CHECK(camera.position.y < 2.1F && camera.position.y > 1.9F);
    CHECK(camera.position.z > 5.4F);

    FirstPersonOn::result = 1;
    test::frame();
    CHECK(camera.isNormal());
}

TEST(staysInFirstPersonOnFoot) {
    constexpr int32_t enough = 20;
    test::start("first_person_on_foot=1");
    FakeCamera::use();
    test::frames(enough);
    CHECK(FirstPersonSet::count > 0);
    CHECK_EQUAL(FirstPersonSet::args[0].u, 1);

    FirstPersonOn::result = 1;
    FirstPersonSet::count = 0;
    test::frames(enough);
    CHECK_EQUAL(FirstPersonSet::count, 0);

    PedVehicle::result = Entities::handle(0).lo; /* where it was not asked for */
    test::frames(enough);
    CHECK_EQUAL(FirstPersonSet::args[0].u, 0);

    FirstPersonOn::result = 0;
    test::frames(enough);
    FirstPersonOn::result = 1; /* the player's own choice */
    FirstPersonSet::count = 0;
    test::frames(enough);
    CHECK_EQUAL(FirstPersonSet::count, 0);
}

/* --- Free, top-down and orbit camera --------------------------------------------------------- */

namespace {

using Focus = test::Recorded<natives::sceneFocus>;
using NoFocus = test::Recorded<natives::focusClear>;
using Freeze = test::Recorded<natives::entityFreeze>;

Vec3 looksAt;

FakeCamera *shownBy;

/* As the game does it: the menu first, then the camera. */
void play(int32_t frames = 1) {
    for (int32_t i = 0; i < frames; i++) {
        test::frame();
        shownBy->update();
    }
}

bool isNear(const Vec3 &a, const Vec3 &b) { return a.distance(b) < 0.05F; }

void openViews() {
    looksAt = {.y = 1.0F};
    stopViews(); /* of the test before */
    test::start();
    shownBy = &FakeCamera::use();
    Focus::use();
    NoFocus::use();
    Freeze::use();
    test::put(addresses::cameraForward, &looksAt);
    test::put(
        natives::cameraPosition,
        +[](NativeContext *context) { std::memcpy(context->result, &fake::playerPosition, sizeof(Vec3)); });
    test::putRest(needs<Player::teleportNeeds, rayNeeds>);
    test::openMenu();
    CHECK(test::choose("Camera"));
    CHECK(test::choose("Free, top-down and orbit camera"));
}

} // namespace

TEST(theFreeCameraStartsAndGivesEverythingBack) {
    openViews();
    CHECK(test::choose("Free cam (Square: land there)"));
    play();
    CHECK(!shownBy->isNormal());
    CHECK(isNear(shownBy->place(), fake::playerPosition));
    CHECK(isNear(shownBy->forward, {.y = 1.0F}));
    CHECK(isNear(shownBy->up, {.z = 1.0F}));
    CHECK_EQUAL(shownBy->fieldOfView, FakeCamera::normalField);
    CHECK_EQUAL(Freeze::args[2].u, 1);
    CHECK(Focus::count > 0);

    CHECK(test::choose("Free cam (Square: land there)"));
    play();
    CHECK(shownBy->isNormal());
    CHECK_EQUAL(shownBy->position.x, 5.0F);
    CHECK_EQUAL(Freeze::args[2].u, 0);
    CHECK_EQUAL(NoFocus::count, 1);
}

TEST(theGameDoesNotSeeTheButtonsOfTheFreeCamera) {
    constexpr uint32_t flying = buttons::playing;
    constexpr Stick pushed = {.x = 100, .y = -90};
    openViews();
    CHECK(test::choose("Free cam (Square: land there)"));
    test::press(test::openCombo);
    test::frames(2);
    CHECK_EQUAL(test::frame(flying & ~test::openCombo & ~buttons::square), flying & ~test::openCombo & ~buttons::square);
    CHECK_EQUAL(test::frame(buttons::options), 0); /* the pause menu */
    test::game.leftStick = pushed;
    test::frames(2);
    CHECK_EQUAL(test::game.seenLeftStick.x, 0);
    CHECK_EQUAL(test::game.seenLeftStick.y, 0);

    test::openMenu();
    test::game.leftStick = {}; /* the menu opens and works all the same */
    CHECK(test::choose("Free cam (Square: land there)"));
    CHECK(test::choose("Top-down cam")); /* the player walks and fights below it */
    test::game.leftStick = pushed;
    test::press(test::openCombo);
    test::frames(2);
    CHECK_EQUAL(test::frame(flying & ~test::openCombo), 0);
    CHECK_EQUAL(test::game.seenLeftStick.x, pushed.x);
    CHECK_EQUAL(test::frame(), 0);
}

TEST(theFreeCameraCanBeInverted) {
    constexpr Stick down = {.y = 100};
    openViews();
    CHECK(test::choose("Free cam (Square: land there)"));
    play();
    const auto lookWith = [](const Stick &stick) {
        for (int32_t i = 0; i < 10; i++) {
            test::frame(0, stick);
        }
        shownBy->update();
        return shownBy->forward.z;
    };
    CHECK(lookWith(down) < -0.1F);
    CHECK(lookWith({.y = -100}) > -0.01F);
    CHECK(test::choose("Invert up and down"));
    CHECK(lookWith(down) > 0.1F);
    test::press(test::openCombo);
    CHECK(test::game.saved.find("free_cam_inverted=1") != std::string::npos);
}

namespace {

/* The place, life and speed of the player, which others can change. */
Vec3 playerAt;
int32_t playerHealth;
using Speed = test::Recorded<natives::entitySetVelocity>;

void openFreeCamera() {
    openViews();
    playerAt = {.x = 100.0F, .y = 50.0F, .z = 10.0F};
    playerHealth = 200;
    Speed::use();
    test::putRest(needs<Entity::velocityNeeds, natives::entityHeight>);
    test::put(
        natives::entityPosition,
        +[](NativeContext *context) { std::memcpy(context->result, &playerAt, sizeof playerAt); });
    test::put(
        natives::entityMove,
        +[](NativeContext *context) { std::memcpy(static_cast<void *>(&playerAt), &context->args[2], sizeof playerAt); });
    test::put(
        natives::entityHealth, +[](NativeContext *context) { context->result[0].i = playerHealth; });
    CHECK(test::choose("Free cam (Square: land there)"));
    play();
}

} // namespace

TEST(thePlayerStaysWhereTheyAreBelowTheFreeCamera) {
    openFreeCamera();
    const Vec3 start = playerAt;
    test::game.leftStick = {.y = -120};
    for (int32_t i = 0; i < 60; i++) {
        playerAt.z -= 0.2F; /* the game lets them fall */
        play();
        CHECK(playerAt.distance(start) < 0.5F);
    }
    test::game.leftStick = {};
    CHECK(shownBy->place().distance(start) > 5.0F); /* the camera went on */

    const Vec3 other = {.x = 900.0F, .y = 50.0F, .z = 10.0F}; /* a teleport of the menu */
    playerAt = other;
    play();
    playerAt.z -= 1.0F;
    play();
    CHECK(isNear(playerAt, other));
}

TEST(thePowersDoNotFollowTheControllerOfTheFreeCamera) {
    static bool isJumping;
    using CanFall = test::Recorded<menu::natives::pedCanRagdoll>;
    openFreeCamera();
    CanFall::use();
    test::put(menu::natives::pedJumping, +[](NativeContext *context) { context->result[0].u = isJumping; });
    test::putRest(needs<Entity::moveNeeds>);
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Player"));
    CHECK(test::choose("Moves"));
    CHECK(test::choose("Super jump"));
    test::press(test::openCombo);
    const auto jumps = [] {
        isJumping = false;
        test::frames(120);
        CanFall::count = 0;
        isJumping = true;
        test::frames(6); /* without a button: Square ends the camera */
        return CanFall::count > 0;
    };
    CHECK(isFlyingCamera());
    CHECK(!jumps());
    stopViews();
    CHECK(jumps()); /* the same again, without the camera */
}

TEST(aVehicleStaysToo) {
    openFreeCamera();
    CHECK(test::choose("Free cam (Square: land there)"));
    play();
    PedVehicle::result = Entities::handle(0).lo;
    CHECK(test::choose("Free cam (Square: land there)"));
    play();
    CHECK_EQUAL(Freeze::args[0].u, Entities::handle(0).lo);
    CHECK_EQUAL(Freeze::args[2].u, 1);

    Freeze::count = 0;
    PedVehicle::result = 0; /* someone pulls the player out */
    play();
    CHECK_EQUAL(Freeze::count, 2);
    CHECK_EQUAL(Freeze::args[0].u, fake::player.lo);
    CHECK_EQUAL(Freeze::args[2].u, 1);
}

TEST(theFreeCameraEndsWhenThePlayerDies) {
    openFreeCamera();
    test::game.leftStick = {.x = 100};
    play(2);
    CHECK_EQUAL(test::game.seenLeftStick.x, 0);
    playerHealth = 0;
    play(3);
    CHECK(shownBy->isNormal());
    CHECK_EQUAL(Freeze::args[2].u, 0);
    CHECK_EQUAL(test::game.seenLeftStick.x, 100);
}

TEST(theStickGoesWhereItPointsFromAbove) {
    constexpr float quarter = 90.0F;
    openViews();
    FakeCamera::heading = -quarter; /* as someone found it: the stick to the left went up in the picture */
    looksAt = {.x = 1.0F};
    CHECK(test::choose("Top-down cam"));
    const auto isRight = [](float heading) {
        const float angle = heading * degree; /* the game: up on the stick goes there */
        const Vec3 ahead = {.x = -sin(angle), .y = cos(angle)};
        const Vec3 side = {.x = cos(angle), .y = sin(angle)};
        for (const Stick stick : {Stick{.x = -127}, Stick{.x = 127}, Stick{.y = -127}, Stick{.y = 127}}) {
            const auto x = static_cast<float>(stick.x);
            const auto y = static_cast<float>(-stick.y);
            const Vec3 walks = (ahead * y) + (side * x);
            if (walks.dot(shownBy->right) * x < 0.0F || walks.dot(shownBy->up) * y < 0.0F ||
                std::abs(walks.dot(shownBy->right) - x) > 1.0F || std::abs(walks.dot(shownBy->up) - y) > 1.0F) {
                return false;
            }
        }
        return true;
    };
    play(3);
    CHECK(isRight(-quarter)); /* at once */
    for (const float heading : {0.0F, 45.0F, 135.0F, 180.0F, 200.0F, 359.0F, 2.0F, 270.0F}) {
        FakeCamera::heading = heading; /* the right stick, or a car that turns */
        play(60);
        CHECK(isRight(heading));
        CHECK(isNear(shownBy->place(), fake::playerPosition + Vec3{.z = 30.0F}));
    }
}

TEST(theIdleCameraIsKeptAwayWithoutTurningTheMap) {
    openViews();
    CHECK(test::choose("Top-down cam"));
    bool isMoved = false;
    for (int32_t i = 0; i < 700; i++) {
        play();
        CHECK_EQUAL(test::game.seenStick.x, 0);
        isMoved = isMoved || test::game.seenStick.y != 0;
    }
    CHECK(isMoved);
}

TEST(looksDownFromAbove) {
    openViews();
    CHECK(test::choose("Top-down cam"));
    play(200);
    CHECK(!shownBy->isNormal());
    CHECK(isNear(shownBy->place(), fake::playerPosition + Vec3{.z = 30.0F}));
    CHECK(shownBy->forward.z < -0.99F);
    CHECK(shownBy->up.y > 0.99F);
    CHECK(isNear(shownBy->right, {.x = 1.0F}));
}

TEST(circlesAroundThePlayer) {
    openViews();
    CHECK(test::choose("Orbit cam (360)"));
    for (int32_t i = 0; i < 100; i++) {
        test::game.clock += 33'333;
        play();
        const Vec3 way = fake::playerPosition + Vec3{.z = 0.5F} - shownBy->place();
        CHECK(isNear(shownBy->forward, way.normalized()));
        CHECK(shownBy->up.z > 0.9F);
        const Vec3 &r = shownBy->right;
        const Vec3 &f = shownBy->forward;
        const Vec3 up = {.x = (r.y * f.z) - (r.z * f.y), .y = (r.z * f.x) - (r.x * f.z), .z = (r.x * f.y) - (r.y * f.x)};
        CHECK(isNear(shownBy->up, up));
    }
}

TEST(onlyOneViewIsOnAtATime) {
    openViews();
    CHECK(test::choose("Free cam (Square: land there)"));
    play();
    CHECK(test::choose("Top-down cam"));
    play();
    CHECK(shownBy->forward.z < -0.99F);
    CHECK_EQUAL(Freeze::args[2].u, 0); /* the player can walk below it */
    resetCamera();
    play();
    CHECK(shownBy->isNormal());
}

TEST(turningEverythingOffAlsoEndsTheViews) {
    openViews();
    CHECK(test::choose("Orbit cam (360)"));
    play();
    test::press(test::openCombo);
    test::openMenu();
    test::press(buttons::circle);
    test::press(buttons::circle);
    test::press(buttons::circle);
    test::openMenu();
    CHECK(test::choose("Turn everything off"));
    play();
    CHECK(shownBy->isNormal());
}

TEST(saysWhenTheGameShowsAnotherCamera) {
    openViews();
    CHECK(test::choose("Free cam (Square: land there)"));
    test::frames(100);
    CHECK(shownBy->isNormal());
    CHECK_EQUAL(Freeze::args[2].u, 0);
    CHECK(test::game.help.find("does not use its normal camera") != std::string::npos);
}

TEST(aLoadingScreenEndsTheFreeCamera) {
    openViews();
    CHECK(test::choose("Free cam (Square: land there)"));
    play();
    CHECK(!shownBy->isNormal());
    test::game.loading = 1;
    play(3);
    CHECK_EQUAL(shownBy->position.x, 5.0F); /* the game's own picture */
    test::game.loading = 0;
    play(60);
    CHECK(shownBy->isNormal());
    CHECK_EQUAL(Freeze::args[2].u, 0);
}
