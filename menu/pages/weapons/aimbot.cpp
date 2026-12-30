#include "common/screen_box.hpp"
#include "weapons/aim_targets.hpp"
#include "weapons/bullets.hpp"
#include "weapons/recoil.hpp"
#include "weapons/silent_shots.hpp"
#include "weapons/weapons.hpp"

using namespace ol;

namespace {

enum class Help : uint8_t { Assist, LockOn };

bool isOn;
int32_t help; /* a Help */
int32_t strength;
int32_t smoothness;
bool goesToNext;
bool isSilent;
bool shootsByItself;
bool aimSnap; /* points at the nearest target once, when the player starts to aim */
int32_t silentShot;
int32_t field; /* how far from the crosshair a target may be */

constexpr const char *helpNames[] = {"Assist", "Lock on", nullptr};
constexpr IntRange strengthRange = {.min = 1, .max = 10, .step = 1, .initial = 5};

constexpr const char *silentNames[] = {"Hit", "Knock down", nullptr};
constexpr int32_t knocksDown = 1;
constexpr const char *fieldNames[] = {"Everywhere", "5 degrees", "10 degrees", "20 degrees", "45 degrees", nullptr};
constexpr float fieldAngles[] = {pi, 5.0F * degree, 10.0F * degree, 20.0F * degree, 45.0F * degree};
static_assert(count(fieldNames) == count(fieldAngles) + 1, "one name for each angle");

/* How much of the way to go in a frame, so that it takes as long at any frame rate. */
float partOf(float perSecond, float seconds) {
    const float x = perSecond * seconds;
    return 1.0F - (1.0F / (1.0F + x + (x * x * 0.5F))); /* near enough to 1 - e^-x */
}

float pitchOf(const Vec3 &direction) {
    return headingOf(-direction.z, direction.horizontalLength());
}

/* What is left of a turn besides what goes along with the target. */
Turn restOf(const Target &target) {
    return {.left = target.turn.left - target.motion.left, .up = target.turn.up - target.motion.up};
}

/* How far to go along with somebody who moves. The game counts the camera against the player's body, and only later in
 * the frame. The body turns after the camera, so by then it may be further and take the camera with it. That is always
 * the same part of the way, and it shows in how far the camera is beside the target one frame later. */
class Going {
  public:
    static Turn with(const Target &target) {
        return {.left = target.motion.left * part_, .up = target.motion.up};
    }

    /* `part` is how much of the rest the camera goes in a frame. Slower than that, or both would swing. */
    static void learn(const Target &target, float part) {
        constexpr float slower = 0.2F;
        constexpr float doubt = 0.05F * degree; /* small turns say little */
        constexpr float most = 2.0F;
        constexpr float farOff = 2.0F; /* more than any wrong part_ explains; it is still on the way there */
        const float motion = target.motion.left;
        const float behind = restOf(target).left * motion / ((motion * motion) + (doubt * doubt));
        if (__builtin_fabsf(behind) * part < farOff) {
            part_ = clamp(part_ + (clamp(behind, -1.0F, 1.0F) * slower * part), 0.0F, most);
        }
    }

    [[nodiscard]] static float part() { return part_; }

  private:
    static inline float part_ = 1.0F;
};

/* Turns the camera from where it looks now, to a place or on the way there. In a frame with this the game does not turn
 * it with the stick. */
void turnCamera(const Gaze &gaze, const Turn &wanted, const Vec3 &place) {
    const Player player = Player::current();
    const Vehicle vehicle = player.vehicle();
    const Vec3 body = vehicle ? vehicle.forward() : player.forward();
    const Turn turn = gaze.aroundPlayer(wanted, place);
    const float heading = withinTurn(gaze.heading() + turn.left - headingOf(body.x, body.y));
    menu::natives::cameraAim.call(heading > pi ? heading - fullTurn : heading, gaze.pitch() + turn.up - pitchOf(body));
}

/* The right stick. */
struct Push {
    static constexpr float rest = 15.0F; /* of 128; it is never quite in the middle */

    Turn way;            /* one long */
    float length = 0.0F; /* up to 128 */

