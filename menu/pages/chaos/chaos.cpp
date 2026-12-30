#include "chaos/chaos.hpp"

#include "chaos/crowd.hpp"
#include "chaos/targets.hpp"
#include "chaos/toys.hpp"
#include "chaos/zombies.hpp"
#include "common/common.hpp"
#include "player/player.hpp"

using namespace ol;

namespace {

constexpr float radius = 45.0F;

bool rainsFire;
bool pullsVehicles;

/* Nothing that a mission needs, and nobody who follows the player. */
template <void (*use)(const Entity &entity)> void eachFree(EntityKind kind) {
    eachNear(kind, radius, [](const Entity &entity) {
        if (isFree(entity)) {
            use(entity);
        }
    });
}

/* Many explosions in one frame are too much for the game, so they come one after the other. */
constexpr int32_t mostWaiting = 24;
Vehicle waiting[mostWaiting];
int32_t waitingCount;

void explodeVehicles() {
    waitingCount = 0;
    eachFree<[](const Entity &entity) {
        if (waitingCount < mostWaiting) {
            waiting[waitingCount++] = entity.asVehicle();
        }
    }>(EntityKind::Vehicle);
}

void explodeNext() {
    constexpr uint32_t pause = 4;
    if (waitingCount > 0 && isEvery(pause)) {
        if (const Vehicle vehicle = waiting[--waitingCount]) {
            vehicle.explode();
        }
    }
}

void pushAway(const Entity &entity) {
    constexpr float force = 22.0F;
    const Vec3 way = (entity.position() - Player::current().position()).horizontal().normalized();
    entity.push(way + Vec3{.z = 0.5F}, force);
}

void shockwave() {
    bracePlayer(); /* the push also reaches who stands next to the player */
    eachFree<pushAway>(EntityKind::Vehicle);
    eachFree<[](const Entity &entity) {
        knockOverAt(entity.position());
        pushAway(entity);
    }>(EntityKind::Person);
}

void launchVehicles() {
    eachFree<[](const Entity &entity) { entity.push({.z = 1.0F}, 18.0F); }>(EntityKind::Vehicle);
}

void killPeople() {
    eachFree<[](const Entity &entity) { entity.asPerson().kill(); }>(EntityKind::Person);
}

void clearVehicles() {
    eachFree<[](const Entity &entity) { entity.remove(); }>(EntityKind::Vehicle);
}

void explodeAhead() {
    constexpr float distance = 15.0F;
    const Player player = Player::current();
    explodeAt(alongGround(player.position(), player.forward().horizontal().normalized() * distance),
              ExplosionKind::Rocket, 1.0F);
}

/* Explosions around the player, but never close by. */
void rainFire() {
    constexpr uint32_t pause = 20;
    constexpr float nearest = 18.0F;
    constexpr float width = 45.0F;
    if (!rainsFire || !isEvery(pause)) {
        return;
    }
    const Vec3 middle = Player::current().position();
    Vec3 place = {
        .x = middle.x + randomBetween(-width, width), .y = middle.y + randomBetween(-width, width), .z = middle.z + 2.0F};
    float ground = 0.0F;
    if (place.distance(middle) > nearest && surfaceBelow(place + Vec3{.z = 30.0F}, ground)) {
        place.z = ground;
        explodeByNobodyAt(place, ExplosionKind::Rocket, 1.0F);
    }
}

Vec3 hole;

void pullIn() {
    constexpr uint32_t pause = 3;
    constexpr float ahead = 22.0F;
    if (!pullsVehicles || !isEvery(pause)) {
        return;
    }
    const Player player = Player::current();
    hole = player.position() + (player.forward().horizontal().normalized() * ahead) + Vec3{.z = 8.0F};
    eachFree<[](const Entity &entity) {
        constexpr float pull = 14.0F;
        entity.setVelocity((hole - entity.position()).normalized() * pull);
    }>(EntityKind::Vehicle);
}

void frame() {
    const bool isPaused = isMissionOn();
    explodeNext();
    zombies::update(isPaused);
    crowd::update(isPaused);
    toys::update(isPaused);
    if (!Player::isTeleporting() && !isPaused) {
        rainFire();
        pullIn();
    }
}

constexpr auto near = needs<nearbyNeeds, Entity::velocityNeeds>;
constexpr const OffsetId *toyNeeds = needs<toys::toyNeeds>;
constexpr const OffsetId *crowdNeeds = needs<toys::crowdNeeds>;

constexpr Item items[] = {
    Submenu("Zombies", zombiesPage).icon(icons::skull).about("They come from all sides and attack you. How many, how fast and how strong."),
    Section("Goes on until you switch it off"),
    Toggle("Meteor shower", rainsFire)
        .icon(icons::bomb)
        .about("Explosions around you. Turn on god mode first.")
        .pausedWhile(chaosPause)
        .needs(needs<natives::explosion, natives::surfaceHeight>),
    Toggle("Black hole for vehicles", pullsVehicles).icon(icons::disc).pausedWhile(chaosPause).needs(near),
    Toggle("Nasty surprises", toys::surprises)
        .icon(icons::bomb)
        .about("Again and again lightning, an explosion, a fire, or everything flies up.")
        .pausedWhile(chaosPause)
        .needs(toyNeeds),
    Number("Seconds between them", toys::surpriseSeconds, toys::surpriseRange).icon(icons::clock).about("For Nasty surprises."),
    Toggle("Lightning storm", toys::storm)
        .icon(icons::bolt)
        .about("Lightning hits somebody around you every 3 seconds.")
        .pausedWhile(chaosPause)
        .needs(toyNeeds),
    Toggle("Launch cars and people", toys::launches)
        .icon(icons::car)
        .about("Up to 16 cars and 8 people within 60 m, every 3 seconds.")
        .pausedWhile(chaosPause)
        .needs(toyNeeds),
    Toggle("People drop dead", toys::dropsDead)
        .icon(icons::skull)
        .about("One after another, 15 to 60 m away from you.")
        .pausedWhile(chaosPause)
        .needs(toyNeeds),
    Choice("Mood", crowd::mood, crowd::moodNames)
        .icon(icons::people)
        .about("How up to 24 people in the street behave. Not the police, your bodyguards or people of a mission.")
        .pausedWhile(chaosPause)
        .needs(crowdNeeds),
    Section("Happens once"),
    Action("Explosion 15 m ahead", explodeAhead).icon(icons::bomb).needs(needs<natives::pedExplosion>),
    Action("Lightning where I look", toys::strikeAim)
        .icon(icons::bolt)
        .about("Up to 300 m away.")
        .pausedWhile(chaosPause)
        .needs(toyNeeds),
    Action("Huge explosion at the waypoint", toys::blowUpWaypoint)
        .icon(icons::bomb)
        .pausedWhile(chaosPause)
        .needs(toyNeeds),
    Action("Shockwave", shockwave)
        .icon(icons::bolt)
        .about("Throws people and vehicles away from you.")
        .needs(needs<nearbyNeeds, Entity::velocityNeeds, natives::explosion>),
    Action("Launch all vehicles", launchVehicles).icon(icons::car).needs(near),
    Action("Blow up all vehicles", explodeVehicles).icon(icons::bomb).needs(needs<nearbyNeeds, natives::vehicleExplode>),
    Action("Kill everybody nearby", killPeople)
        .icon(icons::skull)
        .about("Except people that a mission needs.")
        .needs(needs<nearbyNeeds, Person::healthNeeds>),
    Action("Remove all vehicles nearby", clearVehicles).icon(icons::cross).needs(needs<nearbyNeeds, Entity::removeNeeds>),
};

} // namespace

void stopChaos() {
    rainsFire = pullsVehicles = false;
    waitingCount = 0;
    zombies::stop();
    crowd::stop();
    toys::stop();
}

/* It also ends when the player dies or another save is loaded. */
constexpr Events events = {
    .playEnded = stopChaos,
    .playerDied = stopChaos,
    .vehicleEntered = rememberOwnCar,
};

/* Nothing of it is saved, so a load never starts with it. */
const Feature chaosFeature = {.init = stopChaos, .frame = frame, .events = &events, .stop = stopChaos};

const Page chaosPage = {.title = "Chaos", .items = items};
