#include "vehicle/stunts.hpp"

using namespace ol;

namespace stunts {

int32_t trick;
bool balances;
int32_t wheels;
bool hops;
bool turnsOver;

namespace {

constexpr float onGround = 2.0F; /* metres, the middle of a vehicle on its wheels, at most */
constexpr Vec3 up = {.z = 1.0F};

/* 1 on its wheels, 0 on its side, -1 on its roof. */
float roofUp(const Vehicle &vehicle) {
    const Vec3 right = vehicle.right();
    const Vec3 forward = vehicle.forward();
    return (right.x * forward.y) - (right.y * forward.x);
}

/* --- Tricks ------------------------------------------------------------------------------------ */

/* Each one lands after one turn. */
struct Trick {
    float up = 0.0F; /* metres per second */
    float ahead = 0.0F;
    float pitch = 0.0F; /* radians per second */
    float roll = 0.0F;
    float yaw = 0.0F;
};

constexpr Trick tricks[] = {
    {.up = 5.0F},
    {.up = 7.0F, .roll = 4.4F},
    {.up = 8.0F, .pitch = 3.9F},
    {.up = 8.0F, .pitch = -3.9F},
    {.up = 5.0F, .yaw = 6.2F},
    {.up = 8.0F, .ahead = 25.0F},
};
static_assert(count(trickNames) == count(tricks) + 2, "one name for each trick, and the slingshot");

/* It is pulled back for a moment, and then let go of. */
struct Slingshot {
    Vehicle vehicle;
    float seconds = 0.0F;

    /* Returns whether it moves this one. */
    bool update(const Vehicle &driven) {
        constexpr float pullSeconds = 0.8F;
        constexpr float pullSpeed = 6.0F; /* metres per second */
        constexpr float launchSpeed = 50.0F;
        constexpr float launchUp = 1.5F;
        if (!vehicle.handle()) {
            return false;
        }
        if (!vehicle || vehicle != driven) {
            *this = {};
            return false;
        }
        seconds += frameSeconds();
        const bool isLetGo = seconds >= pullSeconds;
        Vec3 velocity = vehicle.forward().horizontal().normalized() * (isLetGo ? launchSpeed : -pullSpeed);
        velocity.z = isLetGo ? launchUp : vehicle.velocity().z;
        vehicle.setVelocity(velocity);
        if (isLetGo) {
            *this = {};
        }
        return true;
    }
};

Slingshot slingshot;

/* --- On two wheels ----------------------------------------------------------------------------- */

/* The nearer it gets to the angle, the slower it turns, and back when it leans further. */
void balance(const Vehicle &vehicle) {
    enum class Wheels : uint8_t { Left, Right, Rear, Front };
    constexpr float tilt = 0.5F; /* how far the nose or a side points up: 30 degrees */
    constexpr float gain = 5.0F;
    constexpr float fastest = 1.5F; /* radians per second */
    if (roofUp(vehicle) <= 0.0F) {
        return;
    }
    const auto on = static_cast<Wheels>(wheels);
    const float way = on == Wheels::Left || on == Wheels::Rear ? 1.0F : -1.0F;
    const bool isSide = on == Wheels::Left || on == Wheels::Right;
    const float lean = isSide ? vehicle.right().z : vehicle.forward().z;
    const float speed = clamp(((tilt * way) - lean) * gain, -fastest, fastest);
    vehicle.setSpin(isSide ? 0.0F : speed, isSide ? -speed : 0.0F, 0.0F);
}

/* --- Hydraulics -------------------------------------------------------------------------------- */

/* Up, and it leans to where the stick points. */
void hop(const Vehicle &vehicle) {
    constexpr float kick = 3.5F;              /* metres per second */
    constexpr float tiltSpeed = 1.5F / 127.0F; /* radians per second, for each step of the stick */
    constexpr int32_t still = 20;
    const Stick stick = padInput().leftStick;
    vehicle.push(up, kick);
    if (stick.x > still || stick.x < -still || stick.y > still || stick.y < -still) {
        vehicle.setSpin(static_cast<float>(stick.y) * tiltSpeed, static_cast<float>(stick.x) * tiltSpeed, 0.0F);
    }
}

/* --- Over again -------------------------------------------------------------------------------- */

/* The game's own way to put a vehicle on its wheels often does nothing for one that lies on its side. */
class TurnOver {
  public:
    /* Returns whether it turns this one. */
    bool update(const Vehicle &vehicle) {
        if (!turnsOver || !vehicle || vehicle != vehicle_) {
            *this = {};
            vehicle_ = vehicle;
        }
        if (!turnsOver || !vehicle) {
            return false;
        }
        if (isTurning_) {
            turn(vehicle);
            return true;
        }
        watch(vehicle);
        return false;
    }