    static Push now() {
        const Stick stick = padInput().rightStick;
        const Turn way = {.left = -static_cast<float>(stick.x), .up = -static_cast<float>(stick.y)};
        const float length = way.size();
        return length > 0.0F ? Push{.way = {.left = way.left / length, .up = way.up / length}, .length = length}
                             : Push{};
    }
};

/* For the log: how well it stays on somebody who runs. The last picture was drawn from where the camera is now. */
class RunLog {
  public:
    void add(const Gaze &gaze, const Target &target, float seconds) {
        constexpr float settling = 0.5F; /* seconds */
        const bool isSame = target.person == person_ && target.isRunning();
        if (!isSame) {
            finish();
            person_ = target.isRunning() ? target.person : Person();
            return;
        }
        since_ += seconds;
        if (since_ < settling) {
            return;
        }
        const Turn rest = gaze.onScreen(restOf(target));
        const float along = rest.left * (target.motion.left < 0.0F ? -1.0F : 1.0F);
        frames_++;
        miss_ += rest.size() * target.distance;
        behind_ += along * target.distance;
        pace_ += target.pace;
        distance_ += target.distance;
    }

    void finish() {
        constexpr int32_t enough = 30; /* frames */
        constexpr int32_t mostLines = 30;
        constexpr float toCentimetres = 100.0F;
        static int32_t lines;
        if (frames_ >= enough && lines < mostLines) {
            lines++;
            const float each = 1.0F / static_cast<float>(frames_);
            char text[200];
            TextWriter(text)
                .append("aimbot: ", frames_, " frames on somebody who runs, ")
                .append(static_cast<int32_t>(pace_ * each * 10.0F), " dm/s, ")
                .append(static_cast<int32_t>(distance_ * each), " m away: ")
                .append(static_cast<int32_t>(miss_ * each * toCentimetres), " cm beside, ")
                .append(static_cast<int32_t>(behind_ * each * toCentimetres), " behind; goes along by ")
                .append(static_cast<int32_t>(Going::part() * 100.0F), " %");
            log(text);
        }
        *this = {};
    }

  private:
    Person person_;
    float since_ = 0.0F;
    int32_t frames_ = 0;
    float miss_ = 0.0F; /* sums */
    float behind_ = 0.0F;
    float pace_ = 0.0F;
    float distance_ = 0.0F;
};

RunLog runLog;

/* --- Assist: a gentle pull while the stick rests, and a slower stick near a target ----------- */

class Assist {
  public:
    void stop() { *this = {}; }

    void run(TargetList &targets, const Gaze &gaze, float widest, float seconds) {
        const float cone = widest < pullAngle ? widest : pullAngle;
        targets.update(gaze, cone, seconds);
        const Target *target = targets.best(cone);
        targets.follow(target ? target->person : Person());

        const bool isPushed = Push::now().length > Push::rest;
        calm_ = isPushed ? 0.0F : clamp(calm_ + (seconds / calmSeconds), 0.0F, 1.0F);
        if (!target) {
            return;
        }
        const float reach = cone + target->halfWidth();
        const float nearness = clamp(1.0F - (target->angle / reach), 0.0F, 1.0F);
        const float power = static_cast<float>(strength) / static_cast<float>(strengthRange.max);
        if (isPushed) {
            if (!isAfter(*target, seconds)) {
                slowRightStick(1.0F - (mostFriction * power * nearness));
            }
            return;
        }
        runLog.add(gaze, *target, seconds);
        const float along = clamp(power * fullPower, 0.0F, 1.0F) * calm_ * clamp(nearness * 2.0F, 0.0F, 1.0F);
        if (power * fullPower >= 1.0F && calm_ >= 1.0F) {
            Going::learn(*target, partOf(settling, seconds));
        }
        const Turn all = Going::with(*target);
        const Turn motion = {.left = all.left * along, .up = all.up * along};
        if (target->angle > nearEnough || motion.size() > nearEnough) {
            const float speed = fastest * power * calm_ * (farthestPart + ((1.0F - farthestPart) * nearness));
            pull(gaze, *target, motion, speed * seconds, seconds);
        }
    }

  private:
    static constexpr float pullAngle = 6.0F * degree; /* how far from the crosshair it helps */
    static constexpr float fastest = 60.0F * degree;  /* for each second, at full strength */
    static constexpr float farthestPart = 0.3F;       /* of that speed for who is far from the crosshair */
    static constexpr float settling = 10.0F;          /* the last bit takes about a third of a second */
    static constexpr float mostFriction = 0.3F; /* what the stick loses at full strength; slow turns lose twice that */
    static constexpr float calmSeconds = 0.4F;  /* until the pull is back after the stick was used */
    static constexpr float nearEnough = 0.05F * degree;
    static constexpr float fullPower = 2.0F; /* from the middle of the strength on it goes along with the target */

