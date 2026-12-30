#include "player/powers.hpp"

#include "player/moving.hpp"
#include "player/moves.hpp"

#include "common/common.hpp"
#include "common/fight.hpp"
#include "common/sound_loop.hpp"
#include "common/water.hpp"
#include "player/player.hpp"

using namespace ol;
using namespace moving;

namespace moving {

bool sinks;
bool walksUnderWater;

} // namespace moving

namespace powers {

bool hulk;
float leapHeight = 6.0F;

} // namespace powers

namespace {

using powers::hulk;

Vec3 directionTo(const Entity &entity) {
    return (entity.position() - Player::current().position()).horizontal().normalized();
}

/* Where the left stick points, seen from the camera. Nothing when it is let go. */
Vec3 flatStick() {
    constexpr int32_t still = 20;
    const Stick stick = padInput().leftStick;
    const auto part = [](int32_t way) { return way > still || way < -still ? static_cast<float>(way) : 0.0F; };
    const Vec3 ahead = cameraForward().horizontal().normalized();
    const Vec3 right = {.x = ahead.y, .y = -ahead.x};
    return ((ahead * part(-stick.y)) + (right * part(stick.x))).horizontal().normalized();
}

/* --- Hulk: leaps ------------------------------------------------------------------------------- */

/* The jump's animation decides the speed, so this carries the player up, and forward until they land. */
class Leap {
  public:
    void update(const Player &player) {
        constexpr float forwardSpeed = 14.0F; /* metres per second */
        constexpr float onGround = 1.3F;      /* metres */
        const bool isJumping = menu::natives::pedJumping.call<bool>(player);
        if (hulk && isJumping && !wasJumping_) {
            start();
        }
        wasJumping_ = isJumping;
        if (!hulk) {
            stop();
        }
        const float seconds = frameSeconds();
        if (upwards_ > 0.0F) {
            upwards_ = player.moveBy({.z = upwards_ * seconds}) ? upwards_ - (gravity * seconds) : 0.0F;
        }
        if (secondsLeft_ > 0.0F) {
            bracePlayer(); /* they would fall over when they land this fast */
            const bool isInAir = isJumping || player.height() >= onGround;
            const bool goesOn = isInAir && player.moveBy(direction_ * (forwardSpeed * seconds));
            secondsLeft_ = goesOn ? secondsLeft_ - seconds : 0.0F;
        }
    }

    void stop() {
        upwards_ = 0.0F;
        secondsLeft_ = 0.0F;
    }

  private:
    void start() {
        const float speed = __builtin_sqrtf(2.0F * gravity * powers::leapHeight);
        upwards_ = speed;
        direction_ = flatStick();
        secondsLeft_ = direction_.lengthSquared() > 0.0F ? 2.0F * speed / gravity : 0.0F; /* up and down again */
    }

    Vec3 direction_;
    float upwards_ = 0.0F; /* metres per second */
    float secondsLeft_ = 0.0F;
    bool wasJumping_ = false;
};

Leap leap;

/* --- Hulk: punches ----------------------------------------------------------------------------- */

/* The last thing that was hit. It gets its speed for some frames, as the fall that starts in the first one slows
 * people down. */
class Hit {
  public:
    void start(const Entity &entity) {
        constexpr float speed = 26.0F; /* metres per second */
        constexpr float upwards = 0.2F;
        entity_ = entity;
        since_ = pacedFrames();
        velocity_ = directionTo(entity) * speed;
        velocity_.z = speed * upwards;
    }

    void launch(const Entity &entity, const Vec3 &velocity) {
        entity_ = entity;
        since_ = pacedFrames();
        velocity_ = velocity;
    }

    void update() {
        constexpr uint32_t flyFrames = 4;
        if (!entity_.handle()) {
            return;
        }
        if (entity_ && pacedFrames() - since_ <= flyFrames) {
            entity_.setVelocity(velocity_);
        } else {
            entity_ = {};
        }
    }

    void stop() { entity_ = {}; }

