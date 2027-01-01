#include "weapons/bullets.hpp"

#include "common/common.hpp"
#include "player/moves.hpp"
#include "player/player.hpp"
#include "weapons/hit_history.hpp"
#include "weapons/rockets.hpp"

using namespace ol;

int32_t laser;
const char *const laserNames[] = {"Off", "Red", "Green", "Blue", nullptr};
int32_t slowAim;
const char *const slowAimNames[] = {"Off", "While aiming (L2)", "While shooting (L2 + R2)", nullptr};
int32_t slowAimSpeed;
const char *const slowAimSpeeds[] = {"x0.5", "x0.25", "x0.1", nullptr};

namespace {

bool pushing;
bool guidedRockets;

/* How much the bullets of the player hurt people, as a part of what they usually do. The game keeps a number for each kind of
 * damage with the person who does it, 1 at first, so nothing of the weapon changes. */
class BulletPower {
  public:
    static constexpr float usual = 1.0F;

    void update(const Player &player, float power) {
        constexpr uint32_t often = 60; /* frames, as the game may forget it */
        if (person_.handle() && (power == usual || person_ != player)) {
            set(person_, usual);
            person_ = {};
        }
        if (power != usual && player && (!person_.handle() || power != power_ || frameNumber() - since_ >= often)) {
            set(player, power);
            person_ = player;
            power_ = power;
            since_ = frameNumber();
        }
    }

    void forget() { person_ = {}; }

  private:
    static void set(const Entity &person, float power) {
        constexpr int32_t kinds[] = {4, 5, 6}; /* ordinary bullets, those of special ammo, and of the heaviest rifle */
        for (const int32_t kind : kinds) {
            menu::natives::pedDamageDoneScale.call(person, kind, power);
        }
    }

    Entity person_; /* whose bullets are changed */
    float power_ = usual;
    uint32_t since_ = 0;
};

BulletPower power;

/* Not nothing at all, as the game may forget a hit without damage. */
constexpr float sleepPower = 0.001F;

float wantedPower() {
    constexpr float deadly = 100.0F;
    if (sleepBullets) {
        return sleepPower;
    }
    return oneShotKill ? deadly : BulletPower::usual;
}

/* --- What a shot does ------------------------------------------------------------------------- */

/* Everybody who sleeps takes a place in a list of the game, which stops the game when it is full. So only so many may sleep. */
class Sleepers {
  public:
    void forget() {
        for (Sleeper &one : list_) {
            one.isThere = false;
        }
    }

    bool hasRoom() { return find() != nullptr; }

    void add() {
        if (Sleeper *const place = find()) {
            *place = {.since = pacedFrames(), .isThere = true};
        }
    }

  private:
    struct Sleeper {
        uint32_t since;
        bool isThere;
    };

    static constexpr int32_t most = 16;
    static constexpr uint32_t longest = 120 * 30; /* paced frames until one is surely awake */

    Sleeper *find() {
        for (Sleeper &one : list_) {
            if (!one.isThere || pacedFrames() - one.since > longest) {
                return &one;
            }
        }
        return nullptr;
    }