    /* Whether the player turns after somebody who moves that way, where a slower stick would only be in the way. */
    static bool isAfter(const Target &target, float seconds) {
        constexpr float moving = 3.0F * degree; /* for each second */
        const Turn way = Push::now().way;
        return (way.left * target.motion.left) + (way.up * target.motion.up) > moving * seconds;
    }

    static void pull(const Gaze &gaze, const Target &target, const Turn &motion, float most, float seconds) {
        const Turn rest = restOf(target);
        const float angle = gaze.onScreen(rest).size();
        const float wanted = angle * partOf(settling, seconds);
        const float part = angle > 0.0F ? (wanted < most ? wanted : most) / angle : 0.0F;
        turnCamera(gaze, {.left = motion.left + (rest.left * part), .up = motion.up + (rest.up * part)}, target.point);
    }

    float calm_ = 1.0F; /* from 0 to 1 */
};

/* --- Lock on: the camera stays on one target, and the stick chooses which -------------------- */

/* One push of the stick is one step, and holding it gives another one now and then. */
class Flick {
  public:
    bool update(const Push &push, float seconds) {
        constexpr float pushed = 70.0F; /* of 128 */
        constexpr float released = 35.0F;
        constexpr float repeatSeconds = 0.4F;
        if (push.length < released) {
            state_ = Ready;
        } else if (state_ == Ready && push.length > pushed) {
            state_ = Held;
            held_ = 0.0F;
            return true;
        } else if (state_ == Held) {
            held_ += seconds;
            if (held_ >= repeatSeconds && push.length > pushed) {
                held_ = 0.0F;
                return true;
            }
        }
        return false;
    }

  private:
    enum State : uint8_t { Waiting, Ready, Held };

    State state_ = Waiting; /* a stick that is already pushed at the start does not count */
    float held_ = 0.0F;
};

class LockOn {
  public:
    void stop() { *this = {}; }

    void run(TargetList &targets, const Gaze &gaze, float widest, float seconds) {
        targets.update(gaze, widest > flickAngle ? widest : flickAngle, seconds);
        const Push push = Push::now();
        const bool isFlicked = flick_.update(push, seconds);
        Target *target = isLocked_ ? targets.followed() : nullptr;
        if (isLocked_ && (!target || !target->isVisible())) {
            choosesNext_ = goesToNext || person_.isAlive();
            isLocked_ = false;
            pause_ = pauseSeconds;
            target = nullptr;
            targets.follow({});
        }
        pause_ -= seconds;
        if (isFlicked) {
            const Turn start = target ? target->turn : Turn{};
            if (Target *next = targets.nextTo(start, push.way, gaze)) {
                target = next;
                lock(targets, *next);
            }
        } else if (!isLocked_ && choosesNext_ && pause_ <= 0.0F) {
            target = targets.best(widest);
            if (target) {
                lock(targets, *target);
            }
        }
        if (target) {
            slowRightStick(0.0F);
            follow(gaze, *target, seconds);
        }
    }

  private:
    static constexpr float flickAngle = 35.0F * degree; /* about what the screen shows to each side */
    static constexpr float pauseSeconds = 0.25F;        /* before it goes to the next one */
    static constexpr float turning = 36.0F;             /* of the way for each second, divided by the smoothness */
    static constexpr float stiffer = 6.0F;              /* times as much for each second on the same target */
    static constexpr float stiffest = 45.0F;

    void lock(TargetList &targets, const Target &target) {
        targets.follow(target.person);
        person_ = target.person;
        isLocked_ = true;
        lockedFor_ = 0.0F;
        spot_ = target.spot;
    }

    /* Turns softly to where they are, more softly at first. Where they go it follows at once. */
    void follow(const Gaze &gaze, const Target &target, float seconds) {
        lockedFor_ = target.spot == spot_ ? lockedFor_ + seconds : 0.0F; /* softly to another part too */
        spot_ = target.spot;
        float part = 1.0F;
        if (smoothness > 0) {
            const float speed = turning / static_cast<float>(smoothness) * (1.0F + (stiffer * lockedFor_));
            part = partOf(speed < stiffest ? speed : stiffest, seconds);
        }
        runLog.add(gaze, target, seconds);
        Going::learn(target, part);
        const Turn motion = Going::with(target);
        const Turn rest = restOf(target);
        turnCamera(gaze, {.left = motion.left + (rest.left * part), .up = motion.up + (rest.up * part)}, target.point);
        mark(target);
    }