  private:
    Entity entity_;
    uint32_t since_ = 0;
    Vec3 velocity_;
};

Hit hit;

/* Notices when a punch hurts the one the player fights. */
class Fight {
  public:
    void update(const Player &player) {
        constexpr uint32_t rememberFrames = 30;
        if (const auto now = menu::natives::pedMeleeTarget.call<Person>(player)) {
            if (now != target_) {
                target_ = now;
                health_ = now.health();
            }
            seenAt_ = pacedFrames();
        }
        if (!target_ || pacedFrames() - seenAt_ > rememberFrames) {
            target_ = {};
            return;
        }
        const int32_t health = target_.health();
        if (health < health_) {
            throwBack();
        }
        health_ = health;
    }

    void stop() { target_ = {}; }

  private:
    void throwBack() const {
        constexpr float before = 0.6F; /* metres; straight below them it would throw them up */
        hit.start(target_);
        bracePlayer(); /* the push would knock them over as well */
        knockOverAt(target_.position() - (directionTo(target_) * before));
    }

    Person target_;
    int32_t health_ = 0;
    uint32_t seenAt_ = 0;
};

Fight fight;

Entity vehicleInFront() {
    constexpr float reach = 4.0F; /* metres */
    static Entity nearest;
    static float best;
    nearest = {};
    best = reach;
    eachNear(EntityKind::Vehicle, reach, [](const Entity &vehicle) {
        const Player player = Player::current();
        const float distance = vehicle.distanceTo(player);
        if (directionTo(vehicle).dot(player.forward()) > 0.0F && distance < best) {
            nearest = vehicle;
            best = distance;
        }
    });
    return nearest;
}

/* A short press of the button punches the car in front. When it is held, Hulk lifts the car above the head, and throws it
 * to where the camera looks when it is let go. */
class CarGrip {
  public:
    void update(const Player &player) {
        switch (step_) {
        case Step::None:
            look();
            break;
        case Step::Pressed:
            decide(player);
            break;
        case Step::Lifted:
            carry(player);
            break;
        }
    }

    /* The player does not touch a car they carry. This gives it back some way off. Every frame. */
    void finish() {
        constexpr float away = 6.0F; /* metres */
        constexpr uint32_t longest = 90;
        if (!passing_.handle() || step_ == Step::Lifted) {
            return;
        }
        if (!passing_) {
            passing_ = {};
        } else if (passing_.distanceTo(Player::current()) > away || pacedFrames() - since_ > longest) {
            menu::natives::entityPassThroughNone.call(passing_);
            passing_ = {};
        }
    }

    /* A car that the player still does not touch. */
    [[nodiscard]] bool isBusy() const { return static_cast<bool>(passing_.handle()); }

    /* The car falls. */
    void stop() {
        if (step_ == Step::Lifted) {
            since_ = pacedFrames();
        }
        step_ = Step::None;
        car_ = {};
    }

  private:
    enum class Step : uint8_t { None, Pressed, Lifted };

    void look() {
        button_ = moves::otherButton();
        if (!padInput().isPressed(button_) || isMenuOpen()) {
            return;
        }
        car_ = vehicleInFront();
        if (car_) {
            step_ = Step::Pressed;
            since_ = pacedFrames();
        }
    }

    void decide(const Player &player) {
        constexpr float reach = 7.0F;       /* metres */
        constexpr uint32_t holdFrames = 10; /* a longer press is no punch any more */
        const bool isHeld = padInput().isHeld(button_);
        if (!car_ || isMenuOpen() || car_.distanceTo(player) > reach) {
            stop();
        } else if (isHeld && pacedFrames() - since_ < holdFrames) {
            return;
        } else if (isHeld && isFree(car_)) {
            lift(player);
        } else {
            hit.start(car_);
            stop();
        }
    }

    void lift(const Player &player) {
        if (areKnown(needs<menu::natives::entityPassThrough, menu::natives::entityPassThroughNone>)) {
            if (passing_ && passing_ != car_) {
                menu::natives::entityPassThroughNone.call(passing_);
            }
            passing_ = car_;
            menu::natives::entityPassThrough.call(car_, player, false);
        }
        step_ = Step::Lifted;
        carry(player);
    }