    Sleeper list_[most] = {};
};

Sleepers sleepers;

/* They wake up by themselves, so nobody is left lying around. */
void putToSleep(const Person &person) {
    constexpr int32_t extraTime = 60 * 1000; /* milliseconds, after the 45 to 55 seconds of the game */
    constexpr bool forever = false;
    if (sleepers.hasRoom() && person.isAlive() && person.isOut() && !person.isAnimal() &&
        (menu::natives::pedIsKnockedOut.call<uint32_t>(person) & 1U) == 0) {
        menu::natives::pedKnockOut.call(person, extraTime, forever);
        sleepers.add();
    }
}

/* A mission can only go on when those it wants dead can die, so what the bullets would have done is done to its people. */
void hurt(const Person &person, float damage) {
    constexpr float leastOfGame = 1.0F; /* bigger ones are not made small by sleepPower */
    if (!person.isAlive() || !menu::natives::entityVulnerable.call<bool>(person)) {
        return;
    }
    const auto lost = static_cast<int32_t>((damage < leastOfGame ? damage / sleepPower : damage) + 0.5F);
    if (const int32_t health = person.health(); health > lost) {
        person.setHealth(health - lost);
    } else {
        person.kill();
    }
}

HitHistory hitHistory;
bool knowsHits; /* the history has shown one, so the crosshair need not be asked */

void useHit(const Person &person, float damage) {
    if (!knowsHits) {
        knowsHits = true;
        log("sleep bullets: the game's list of hits can be seen");
    }
    if (isPartOfMission(person)) {
        hurt(person, damage);
    } else {
        putToSleep(person);
    }
}

/* Bullets only kill people, and a vehicle takes many. Not close to the player, whom the blast would kill. */
void destroy(const Vehicle &vehicle) {
    constexpr float blastRadius = 9.0F; /* metres */
    constexpr uint32_t framesBetween = 5; /* many explosions at once are too much for the game */
    static uint32_t last;
    const Player player = Player::current();
    if (pacedFrames() - last < framesBetween || vehicle == player.vehicle() || !isFree(vehicle) ||
        vehicle.distanceTo(player) < blastRadius || vehicle.health() <= 0) {
        return;
    }
    last = pacedFrames();
    vehicle.explode();
}

/* Who stands holds on to the ground, so people are knocked over first. */
void throwAway(const Entity &entity) {
    constexpr float speed = 25.0F; /* metres per second */
    const Player player = Player::current();
    if (entity == Entity(player.vehicle()) || !isFree(entity)) {
        return;
    }
    if (entity.kind() == EntityKind::Person) {
        bracePlayer();
        knockOverAt(entity.position());
    }
    entity.push(cameraForward(), speed);
}

/* The bullets of rapid fire, where no silent shot took them to somebody. */
void shootAhead() {
    constexpr int32_t damage = 40;
    constexpr Vec3 shoulder = {.z = 0.5F}; /* above the middle of the player */
    if (const RayEnd *const end = playerShots.crosshair()) {
        fireBullet(Player::current().position() + cameraForward().horizontal() + shoulder, end->position, playerShots.weapon(),
                   damage);
    }
}

void useShots() {
    const ShotWatch::How how = playerShots.now();
    if (how == ShotWatch::None) {
        return;
    }
    if (how == ShotWatch::Extra && !playerShots.wasShotAt()) {
        shootAhead();
    }
    ShotHit hit;
    if (!(sleepBullets || oneShotKill || pushing) || !playerShots.findHit(hit) || !hit.entity) {
        return;
    }
    const Person person = hit.entity.asPerson();
    if (sleepBullets && person && (!knowsHits || playerShots.wasShotAt()) && !isPartOfMission(person)) {
        putToSleep(person);
    }
    if (oneShotKill && !sleepBullets) {
        if (const Vehicle vehicle = hit.entity.asVehicle()) {
            destroy(vehicle);
        }
    }
    if (pushing) {
        throwAway(hit.entity);
    }
}

/* --- While aiming ----------------------------------------------------------------------------- */

/* A light alone is hardly seen by day. The crosshair is always the middle of the picture, so a dot there is never late, also
 * while the camera moves. */
class LaserDot {
  public:
    void draw(uint32_t color) {
        constexpr ScreenPoint middle = {.x = 0.5F, .y = 0.5F};
        /* On the stage, from the glow around it to the bright core. */
        struct Part {
            float width;
            float height;
            int32_t alpha;
        };
        constexpr Part parts[] = {
            {.width = 40.0F, .height = 28.0F, .alpha = 45}, {.width = 28.0F, .height = 40.0F, .alpha = 45},
            {.width = 24.0F, .height = 14.0F, .alpha = 235}, {.width = 14.0F, .height = 24.0F, .alpha = 235},
            {.width = 20.0F, .height = 20.0F, .alpha = 235},
        };
        constexpr float core = 8.0F;
        constexpr uint32_t bright = 0xFFFFFF;
        if (!areKnown(needs<dotNeeds>) || isQuickWheelOpen() || isTyping()) {
            hide();
            return;
        }
        kept_.begin();
        for (const Part &part : parts) {
            drawBlockAt(middle, part.width, part.height, color, part.alpha);
        }
        drawBlockAt(middle, core, core, bright, parts[count(parts) - 1].alpha);
        kept_.end();
    }

    void hide() { kept_.clear(); }

    /* On the render thread. */
    void restore() { kept_.restore(); }

  private:
    static inline Drawing room_[6];

    KeptDrawings kept_{room_};
};

constinit LaserDot dot;

/* For the log, once: why the two below do something or nothing. */
class AimReport {
  public:
    void update() {
        constexpr int32_t enough = 30; /* frames with L2 */
        if (frames_ >= enough || !padInput().isHeld(buttons::l2)) {
            return;
        }
        frames_++;
        ready_ += playerShots.isReady() ? 1 : 0;
        if (playerShots.isReady() && laser != 0) {
            const RayEnd *const end = playerShots.crosshair();
            answers_ += end ? 1 : 0;
            hits_ += end && end->hit ? 1 : 0;
            metres_ = end && end->hit ? end->position.distance(cameraPosition()) : metres_;
        }
        if (frames_ == enough) {
            char text[200];
            TextWriter(text)
                .append("while aiming: ", ready_, " of ", frames_)
                .append(" frames with L2 were with a gun, weapon ", Hex{static_cast<uint32_t>(playerShots.weapon())}, "; laser ", laser)
                .append(", ", answers_, " answers, ", hits_)
                .append(" hits, the last one ", static_cast<int32_t>(metres_), " m away; slow motion ", slowAim);
            log(text);
        }
    }