    static void mark(const Target &target) {
        constexpr float size = 12.0F;
        constexpr uint32_t red = 0xff3030;
        ScreenPoint place;
        if (findPoint(target.point, place)) {
            drawDot(place, size, red);
        }
    }

    Flick flick_;
    Person person_;
    bool isLocked_ = false;
    bool choosesNext_ = true; /* by itself, without a flick */
    float pause_ = 0.0F;
    float lockedFor_ = 0.0F;
    Spot spot_ = Spot::Head;
};

TargetList targets;
Assist assist;
LockOn lockOn;

SilentShots silentShots;

void letGo() {
    targets.clear();
    assist.stop();
    lockOn.stop();
    runLog.finish();
    logSight();
}

/* Turns to the best target at once. */
void snap(const Gaze &gaze) {
    targets.update(gaze, fieldAngles[field], frameSeconds());
    if (const Target *target = targets.best(fieldAngles[field])) {
        targets.follow(target->person);
        turnCamera(gaze, target->turn, target->point);
    }
}

bool isOnTarget() {
    const Target *const target = targets.followed();
    if (target && target->isVisible() && target->angle <= target->halfWidth()) {
        return true;
    }
    const RayEnd *const end = playerShots.crosshair();
    const Person person = end && end->hit ? end->entity.asPerson() : Person();
    return person && canShootAt(person, end->position);
}

/* Pulls the trigger while the crosshair is on somebody, as long as the player does not. The game does the rest, so the gun
 * needs ammo, kicks and is as fast as ever. */
void pullTrigger() {
    constexpr uint32_t heldFrames = 3; /* paced ones; one pull is one shot of most guns */
    constexpr uint32_t freeFrames = 4;
    static uint32_t since;
    static bool wasOn;
    const Weapon weapon = playerShots.weapon();
    if (!playerShots.isReady() || padInput().isHeld(buttons::r2) || !isForManyShots(weapon) || !isOnTarget()) {
        wasOn = false;
        return;
    }
    if (!wasOn) {
        wasOn = true;
        since = pacedFrames();
    }
    if (isAutomatic(weapon) || (pacedFrames() - since) % (heldFrames + freeFrames) < heldFrames) {
        playerShots.pullTrigger();
    }
}

void aim() {
    constexpr uint32_t snapFrames = 6;
    static uint32_t heldFrames;
    if (!(isOn || aimSnap) || !playerShots.isAiming()) {
        heldFrames = 0;
        letGo();
        return;
    }
    const Gaze gaze = Gaze::now();
    heldFrames++;
    if (aimSnap && heldFrames <= snapFrames) {
        snap(gaze);
    } else if (isOn && help == static_cast<int32_t>(Help::LockOn)) {
        lockOn.run(targets, gaze, fieldAngles[field], frameSeconds());
    } else if (isOn) {
        assist.run(targets, gaze, fieldAngles[field], frameSeconds());
    }
}

void frame() {
    if (isSilent) {
        silentShots.shoot(silentShot == knocksDown, fieldAngles[field]);
    }
    silentShots.update();
    aim();
    if (shootsByItself) {
        pullTrigger();
    }
}

constexpr IntRange reachRange = {.min = 10, .max = 150, .step = 10, .initial = 80};
constexpr IntRange smoothRange = {.min = 0, .max = 9, .step = 1, .initial = 3};

constexpr Setting settings[] = {
    {"aimbot", isOn, false},
    {"aimbot_help", help, helpNames, 0},
    {"aimbot_strength", strength, strengthRange},
    {"aimbot_next", goesToNext, true},
    {"aim_snap", aimSnap, false},
    {"silent_aim", isSilent, false},
    {"silent_aim_shot", silentShot, silentNames, 0},
    {"aimbot_at", targetRules.part, aimPartNames, 0},
    {"aimbot_animals", targetRules.animals, false},
    {"aimbot_police", targetRules.police, true},
    {"aimbot_in_vehicles", targetRules.inVehicles, true},
    {"aimbot_enemies_only", targetRules.enemiesOnly, false},
    {"aimbot_field", field, fieldNames, 3},
    {"aimbot_distance", targetRules.reach, reachRange},
    {"aimbot_smoothness", smoothness, smoothRange},
    {"aimbot_only_seen", targetRules.onlySeen, true},
    {"aimbot_vehicle_aim", targetRules.rideAim, rideAimNames, 0},
    {"aimbot_vehicle_part", targetRules.ridePart, ridePartNames, 0},
    {"triggerbot", shootsByItself, false},
};

constexpr Item targetItems[] = {
    Choice("Aim at", targetRules.part, aimPartNames)
        .about("When it is behind something, the nearest part that can be seen, until it is free again."),
    Toggle("Only who you can see", targetRules.onlySeen)
        .about("Nobody behind walls or cars. When off, it also aims at those you cannot hit."),
    Choice("Area around the crosshair", field, fieldNames)
        .withoutPosition()
        .about("How far from the crosshair a target may be; Assist never looks further than 6 degrees."),
    Number("Max distance (m)", targetRules.reach, reachRange),
    Section("People and animals"),
    Toggle("Enemies only", targetRules.enemiesOnly)
        .about("Only zombies and people whose group hates you. Not police or others who shoot at you."),
    Toggle("Target police", targetRules.police),
    Toggle("Target animals", targetRules.animals),
    Section("Vehicles"),
    Toggle("Target people in vehicles", targetRules.inVehicles)
        .about("What can be seen of them through the windows or an open door."),
    Choice("In vehicles, aim at", targetRules.rideAim, rideAimNames)
        .needs(needs<rideNeeds>)
        .about("The vehicle first stops it, then goes for the people. Never yours, or one with a friend in it."),
    Choice("Part of the vehicle", targetRules.ridePart, ridePartNames)
        .needs(needs<rideNeeds>)
        .about("Automatic takes the nearest one that still works; the fuel tank only from 20 m, as it may explode."),
};
constexpr Page targetPage = {.title = "Whom and where to aim", .items = targetItems};

constexpr Item items[] = {
    Toggle("Aimbot (hold L2)", isOn).needs(needs<aimbotNeeds>).about("Helps you aim at people while you hold L2."),
    Choice("Aim help", help, helpNames)
        .needs(needs<aimbotNeeds>)
        .about("Assist pulls gently; Lock on stays on one target until the right stick picks another."),
    Number("Assist strength", strength, strengthRange)
        .needs(needs<aimbotNeeds>)
        .about("How hard Assist pulls, and how much it slows the right stick near a target."),
    Number("Lock on softness (0 = at once)", smoothness, smoothRange)
        .needs(needs<aimbotNeeds>)
        .about("Higher turns more slowly to a new target."),
    Toggle("Lock on to the next after a kill", goesToNext)
        .needs(needs<aimbotNeeds>)
        .about("When off, push the right stick to choose the next one."),
    Toggle("Aim snap", aimSnap)
        .needs(needs<aimbotNeeds>)
        .about("Turns the camera to the nearest target for a moment when you press L2."),
    Section("Silent aim"),
    Toggle("Silent aim (shots find the target)", isSilent)
        .needs(needs<targetNeeds, shotNeeds, SilentShots::hitNeeds, natives::pedCurrentWeapon>)
        .about("While you aim with L2, every shot also hits the target closest to the crosshair."),
    Choice("Silent shots", silentShot, silentNames)
        .needs(needs<targetNeeds, shotNeeds, SilentShots::knockNeeds, natives::pedCurrentWeapon>)
        .about("Hit does damage, Knock down only makes the target fall. Vehicles are always hit."),
    Section("Triggerbot"),
    Toggle("Triggerbot", shootsByItself)
        .foundBy("auto shoot fire")
        .needs(needs<aimbotNeeds, shotHitNeeds>)
        .about("While you aim with L2, your gun shoots by itself at whom the crosshair is on. It uses ammo. Not with launchers."),
    Section("For all of these"),
    Submenu("Whom and where to aim", targetPage)
        .icon(icons::people)
        .about("Head or body, how far, enemies only, police, animals and vehicles."),
};

} // namespace

const Feature aimbotFeature = {
    .settings = settings,
    .init =
        [] {
            silentShots.forget();
            letGo();
            forgetSight();
        },
    .frame = frame,
};

const Page aimbotPage = {.title = "Aimbot", .items = items};