    void carry(const Player &player) {
        constexpr float farthest = 10.0F; /* metres; something holds it back */
        if (!car_ || isMenuOpen() || car_.distanceTo(player) > farthest) {
            stop();
            return;
        }
        if (!padInput().isHeld(button_)) {
            hurl();
            return;
        }
        hideButtons(button_); /* or they go on punching */
        bracePlayer();
        constexpr float aboveMiddle = 1.4F; /* of the player, to the lowest part of the car */
        constexpr float usualHalf = 0.8F;
        constexpr float pull = 8.0F;     /* metres per second for each metre */
        constexpr float fastest = 20.0F; /* metres per second */
        const Bounds bounds = propBounds(car_);
        const float half = bounds ? -bounds.min.z : usualHalf;
        const Vec3 way = player.position() + Vec3{.z = aboveMiddle + half} - car_.position();
        Vec3 velocity = way * pull;
        if (velocity.length() > fastest) {
            velocity = velocity * (fastest / velocity.length());
        }
        car_.setVelocity(velocity + player.velocity());
        if (natives::entitySpin.isKnown()) {
            car_.setSpin(0.0F, 0.0F, 0.0F);
        }
    }

    void hurl() {
        constexpr float speed = 35.0F;  /* metres per second */
        constexpr float higher = 0.15F; /* the camera mostly looks down a little */
        constexpr float steepest = -0.3F;
        Vec3 way = cameraForward();
        way.z += higher;
        way.z = way.z < steepest ? steepest : way.z;
        hit.launch(car_, way.normalized() * speed);
        stop();
    }

    Step step_ = Step::None;
    uint32_t button_ = 0;
    uint32_t since_ = 0;
    Entity car_;
    Entity passing_;
};

CarGrip grip;

void punch(const Player &player) {
    grip.update(player);
    fight.update(player);
}

/* --- Forcefield -------------------------------------------------------------------------------- */

enum class Force : uint8_t { None, Push, Destroy, PushAndDestroy };

int32_t forcefield;
int32_t pushSpeed;    /* metres per second */
int32_t vehicleRange; /* metres */
int32_t personRange;
constexpr const char *forceNames[] = {"Off", "Push", "Destroy", "Push and destroy", nullptr};

int32_t blastsLeft; /* many explosions at once are too much for the game */

bool doesPush() {
    const auto force = static_cast<Force>(forcefield);
    return force == Force::Push || force == Force::PushAndDestroy;
}

bool doesDestroy() {
    const auto force = static_cast<Force>(forcefield);
    return force == Force::Destroy || force == Force::PushAndDestroy;
}

void pushAway(const Entity &entity) {
    const auto speed = static_cast<float>(pushSpeed);
    const Vec3 away = directionTo(entity);
    if (away.lengthSquared() > 0.0F) {
        entity.setVelocity((away * speed) + Vec3{.z = speed / 4.0F});
    }
}

/* One that is close goes away first, or the blast would kill the player. */
void forceVehicle(const Entity &vehicle) {
    constexpr float blastRadius = 9.0F; /* metres */
    if (!isFree(vehicle)) {
        return;
    }
    const bool isClose = vehicle.distanceTo(Player::current()) < blastRadius;
    if (doesPush() || isClose) {
        pushAway(vehicle);
    }
    if (doesDestroy() && !isClose && blastsLeft > 0 && vehicle.health() > 0) {
        blastsLeft--;
        killEntity(vehicle);
    }
}

void forcePerson(const Entity &person) {
    if (!isFree(person)) {
        return;
    }
    if (doesDestroy()) {
        killEntity(person);
    } else {
        bracePlayer();
        knockOverAt(person.position());
    }
    if (doesPush()) {
        pushAway(person); /* the dead fly too */
    }
}

void updateForcefield() {
    constexpr uint32_t framesBetween = 10;
    constexpr int32_t mostBlasts = 2;
    if (static_cast<Force>(forcefield) == Force::None || !isEvery(framesBetween)) {
        return;
    }
    blastsLeft = mostBlasts;
    eachNear(EntityKind::Vehicle, static_cast<float>(vehicleRange), forceVehicle);
    eachNear(EntityKind::Person, static_cast<float>(personRange), forcePerson);
}

/* --- Under water ------------------------------------------------------------------------------- */

/* Takes a swimmer down. The game sees them as on land from the start and not only at the bottom, as it does when they walk
 * in from the shore: then the camera goes under water with them. It ends where they come out of the water. */
class Dive {
  public:
    void update(const Player &player) {
        constexpr float speed = 8.0F;  /* metres per second */
        constexpr float falling = 3.0F;
        constexpr float above = 1.0F;  /* metres; waves are lower */
        constexpr float standing = 1.5F;
        if (!isOn_ && menu::natives::pedSwimming.call<bool>(player)) {
            isOn_ = true;
            surface_ = player.position().z;
        }
        if (!isOn_ || player.position().z > surface_ + above) {
            stop();
            return;
        }
        isStanding_ = player.height() < standing;
        if (isStanding_) {
            return;
        }
        protectLanding();
        bracePlayer();
        const Vec3 velocity = player.velocity();
        if (velocity.z < -speed) { /* deep water is a long fall */
            player.setVelocity({.x = velocity.x, .y = velocity.y, .z = -speed});
        } else if (velocity.z > -falling) {
            player.moveBy({.z = -speed * frameSeconds()});
        }
    }

