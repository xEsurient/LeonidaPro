#include "chaos/toys.hpp"

#include "chaos/crowd.hpp"
#include "chaos/targets.hpp"
#include "common/common.hpp"
#include "common/fight.hpp"
#include "player/player.hpp"
#include "teleport/teleport.hpp"

using namespace ol;

namespace toys {

bool surprises;
int32_t surpriseSeconds = surpriseRange.initial;
bool storm;
bool dropsDead;
bool launches;

} // namespace toys

using namespace toys;

namespace {

/* --- What can happen ------------------------------------------------------------------------- */

int32_t launched; /* by this launch */

/* A few at a time, as each person takes an explosion that pushes. */
template <EntityKind kind, int32_t most> void launch() {
    constexpr float radius = 60.0F; /* metres */
    launched = 0;
    eachNear(kind, radius, [](const Entity &entity) {
        constexpr Vec3 up = {.z = 1.0F};
        constexpr float speed = 25.0F; /* metres per second */
        if (launched >= most) {
            return;
        }
        if constexpr (kind == EntityKind::Person) {
            const Person person = entity.asPerson();
            if (!isStranger(person) || person.vehicle().handle()) {
                return;
            }
            knockOverAt(person.position());
        } else if (!isStreetCar(entity.asVehicle())) {
            return;
        }
        entity.push(up, speed);
        launched++;
    });
}

void launchAll() {
    constexpr int32_t mostCars = 16;
    constexpr int32_t mostPeople = 8;
    bracePlayer(); /* the push also reaches who stands next to the player */
    launch<EntityKind::Vehicle, mostCars>();
    launch<EntityKind::Person, mostPeople>();
}

/* Better at somebody than just on the street. */
Vec3 findTarget() {
    constexpr float nearest = 18.0F; /* metres */
    constexpr float farthest = 60.0F;
    const Person victim = findVictim();
    return victim ? victim.position() : onGround(randomAround(Player::current().position(), nearest, farthest));
}

bool explodeSafely(const Vec3 &place, ExplosionKind kind) {
    if (!canExplodeAt(place)) {
        return false;
    }
    explodeByNobodyAt(place, kind, 1.0F);
    return true;
}

bool strike(const Vec3 &place) {
    if (!explodeSafely(place, ExplosionKind::Lightning)) {
        return false;
    }
    menu::natives::lightning.call();
    return true;
}

/* --- At the waypoint ------------------------------------------------------------------------- */

/* The map has no height, and far away the ground is not loaded. Then it is as high as the player. */
bool findWaypoint(Vec3 &out) {
    if (!menu::natives::waypointIsSet.call<bool>() || !readWaypoint(out)) {
        return false;
    }
    out.z = Player::current().position().z;
    out = onGround(out);
    return true;
}

/* A wide ring on the ground, and a column that grows out of it. */
class BigBlast {
  public:
    void start() {
        if (findWaypoint(place_)) {
            left_ = blasts;
        } else {
            showHelp("Set a waypoint on the map first.");
        }
    }

    void update() {
        constexpr float blastRadius = 25.0F; /* metres */
        constexpr float core = 5.0F;
        constexpr float columnHeight = 45.0F;
        constexpr uint32_t framesBetween = 4;
        if (left_ == 0 || !isEvery(framesBetween)) {
            return;
        }
        left_--;
        const float grown = 1.0F - (static_cast<float>(left_) / static_cast<float>(blasts));
        explodeSafely(randomAround(place_, 0.0F, blastRadius * grown), ExplosionKind::Plane);
        explodeSafely(randomAround(place_, 0.0F, core) + Vec3{.z = columnHeight * grown}, ExplosionKind::Plane);
    }

    void stop() { left_ = 0; }

  private:
    static constexpr int32_t blasts = 20;
    Vec3 place_;
    int32_t left_ = 0;
};

BigBlast bigBlast;

/* --- One after another ------------------------------------------------------------------------ */

uint32_t nextSurprise; /* paced frame */

constexpr void (*events[])() = {
    launchAll,
    [] { strike(findTarget()); },
    [] { explodeSafely(findTarget(), ExplosionKind::Rocket); },
    [] { explodeSafely(findTarget(), ExplosionKind::Molotov); },
};

void surprise() {
    constexpr uint32_t framesPerSecond = 30;
    const uint32_t now = pacedFrames();
    if (!surprises) {
        nextSurprise = now + framesPerSecond;
    } else if (now >= nextSurprise) {
        nextSurprise = now + (static_cast<uint32_t>(surpriseSeconds) * framesPerSecond);
        events[randomBelow(count(events))]();
    }
}

} // namespace

void toys::update(bool isPaused) {
    if (isPaused) {
        bigBlast.stop();
        return;
    }
    if (Player::isTeleporting()) {
        return;
    }
    surprise();
    bigBlast.update();
    if (storm && isEvery(90)) {
        strike(findTarget());
    }
    if (launches && isEvery(90)) {
        launchAll();
    }
    if (dropsDead && isEvery(15)) {
        findVictim().kill();
    }
}

void toys::stop() {
    surprises = storm = dropsDead = launches = false;
    bigBlast.stop();
}

void toys::strikeAim() {
    constexpr float reach = 300.0F; /* metres */
    RayEnd end;
    if (!cameraRay(reach, end) || !end.hit) {
        showHelp("Look at something closer.");
    } else if (!strike(end.position)) {
        showHelp("Too close to you, your car or somebody you need.");
    }
}

void toys::blowUpWaypoint() {
    bigBlast.start();
}