  private:
    void watch(const Vehicle &vehicle) {
        constexpr float tippedOver = 0.2F;
        constexpr float slow = 1.5F;        /* metres per second */
        constexpr float hopSpeed = 5.0F;
        constexpr float lyingSeconds = 1.5F;
        if (roofUp(vehicle) > tippedOver || vehicle.velocity().length() > slow) {
            seconds_ = 0.0F;
            return;
        }
        seconds_ += frameSeconds();
        if (seconds_ > lyingSeconds) {
            vehicle.push(up, hopSpeed);
            isTurning_ = true;
            seconds_ = 0.0F;
        }
    }

    /* Rolls towards the side that is higher, and levels the nose. */
    void turn(const Vehicle &vehicle) {
        constexpr float upright = 0.95F;
        constexpr float nearlyUpright = 0.5F;
        constexpr float longest = 2.5F;   /* seconds */
        constexpr float rollSpeed = 5.0F; /* radians per second */
        constexpr float steadySpeed = 2.0F;
        const float now = roofUp(vehicle);
        seconds_ += frameSeconds();
        if (now > upright || seconds_ > longest) {
            vehicle.setSpin(0.0F, 0.0F, 0.0F);
            isTurning_ = false;
            seconds_ = 0.0F;
            return;
        }
        const float speed = now > nearlyUpright ? steadySpeed : rollSpeed;
        vehicle.setSpin(-vehicle.forward().z * rollSpeed, vehicle.right().z >= 0.0F ? speed : -speed, 0.0F);
    }

    Vehicle vehicle_;
    float seconds_ = 0.0F; /* since it lies there, or since it turns */
    bool isTurning_ = false;
};

TurnOver turnOver;

} // namespace

void doTrick(const Vehicle &vehicle) {
    if (!vehicle) {
        showHelp("Sit at the wheel of a car first.");
        return;
    }
    if (trick == count(tricks)) {
        slingshot = {.vehicle = vehicle};
        return;
    }
    if (vehicle.height() > onGround) {
        showHelp("Wait until it is on its wheels.");
        return;
    }
    const Trick &chosen = tricks[trick];
    Vec3 push = vehicle.forward().horizontal() * chosen.ahead;
    push.z = chosen.up;
    vehicle.setVelocity(vehicle.velocity() + push);
    vehicle.setSpin(chosen.pitch, chosen.roll, chosen.yaw);
}

void update(const Vehicle &vehicle) {
    if (slingshot.update(vehicle) || turnOver.update(vehicle) || !vehicle || isMenuOpen()) {
        return;
    }
    const Input &input = padInput();
    if (hops) {
        hideButtons(buttons::l1);
        if (input.isPressed(buttons::l1) && vehicle.height() < onGround) {
            hop(vehicle);
        }
    }
    if (balances) {
        hideButtons(buttons::r1); /* the handbrake */
        if (input.isHeld(buttons::r1)) {
            balance(vehicle);
        }
    }
}

void forget() {
    slingshot = {};
    turnOver = {};
}

} // namespace stunts