    void stop() {
        isOn_ = false;
        isStanding_ = false;
    }

    [[nodiscard]] bool isOn() const { return isOn_; }

    /* On the bottom, with water above the camera. */
    [[nodiscard]] bool isDeep(const Player &player) const {
        constexpr float depth = 4.0F; /* metres */
        return isStanding_ && player.position().z < surface_ - depth;
    }

  private:
    bool isOn_ = false;
    bool isStanding_ = false;
    float surface_ = 0.0F;
};

Dive dive;

/* Helps a camera that stayed above the water: a moment in first person takes it to the player. Once in each dive. */
class CameraHelp {
  public:
    void update(const Player &player) {
        constexpr uint32_t patience = 45; /* frames */
        constexpr uint32_t moment = 10;
        if (!areKnown(needs<menu::natives::firstPersonOn, menu::natives::firstPersonSet,
                            menu::addresses::cameraUnderWater>)) {
            return;
        }
        if (isInside_) {
            if (!dive.isOn() || pacedFrames() - since_ >= moment) {
                menu::natives::firstPersonSet.call(false);
                isInside_ = false;
            }
            return;
        }
        if (!dive.isOn()) {
            isDone_ = false;
        }
        auto *const isUnderWater = menu::addresses::cameraUnderWater.function<bool()>();
        if (isDone_ || !dive.isDeep(player) || isUnderWater() || menu::natives::firstPersonOn.call<bool>()) {
            since_ = pacedFrames();
        } else if (pacedFrames() - since_ >= patience) {
            menu::natives::firstPersonSet.call(true);
            since_ = pacedFrames();
            isInside_ = true;
            isDone_ = true;
        }
    }

  private:
    bool isInside_ = false;
    bool isDone_ = false;
    uint32_t since_ = 0;
};

CameraHelp cameraHelp;

/* The game then sees the player as on land. It is set every frame, as the game works on the same byte. */
class DryPerson {
  public:
    void update(const Player &player, bool isDry) {
        if (isFirst_ && player) {
            person_ = player; /* it may still be on from the last time */
            isFirst_ = false;
        }
        if (person_.handle() && (!isDry || person_ != player)) {
            setWaterFlag(waterOf(person_), Water::isIgnored, false);
            person_ = {};
        }
        if (isDry && player) {
            setWaterFlag(waterOf(player), Water::isIgnored, true);
            person_ = player;
        }
    }

    [[nodiscard]] bool isOn() const { return person_ && person_.handle(); }

    void reset() { *this = {}; }

