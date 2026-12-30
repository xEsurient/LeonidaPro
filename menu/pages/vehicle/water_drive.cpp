#include "vehicle/water_drive.hpp"

#include "common/common.hpp"
#include "common/water.hpp"
#include "vehicle/engine_data.hpp"

using namespace ol;

namespace waterDrive {

bool isOnTop;
bool isBelow;

namespace {

/* --- On top ------------------------------------------------------------------------------------ */

/* How high the water is. False on land and on a bridge: there the game says that something solid is nearer. */
bool findWater(const Vehicle &vehicle, const Vec3 &position, float &height) {
    constexpr int32_t isWater = 1;    /* 2 is something solid */
    constexpr float shallow = 0.5F;   /* metres; there the wheels stand on the ground */
    constexpr float from[] = {0.5F, 4.0F}; /* metres higher; the second one is for a vehicle that is under water */
    for (const float higher : from) {
        if (natives::surfaceHeight.call<int32_t>(position + Vec3{.z = higher}, 1, &height) == isWater) {
            return vehicle.height() - (position.z - height) > shallow; /* the first is without the water */
        }
    }
    return false;
}

/* Wheels do nothing there, so the buttons work on the vehicle itself. */
void driveAt(const Vehicle &vehicle, const Vec3 &position, float height) {
    constexpr float power = 15.0F;   /* metres per second, in each second */
    constexpr float topSpeed = 50.0F;
    constexpr float drag = 0.3F;     /* of the speed, in each second */
    constexpr float follow = 3.0F;   /* how fast it gets back to its height, for each metre it is off */
    constexpr float mostRise = 6.0F; /* metres per second */
    constexpr float turnSpeed = 1.2F; /* radians per second */
    constexpr float still = 15.0F;
    constexpr float farthest = 127.0F;
    constexpr float backwards = -0.5F;
    const Input &input = padInput();
    const float seconds = frameSeconds();
    const Vec3 nose = vehicle.forward();
    const Vec3 ahead = nose.horizontal().normalized();
    float speed = vehicle.velocity().dot(ahead);
    if (input.isHeld(buttons::r2) && speed < topSpeed) {
        speed += power * seconds;
    }
    if (input.isHeld(buttons::l2) && speed > -topSpeed / 4.0F) {
        speed -= power * seconds;
    }
    if (!input.isHeld(buttons::r2 | buttons::l2)) {
        speed -= speed * drag * seconds;
    }
    Vec3 velocity = ahead * speed;
    velocity.z = clamp((height - position.z) * follow, -mostRise, mostRise);
    vehicle.setVelocity(velocity);

    const auto stick = static_cast<float>(input.leftStick.x);
    float turn = stick > still || stick < -still ? stick / farthest * turnSpeed : 0.0F;
    if (speed < backwards) {
        turn = -turn;
    }
    vehicle.setSpin(-nose.z * follow, vehicle.right().z * follow, -turn);
}

/* --- On the bottom ----------------------------------------------------------------------------- */

/* Why the game keeps a vehicle from driving. */
enum class Reason : uint32_t { BrokenEngine = 2, UnderWater = 5, None = 11 };

/* With what the game knows of the people in a vehicle. It looks the same in the memory of both versions, so the menu does
 * here what the game does to take a reason away. */
struct Stopped {
    uint32_t reasons; /* a bit for each */
    uint32_t asked;   /* those that the game has to look at again */
    Reason main;
    uint8_t isReady; /* 1 */
    uint8_t hasChanged;
};
static_assert(offsetof(Stopped, hasChanged) == 0xd, "it must match the game");

bool hasAir;

void letDrive(const Vehicle &vehicle, Reason reason) {
    constexpr uint32_t every = (1U << static_cast<uint32_t>(Reason::None)) - 1;
    const uint32_t bit = 1U << static_cast<uint32_t>(reason);
    const uintptr_t riders = dataOf(vehicle, addresses::vehicleRiders);
    const uintptr_t place = riders + menu::values::vehicleStopped.get();
    const Stopped stopped = riders ? memory::read<Stopped>(place) : Stopped{};
    if (stopped.isReady != 1 || stopped.main > Reason::None || stopped.reasons > every || (stopped.reasons & bit) == 0) {
        return;
    }
    memory::write<uint32_t>(place, stopped.reasons & ~bit);
    if (stopped.main == reason) {
        memory::write<Reason>(place + offsetof(Stopped, main), Reason::None);
    }
    memory::write<uint8_t>(place + offsetof(Stopped, hasChanged), 1);
}

void mendEngines(const Vehicle &vehicle) {
    constexpr uint32_t most = 8;
    constexpr uintptr_t size = 0x120;
    constexpr uintptr_t isBroken = 0xed;
    const uintptr_t data = enginesOf(vehicle);
    const uint32_t count = data ? memory::read<uint32_t>(data + offsetof(EngineData, engines)) : 0;
    const uintptr_t first = count > 0 && count <= most ? memory::readPointer(data + offsetof(EngineData, firstEngine)) : 0;
    for (uint32_t i = 0; first && i < count; i++) {
        const uintptr_t broken = first + (i * size) + isBroken;
        if (memory::read<uint8_t>(broken) == 1) {
            memory::write<uint8_t>(broken, 0);
            letDrive(vehicle, Reason::BrokenEngine);
        }
    }
}

Vehicle sunk; /* the one that does not float now */

/* The game may set this itself when it looks at the water again, but nobody has shown that. */
void letFloat() {
    if (const uintptr_t place = sunk ? waterOf(sunk) : 0; place != 0 && memory::read<Water>(place).depth > 0.0F) {
        setWaterFlag(place, Water::isFloating, true);
    }
    sunk = {};
}

/* Returns false while it is not under water. */
bool sink(const Vehicle &vehicle) {
    constexpr uint32_t repairFrames = 15;
    constexpr float drowns = 0.5F; /* the part of it below the surface */
    const uintptr_t place = waterOf(vehicle);
    if (place == 0 || !(memory::read<Water>(place).depth > drowns)) {
        return false;
    }
    if ((memory::read<Water>(place).flags & Water::isFloating) != 0) {
        setWaterFlag(place, Water::isFloating, false);
        sunk = vehicle;
    }
    mendEngines(vehicle);
    letDrive(vehicle, Reason::UnderWater);
    if (isEvery(repairFrames)) {
        vehicle.repairEngine();
    }
    return true;
}

void setAir(bool on) {
    constexpr float longest = 100000.0F; /* seconds */
    constexpr float normal = -1.0F;
    if (on != hasAir) {
        menu::natives::pedMaxBreath.call(Player::current(), on ? longest : normal);
        hasAir = on;
    }
}

} // namespace

bool keepOnTop(const Vehicle &vehicle) {
    constexpr float lowest = -4.0F; /* metres; one that fell in comes up again */
    constexpr float highest = 1.2F; /* above that it is in the air */
    constexpr float middle = 0.6F;  /* of the vehicle, above the water */
    if (!isOnTop || !vehicle) {
        return false;
    }
    float water = 0.0F;
    const Vec3 position = vehicle.position();
    if (!findWater(vehicle, position, water) || position.z - water > highest || position.z - water < lowest) {
        return false;
    }
    driveAt(vehicle, position, water + middle);
    return true;
}

void dive(const Vehicle &vehicle) {
    const bool isDriven = isBelow && vehicle;
    if (sunk.handle() && (!isDriven || vehicle != sunk)) {
        letFloat();
    }
    setAir(isDriven && sink(vehicle));
}

void putBack() {
    letFloat();
    setAir(false);
}

} // namespace waterDrive
