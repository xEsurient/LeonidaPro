#include "vehicle/car_flight.hpp"

#include "vehicle/flight_model.hpp"

using namespace ol;

namespace carFlight {

bool isOn;
int32_t style;
int32_t topSpeed;

namespace {

enum class Style : uint8_t { Plane, Look };

/* From half a turn to one side to half a turn to the other. */
float signedAngle(float angle) {
    const float whole = withinTurn(angle);
    return whole > pi ? whole - fullTurn : whole;
}

float pitchOf(const Vec3 &way) {
    return signedAngle(headingOf(-way.z, way.horizontalLength()));
}

/* From -1 to 1. Finer near the middle, and a worn stick does nothing. */
float fromStick(int8_t place) {
    constexpr float still = 0.12F;
    constexpr float most = 127.0F;
    const float way = clamp(static_cast<float>(place) / most, -1.0F, 1.0F);
    const float size = (__builtin_fabsf(way) - still) / (1.0F - still);
    return size <= 0.0F ? 0.0F : (way > 0.0F ? size * size : -size * size);
}

/* The camera of a car stays where it looked while the wheels are in the air. This turns it behind the car, unless the player
 * has just turned it. */
class ChaseCamera {
  public:
    void update(const Vehicle &vehicle, const Vec3 &velocity) {
        constexpr float leftAlone = 1.0F; /* seconds */
        constexpr float slowest = 5.0F;   /* metres per second */
        constexpr float follows = 2.5F;   /* per second */
        constexpr float fromAbove = 8.0F * degree;
        constexpr float highest = 25.0F * degree; /* or else a climb shows only the sky */
        constexpr float lowest = -60.0F * degree;
        constexpr int32_t still = 15;
        const Stick stick = padInput().rightStick;
        const bool isTurned = stick.x > still || stick.x < -still || stick.y > still || stick.y < -still;
        untouched_ = isTurned ? 0.0F : untouched_ + frameSeconds();
        if (untouched_ < leftAlone || velocity.horizontalLength() < slowest || !menu::natives::cameraAim.isKnown()) {
            return;
        }
        const Vec3 look = cameraForward();
        const Vec3 body = vehicle.forward();
        const float heading = headingOf(look.x, look.y);
        const float left = signedAngle(headingOf(velocity.x, velocity.y) - heading);
        const float up = clamp(pitchOf(velocity) - fromAbove, lowest, highest) - pitchOf(look);
        const float way = follows * frameSeconds();
        const float part = way / (1.0F + way);
        menu::natives::cameraAim.call(signedAngle(heading + (left * part) - headingOf(body.x, body.y)),
                                      pitchOf(look) + (up * part) - pitchOf(body));
    }

    void reset() { untouched_ = 1.0F; }

  private:
    float untouched_ = 1.0F;
};

FlightModel model;
ChaseCamera camera;
Vehicle flown;
bool followsLook; /* in this frame, in the other style */

/* Where the world is not loaded, a car that flies is high up, and any other one waits. */
float heightOf(const Vehicle &vehicle) {
    constexpr float highUp = 1000.0F;
    float surface = 0.0F;
    const Vec3 position = vehicle.position();
    if (!surfaceBelow(position, surface)) {
        return model.isFlying() ? highUp : 0.0F;
    }
    const float overSurface = position.z - surface;
    const float overGround = vehicle.height(); /* a bridge may only be in this one, and the water only in the other */
    return overGround > 0.0F && overGround < overSurface ? overGround : overSurface;
}

bool flyLikeAPlane(const Vehicle &vehicle, float most) {
    const Input &input = padInput();
    const FlightModel::Body body = {
        .velocity = vehicle.velocity(),
        .forward = vehicle.forward(),
        .right = vehicle.right(),
        .height = heightOf(vehicle),
    };
    const FlightModel::Controls controls = {
        .pitch = fromStick(input.leftStick.y),
        .roll = fromStick(input.leftStick.x),
        .yaw = (input.isHeld(buttons::l1) ? 1.0F : 0.0F) - (input.isHeld(buttons::r1) ? 1.0F : 0.0F),
        .faster = input.isHeld(buttons::r2),
        .slower = input.isHeld(buttons::l2),
    };
    FlightModel::Motion motion;
    if (!model.update(body, controls, most, frameSeconds(), motion)) {
        camera.reset();
        return false;
    }
    hideButtons(buttons::l1 | buttons::r1);
    vehicle.setVelocity(motion.velocity);
    vehicle.setSpin(motion.pitch, motion.roll, motion.yaw);
    camera.update(vehicle, motion.velocity);
    return true;
}

/* The camera behind a car always looks a bit down, so this aims higher. */
bool flyWhereItLooks(const Vehicle &vehicle, float most) {
    constexpr float power = 40.0F; /* metres per second, in each second */
    constexpr Vec3 higher = {.z = 0.25F};
    if (isMenuOpen()) {
        return false;
    }
    hideButtons(buttons::r1); /* before it is pressed, or the first frame of it is the handbrake */
    if (!padInput().isHeld(buttons::r1)) {
        return false;
    }
    const Vec3 way = (cameraForward() + higher).normalized();
    const float now = clamp(vehicle.velocity().dot(way), 0.0F, most);
    vehicle.setVelocity(way * clamp(now + (power * frameSeconds()), 0.0F, most));
    return true;
}

} // namespace

bool update(const Vehicle &vehicle) {
    constexpr float kmh = 3.6F;
    followsLook = false;
    if (!isOn || !vehicle) {
        end();
        return false;
    }
    const float most = static_cast<float>(topSpeed) / kmh;
    if (static_cast<Style>(style) == Style::Look) {
        end();
        followsLook = flyWhereItLooks(vehicle, most);
        return followsLook;
    }
    if (vehicle != flown) {
        end();
        flown = vehicle;
    }
    return flyLikeAPlane(vehicle, most);
}

bool isFlying() {
    return followsLook || model.isFlying();
}

void end() {
    model.end();
    camera.reset();
    flown = {};
    followsLook = false;
}

} // namespace carFlight