  private:
    Entity person_;
    bool isFirst_ = true;
};

DryPerson dryPerson;

/* The game plays it only for a player who is in the water, but turns everything else down for a camera that is. */
SoundLoop underWaterSound({.set = textKeyOf("underwater_sounds"), .sound = 0x88ab7c5c});

void updateUnderWater(const Player &player) {
    const bool isDry = walksUnderWater || dive.isOn();
    dryPerson.update(player, isDry);
    cameraHelp.update(player);
    auto *const isCameraUnderWater = menu::addresses::cameraUnderWater.function<bool()>();
    underWaterSound.setOn(isDry && isCameraUnderWater && isCameraUnderWater());
}

/* --- Every frame ------------------------------------------------------------------------------- */

uint32_t footFrame; /* the last one in which powers::update() ran */
bool wasInPlay;     /* in the last frame */

/* A loading screen, a cutscene or a death. */
void background() {
    if (!wasInPlay) {
        underWaterSound.setOn(false);
        leap.stop();
        hit.stop();
        fight.stop();
        grip.stop();
        dive.stop();
    }
    wasInPlay = false;
}

/* After the feature of the player, which says whether they are on foot. */
void frame() {
    wasInPlay = true;
    const Player player = Player::current();
    if (footFrame != frameNumber()) {
        leap.stop();
        fight.stop();
        grip.stop();
        dive.stop();
    }
    if (!hulk) {
        grip.stop();
    }
    grip.finish();
    hit.update();
    if (!Player::isTeleporting()) {
        updateForcefield();
    }
    updateUnderWater(player);
}

void reset() {
    powers::stop();
    footFrame = 0;
    wasInPlay = false;
    leap = {};
    hit = {};
    fight = {};
    grip = {};
    cameraHelp = {};
    dive.stop();
    dryPerson.reset();
}

/* --- The page ---------------------------------------------------------------------------------- */

constexpr IntRange speedRange = {.min = 5, .max = 60, .step = 5, .initial = 20};
constexpr IntRange vehicleRanges = {.min = 5, .max = 50, .step = 5, .initial = 20};
constexpr IntRange personRanges = {.min = 2, .max = 50, .step = 2, .initial = 6};

constexpr Setting settings[] = {
    {"forcefield_speed", pushSpeed, speedRange},
    {"forcefield_vehicles", vehicleRange, vehicleRanges},
    {"forcefield_people", personRange, personRanges},
};

constexpr Item items[] = {
    Section("Strength"),
    Toggle("Hulk", hulk)
        .icon(icons::bolt)
        .about("Nothing hurts you, you leap, sprint fast with L3 and throw who you punch. Hold punch at a car to lift it, let go to throw it.")
        .needs(needs<Entity::invincibleNeeds, Entity::moveNeeds, nearbyNeeds, natives::entityHeight,
                     Entity::velocityNeeds, natives::explosion, natives::surfaceHeight, menu::natives::pedJumping,
                     menu::natives::pedMeleeTarget>),
    Section("Forcefield"),
    Choice("Forcefield", forcefield, forceNames)
        .about("Works on the vehicles and people around you, except those that a mission needs.")
        .needs(needs<nearbyNeeds, natives::entitySetVelocity, natives::vehicleExplode, natives::entitySetHealth,
                     natives::explosion>),
    Number("Range for vehicles", vehicleRange, vehicleRanges, " m")
        .about("Parked cars further away than about 20 m do not move."),
    Number("Range for people", personRange, personRanges, " m"),
    Number("Push speed", pushSpeed, speedRange, " m/s").about("How hard it throws them away."),
};

} // namespace

namespace powers {

void update(const Player &player) {
    footFrame = frameNumber();
    if (Player::isTeleporting()) {
        dive.stop();
        return;
    }
    leap.update(player);
    if (hulk) {
        punch(player);
    }
    if (sinks) {
        dive.update(player);
    } else {
        dive.stop();
    }
}

void stop() {
    hulk = false;
    forcefield = 0;
    sinks = false;
    walksUnderWater = false;
    dive.stop();
}

} // namespace powers

const Feature powersFeature = {.settings = settings, .init = reset, .background = background, .frame = frame, .isBusy = [] {
    return underWaterSound.isOn() || dryPerson.isOn() || grip.isBusy();
}, .stop = powers::stop};

const Page powersPage = {.title = "Special powers", .items = items};