  private:
    int32_t frames_ = 0;
    int32_t ready_ = 0;
    int32_t answers_ = 0;
    int32_t hits_ = 0;
    float metres_ = 0.0F;
};

AimReport aimReport;

void shineLaser() {
    constexpr uint32_t colors[] = {0xFF2020, 0x20FF40, 0x3070FF}; /* of the dot, a little brighter than the light */
    constexpr float before = 0.1F; /* the surface, in metres */
    constexpr float radius = 0.35F;
    constexpr float strength = 60.0F;
    constexpr int32_t full = 255;
    dot.draw(colors[laser - 1]);
    const RayEnd *const end = playerShots.crosshair();
    if (end && end->hit) {
        menu::natives::light.call(end->position - (cameraForward() * before), laser == 1 ? full : 0, laser == 2 ? full : 0,
                                  laser == 3 ? full : 0, radius, strength);
    }
}

void whileAiming() {
    constexpr int32_t whileShooting = 2;
    constexpr float speeds[] = {0.5F, 0.25F, 0.1F}; /* as in slowAimSpeeds */
    static_assert(count(speeds) == count(slowAimSpeeds) - 1);
    if (laser == 0 && slowAim == 0) {
        dot.hide();
        return;
    }
    aimReport.update();
    if (laser != 0 && playerShots.isReady()) {
        shineLaser();
    } else {
        dot.hide();
    }
    if (slowAim != 0 && playerShots.isReady() && (slowAim != whileShooting || padInput().isHeld(buttons::r2))) {
        moves::slowFor(speeds[slowAimSpeed]);
    }
}

void frame() {
    power.update(Player::current(), wantedPower());
    if (Player::isTeleporting()) {
        dot.hide();
        return;
    }
    if (sleepBullets || oneShotKill || pushing || rapidFire) {
        useShots();
    }
    if (!sleepBullets) {
        hitHistory.forget();
    } else if (isEvery(2)) {
        hitHistory.update(Player::current(), useHit);
    }
    whileAiming();
    if (guidedRockets) {
        guideRockets();
    }
}

/* The clock of the game may be earlier in another save. Then new hits would look older than the last one here. */
constexpr Events events = {.playEnded = [] {
    dot.hide();
    hitHistory.forget();
}};

constexpr Setting settings[] = {
    {"one_shot_kill", oneShotKill, false},
    {"sleep_bullets", sleepBullets, false},
    {"rapid_fire", rapidFire, false},
    {"push_bullets", pushing, false},
    {"guided_rockets", guidedRockets, false},
    {"laser", laser, laserNames, 0},
    {"slow_aim", slowAim, slowAimNames, 0},
    {"slow_aim_speed", slowAimSpeed, slowAimSpeeds, 1},
};

constexpr Item items[] = {
    Toggle("One shot kill", oneShotKill)
        .icon(icons::skull)
        .needs(needs<shotHitNeeds, menu::natives::pedDamageDoneScale, natives::vehicleExplode>)
        .onChange([] { sleepBullets = sleepBullets && !oneShotKill; })
        .about("Every bullet of yours is deadly, and vehicles further than 9 m away explode. Not who the game protects."),
    Toggle("Sleep bullets", sleepBullets)
        .icon(icons::heart)
        .foundBy("knock out stun non-lethal")
        .needs(needs<shotHitNeeds, menu::natives::pedDamageDoneScale, menu::natives::pedKnockOut, menu::natives::pedIsKnockedOut,
                     HitHistory::needs, menu::natives::entityVulnerable, natives::entitySetHealth>)
        .onChange([] { oneShotKill = oneShotKill && !sleepBullets; })
        .about("Everybody you hit sleeps for about 2 minutes, at most 16 people at once. In a mission, its own people are hurt as usual."),
    Toggle("Rapid fire", rapidFire)
        .icon(icons::gun)
        .needs(needs<shotHitNeeds, bulletNeeds>)
        .about("Aim with L2 and hold R2: ten more bullets a second, without using ammo. Not with launchers."),
    Toggle("Forcefield bullets", pushing)
        .icon(icons::bolt)
        .foundBy("push")
        .needs(needs<shotHitNeeds, Entity::velocityNeeds, natives::explosion>)
        .about("What you shoot is thrown away from you, except what a mission needs."),
    Toggle("Guided rockets", guidedRockets)
        .icon(icons::bomb)
        .needs(needs<guidedRocketNeeds>)
        .about("With the Hauners H-AT in your hands: turn the camera to steer the rocket while it flies."),
};

} // namespace

const Feature bulletsFeature = {.settings = settings,
                                .init =
                                    [] {
                                        power.forget();
                                        sleepers.forget();
                                        hitHistory.forget();
                                        knowsHits = false;
                                        playerShots.forget();
                                        dot.hide();
                                        aimReport = {};
                                    },
                                .frame = frame,
                                .events = &events,
                                .render = [] { dot.restore(); },
                                .stop = endsByItself,
                                .clear = [] { laser = slowAim = 0; }};

const Page bulletsPage = {.title = "Bullets", .items = items};
