#include "vehicle/flight_model.hpp"

using namespace ol;

namespace {

/* In metres, for the middle of the car. */
constexpr float onGround = 1.5F;
constexpr float offGround = 2.0F;
constexpr float nearGround = 3.0F;

/* A part of the way to a goal, which is about the same in one long step as in two short ones. */
float partOfWay(float rate, float seconds) {
    const float way = rate * seconds;
    return way / (1.0F + way);
}

float roofUp(const FlightModel::Body &body) {
    return (body.right.x * body.forward.y) - (body.right.y * body.forward.x);
}

/* Not when the driver only steers. */
bool isPulled(const FlightModel::Controls &controls) {
    constexpr float pulled = 0.45F;
    constexpr float straight = 0.5F;
    return controls.pitch > pulled && controls.roll < straight && controls.roll > -straight;
}

} // namespace

float FlightModel::takeOffSpeed(float topSpeed) {
    constexpr float usual = 18.0F; /* 65 km/h */
    constexpr float most = 0.55F;  /* of the top speed */
    return clamp(topSpeed * most, 0.0F, usual);
}

void FlightModel::end() {
    isFlying_ = hasLeftGround_ = mustLetGo_ = false;
    restSeconds_ = fall_ = 0.0F;
}

bool FlightModel::canStart(const Body &body, const Controls &controls, float takeOff) const {
    constexpr float upright = 0.6F;
    return restSeconds_ <= 0.0F && !mustLetGo_ && isPulled(controls) && roofUp(body) > upright &&
           body.velocity.dot(body.forward) >= takeOff;
}

bool FlightModel::hasLanded(const Body &body, const Controls &controls, float takeOff) const {
    constexpr float climbing = 1.0F; /* metres per second */
    constexpr float heldUp = 1.0F;
    constexpr float tooSlow = 0.8F; /* of the take-off speed */
    if (!hasLeftGround_) {
        return !isPulled(controls) || body.velocity.dot(body.forward) < takeOff * tooSlow;
    }
    return (body.height < onGround && body.velocity.z < climbing) ||
           (body.height < nearGround && body.velocity.z - given_.z > heldUp); /* high vehicles */
}

void FlightModel::turn(const Body &body, const Controls &controls, float speed, float takeOff, float seconds) {
    constexpr float pitchSpeed = 1.1F; /* radians per second */
    constexpr float rollSpeed = 2.2F;
    constexpr float yawSpeed = 0.6F;
    constexpr float bankedTurn = 0.8F; /* with one side straight down */
    constexpr float levels = 1.2F;     /* by itself, when the stick is let go of */
    constexpr float levelsNose = 0.6F;
    constexpr float dropsNose = 0.9F; /* when it is too slow */
    constexpr float leastControl = 0.3F;
    constexpr float follows = 8.0F; /* per second */
    const float control = clamp(speed / takeOff, leastControl, 1.0F);
    const float bank = body.right.z; /* to the left */
    Motion wanted = {.velocity = {},
                     .pitch = controls.pitch * pitchSpeed * control,
                     .roll = controls.roll * rollSpeed * control,
                     .yaw = ((controls.yaw * yawSpeed) + (bank * bankedTurn)) * control};
    if (controls.pitch == 0.0F && controls.roll == 0.0F) {
        const float shorterWay = bank >= 0.0F ? 1.0F : -1.0F;
        wanted.roll = (roofUp(body) > 0.0F ? bank : shorterWay) * levels;
        wanted.pitch = roofUp(body) > 0.0F ? -body.forward.z * levelsNose : 0.0F;
    }
    if (speed < takeOff) {
        wanted.pitch -= (1.0F - control) * dropsNose * (1.0F + body.forward.z);
    }
    const float part = partOfWay(follows, seconds);
    spin_.pitch += (wanted.pitch - spin_.pitch) * part;
    spin_.roll += (wanted.roll - spin_.roll) * part;
    spin_.yaw += (wanted.yaw - spin_.yaw) * part;
}

bool FlightModel::update(const Body &body, const Controls &controls, float topSpeed, float seconds, Motion &motion) {
    constexpr float letGo = 0.3F;
    constexpr float crash = 5.0F; /* metres per second, in one frame */
    constexpr float crashRest = 0.7F;
    constexpr float hop = 4.0F; /* metres per second */
    constexpr float mostFall = 1.5F;
    constexpr float thrust = 14.0F; /* metres per second, in each second */
    constexpr float brake = 12.0F;
    constexpr float glide = 1.5F;   /* what it loses without R2 */
    constexpr float slope = 6.0F;   /* gained straight down, lost straight up */
    constexpr float fastest = 1.4F; /* of the top speed, in a dive */
    constexpr float caught = 2.5F;  /* per second: how soon the fall ends once it is fast enough */
    constexpr float deepest = 50.0F;
    const float takeOff = takeOffSpeed(topSpeed);
    restSeconds_ = clamp(restSeconds_ - seconds, 0.0F, crashRest);
    mustLetGo_ = mustLetGo_ && controls.pitch > letGo;
    Vec3 velocity = body.velocity;
    if (!isFlying_) {
        if (!canStart(body, controls, takeOff)) {
            return false;
        }
        isFlying_ = true;
        hasLeftGround_ = body.height > nearGround;
        fall_ = hasLeftGround_ ? 0.0F : -hop;
        velocity.z -= fall_;
        spin_ = {};
    } else {
        const Vec3 change = velocity - given_;
        hasLeftGround_ = hasLeftGround_ || body.height > offGround;
        if (hasLanded(body, controls, takeOff)) {
            end();
            mustLetGo_ = true;
            return false;
        }
        if (change.length() > crash) { /* the game shows what happens */
            end();
            restSeconds_ = crashRest;
            return false;
        }
        if (change.z < 0.0F && change.z > -mostFall) { /* the gravity of the game */
            velocity.z = given_.z;
        }
    }

    float speed = clamp((velocity + Vec3{.z = fall_}).dot(body.forward), 0.0F, topSpeed * fastest);
    const float part = speed / topSpeed;
    float gain = -glide * part;
    if (controls.faster) {
        gain = thrust * (1.0F - (part * part));
    } else if (controls.slower) {
        gain = -brake;
    }
    speed = clamp(speed + ((gain - (slope * body.forward.z)) * seconds), 0.0F, topSpeed * fastest);

    const float lift = clamp((speed * speed) / (takeOff * takeOff), 0.0F, 1.0F);
    fall_ += gravity * (1.0F - lift) * seconds;
    fall_ -= fall_ * lift * partOfWay(caught, seconds);
    fall_ = clamp(fall_, -hop, deepest);
    given_ = (body.forward * speed) - Vec3{.z = fall_};
    turn(body, controls, speed, takeOff, seconds);
    motion = spin_;
    motion.velocity = given_;
    return true;
}
