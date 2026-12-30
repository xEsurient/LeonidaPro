#include "weapons/aim_targets.hpp"

#include "common/fight.hpp"
#include "common/skeleton.hpp"

using namespace ol;

namespace {

constexpr float searchSeconds = 0.1F; /* between two searches */
constexpr float checkSeconds = 0.1F;  /* between two looks for walls at the same one */

bool isWanted(const Person &person) {
    if (!person.isAlive() || !person.isOut()) {
        return false;
    }
    const PersonGroup group = groupOf(person);
    return (targetRules.police || group != PersonGroup::Police) &&
           (targetRules.animals || !person.isAnimal()) && (targetRules.inVehicles || !person.vehicle()) &&
           (!targetRules.enemiesOnly || isEnemy(person));
}

RideAim rideAim() {
    return static_cast<RideAim>(targetRules.rideAim);
}

/* From `first` up to but without `end`. */
struct Spots {
    int32_t first;
    int32_t end;
};
constexpr Spots spotsOfPerson = {.first = 0, .end = personSpots};
constexpr Spots spotsOfRide = {.first = personSpots, .end = spotCount};

Spots spotsOf(const Target &target) {
    return target.aimsAtRide ? spotsOfRide : spotsOfPerson;
}

constexpr bool isWheel(Spot spot) {
    return spot >= Spot::FrontLeftWheel && spot <= Spot::RearRightWheel;
}

constexpr uint32_t bitOf(Spot spot) {
    return 1U << static_cast<uint32_t>(spot);
}

/* Whether the player wants this part of vehicles to be hit. */
bool isChosenPart(Spot spot) {
    switch (static_cast<RidePart>(targetRules.ridePart)) {
    case RidePart::Tyres:
        return isWheel(spot);
    case RidePart::Engine:
        return spot == Spot::Engine;
    case RidePart::Tank:
        return spot == Spot::Tank;
    default:
        return true;
    }
}

bool isWhole(const Target &target, Spot spot) {
    return (target.broken & bitOf(spot)) == 0;
}

/* Whether it may be shot at now. Only who asks for the tank gets it from close by, as it may explode. */
bool isUsable(const Target &target, Spot spot) {
    constexpr float farFromTank = 20.0F; /* metres */
    if (static_cast<int32_t>(spot) < personSpots) {
        return true;
    }
    const bool isTooClose = spot == Spot::Tank && static_cast<RidePart>(targetRules.ridePart) != RidePart::Tank &&
                            target.distance < farFromTank;
    return isChosenPart(spot) && isWhole(target, spot) && !isTooClose;
}

Spot spotAt(int32_t index) {
    return static_cast<Spot>(index);
}

/* How far in front of a spot its own vehicle may be: the outside of a wheel, or the bonnet over the engine. In front of
 * somebody it is a door or the roof. */
float depthOf(Spot spot) {
    constexpr float metal = 0.08F; /* metres; people are not that thin */
    constexpr float wheel = 0.45F;
    constexpr float engine = 0.8F;
    constexpr float tank = 0.6F;
    if (isWheel(spot)) {
        return wheel;
    }
    return spot == Spot::Engine ? engine : (spot == Spot::Tank ? tank : metal);
}

struct Asked {
    int32_t rays = 0;
    int32_t missed = 0;
};

/* For the log: what was in the way of those who were looked for. One line each time the player lets go. */
class SightLog {
  public:
    enum End : uint8_t { NoAnswer, Free, ThroughGlass, World, Object, Vehicle, Other, Ends };

    static void add(End end, float distance, float gap = 0.0F) {
        ends_[end]++;
        if (end >= World) {
            distance_ += distance;
            gap_ += gap;
        }
    }

    /* Now and then the rays of older versions are asked too, where something is in the way now. */
    static void compare(const Vec3 &from, const Vec3 &point, const Entity &ignored) {
        constexpr uint32_t between = 30; /* a second */
        if (pacedFrames() - compared_ < between) {
            return;
        }
        compared_ = pacedFrames();
        asksKind_ = !asksKind_;
        RayEnd end;
        const bool isAnswered = asksKind_ ? castRay(from, point, RayKind::Solid, ignored, end)
                                          : castRay(from, point, RayKind::Shots, ignored, end, RayPast::Glass);
        Asked &asked = asksKind_ ? kind_ : glass_;
        asked.rays++;
        asked.missed += isAnswered && !end.hit ? 1 : 0;
    }

    static void finish() {
        constexpr int32_t mostLines = 40;
        constexpr uint32_t between = 30; /* a second, for who only taps */
        int32_t all = 0;
        for (const int32_t each : ends_) {
            all += each;
        }
        if (all == 0 || (lines_ > 0 && pacedFrames() - written_ < between)) {
            return;
        }
        written_ = pacedFrames();
        if (lines_++ < mostLines) {
            write(all);
        }
        clear();
    }

    /* Before the first line. */
    static void forget() {
        lines_ = 0;
        clear();
    }

    static void clear() {
        for (int32_t &each : ends_) {
            each = 0;
        }
        distance_ = gap_ = 0.0F;
        kind_ = glass_ = {};
    }

  private:
    static void write(int32_t all) {
        const int32_t blocked = all - ends_[NoAnswer] - ends_[Free] - ends_[ThroughGlass];
        const float each = blocked > 0 ? 1.0F / static_cast<float>(blocked) : 0.0F;
        char text[240]; /* the log has room for 255 */
        TextWriter(text)
            .append("aimbot: looked ", all, " times: ", ends_[Free], " free, ", ends_[ThroughGlass])
            .append(" through a vehicle, ", ends_[NoAnswer], " no answer; in the way: ", ends_[World], " world, ")
            .append(ends_[Object], " object, ", ends_[Vehicle], " vehicle, ", ends_[Other], " other, ")
            .append(static_cast<int32_t>(gap_ * each), " m short of ", static_cast<int32_t>(distance_ * each), " m");
        log(text);
        if (kind_.rays + glass_.rays > 0) {
            TextWriter(text)
                .append("aimbot: of what was in the way, the old kind of ray missed ", kind_.missed, " of ", kind_.rays)
                .append(", and the one through glass ", glass_.missed, " of ", glass_.rays);
            log(text);
        }
    }

    static inline int32_t lines_;
    static inline uint32_t written_;
    static inline int32_t ends_[Ends];
    static inline float distance_; /* sums, of those with something in the way */
    static inline float gap_;
    static inline Asked kind_;
    static inline Asked glass_;
    static inline uint32_t compared_;
    static inline bool asksKind_;
};

/* Whether what a ray met is at the spot itself. What somebody holds in front of them is an object of its own. */
bool isAtSpot(const RayEnd &end, const Vec3 &point, const Target &target, Spot spot) {
    constexpr float insideOfWall = 0.25F; /* metres */
    constexpr float held = 0.6F;
    const bool isRide = target.ride && end.entity == Entity(target.ride);
    const float most = isRide ? depthOf(spot) : (end.entity.kind() == EntityKind::Object ? held : insideOfWall);
    return point.distance(end.position) < most;
}

/* Only the glass of vehicles does not count. A ray that goes through glass also goes through parts of buildings, so it
 * is only asked about the vehicle, and an ordinary one about everything else. */
bool canSee(const Vec3 &from, const Vec3 &point, const Target &target, Spot spot) {
    if (!targetRules.onlySeen) {
        return true;
    }
    const float distance = point.distance(from);
    const Player player = Player::current();
    const Vehicle own = player.vehicle();
    const Entity self = own ? Entity(own) : Entity(player); /* the camera is outside of the player's vehicle */
    const Entity ignored = target.ride && !own ? Entity(target.ride) : self;
    RayEnd end;
    if (!castRay(from, point, RayKind::Shots, ignored, end)) {
        SightLog::add(SightLog::NoAnswer, distance);
        return false;
    }
    bool isPastVehicle = target.ride && !own;
    if (end.hit && !isAtSpot(end, point, target, spot)) {
        const EntityKind kind = end.entity.kind();
        if (kind != EntityKind::Vehicle) {
            SightLog::add(kind == EntityKind::None ? SightLog::World : (kind == EntityKind::Object ? SightLog::Object : SightLog::Other),
                          distance, point.distance(end.position));
            SightLog::compare(from, point, ignored);
            return false;
        }
        isPastVehicle = true;
        RayEnd beyond;
        if (!castRay(end.position, point, RayKind::Shots, end.entity, beyond) ||
            (beyond.hit && !isAtSpot(beyond, point, target, spot))) {
            SightLog::add(SightLog::Vehicle, distance, point.distance(end.position));
            return false;
        }
    }
    if (!isPastVehicle) {
        SightLog::add(SightLog::Free, distance);
        return true;
    }
    if (!castRay(from, point, RayKind::Shots, self, end, RayPast::Glass)) {
        SightLog::add(SightLog::NoAnswer, distance);
        return false;
    }
    const bool isFree = !end.hit || isAtSpot(end, point, target, spot);
    SightLog::add(isFree ? SightLog::ThroughGlass : SightLog::Vehicle, distance, point.distance(end.position));
    return isFree;
}

bool facesPlayer(const Person &person) {
    constexpr float leastCosine = 0.85F;
    const Vec3 way = objectPosition(Player::current().object()) - objectPosition(person.object());
    return way.normalized().dot(person.forward()) > leastCosine;
}

/* The gun is beside the camera, so something may be in its way that the camera looks past. */
bool canGunReach(const Vec3 &point, const Target &target, Spot spot) {
    constexpr Vec3 toShoulder = {.z = 0.5F};
    const Player player = Player::current();
    return player.vehicle() || canSee(objectPosition(player.object()) + toShoulder, point, target, spot);
}

enum class Shot : uint8_t { FromTheGun, NearTheTarget };

constexpr float freshSeconds = 0.3F; /* a spot that was seen in this time still counts */

/* The one closest to the crosshair, of all or of those that were seen just now. False when there is none. */
bool findNearest(Target &target, const Gaze &gaze, bool onlySeen, Spot &nearest, float &angle) {
    bool isFound = false;
    const Spots spots = spotsOf(target);
    for (int32_t i = spots.first; i < spots.end; i++) {
        Vec3 point;
        if (!isUsable(target, spotAt(i)) || (onlySeen && target.seen[i] >= freshSeconds) || !target.find(spotAt(i), point)) {
            continue;
        }
        const float itsAngle = gaze.onScreen(gaze.turnTo(point)).size();
        if (!isFound || itsAngle < angle) {
            isFound = true;
            nearest = spotAt(i);
            angle = itsAngle;
        }
    }
    return isFound;
}

/* What does not swing. */
constexpr bool isUpperBody(Spot spot) {
    return spot == Spot::Head || spot == Spot::Body || spot == Spot::Pelvis;
}

/* Another one has to be clearly nearer, so that it does not go back and forth between two. Of somebody who runs only the
 * upper body counts, and it stays with the same part. */
void chooseWanted(Target &target, const Gaze &gaze) {
    constexpr float clearly = 0.6F;
    constexpr float atLeast = 0.5F * degree;
    Spot wanted = static_cast<AimPart>(targetRules.part) == AimPart::Head ? Spot::Head : Spot::Body;
    if (target.aimsAtRide) {
        wanted = target.hasSpot ? target.wanted : Spot::Engine;
    }
    if (target.aimsAtRide || static_cast<AimPart>(targetRules.part) == AimPart::Nearest) {
        const bool isHeld = !target.aimsAtRide && target.isRunning();
        float angle = 0.0F;
        Spot nearest = wanted;
        if (isHeld && target.hasSpot && isUpperBody(target.wanted)) {
            wanted = target.wanted;
        } else if (!isHeld && findNearest(target, gaze, false, nearest, angle)) {
            Vec3 now;
            const bool canStay = target.hasSpot && isUsable(target, target.wanted) && target.find(target.wanted, now);
            const float angleNow = canStay ? gaze.onScreen(gaze.turnTo(now)).size() : 0.0F;
            wanted = canStay && angle > angleNow * clearly - atLeast ? target.wanted : nearest;
        }
    }
    if (!target.hasSpot || wanted != target.wanted) {
        target.wanted = wanted;
        target.freeFor = 0.0F;
    }
    if (!target.hasSpot) {
        target.hasSpot = true;
        target.spot = wanted;
        target.aimFrom(gaze); /* a silent shot does not wait for the next frame */
    }
}

/* --- The vehicle that somebody sits in ------------------------------------------------------- */

/* Asks the game whether a spot of the vehicle is broken. A tyre counts from the first hole on. */
void inspect(Target &target, Spot spot) {
    constexpr float dead = 0.05F; /* of 1 for a whole one */
    constexpr bool completely = true;
    if (static_cast<int32_t>(spot) < personSpots || !isWhole(target, spot)) {
        return;
    }
    bool isBroken = false;
    if (isWheel(spot)) {
        const auto wheel = static_cast<int32_t>(spot) - static_cast<int32_t>(Spot::FrontLeftWheel);
        isBroken = menu::natives::vehicleTyreBurst.call<bool>(target.ride, wheel, !completely);
    } else {
        const auto &health = spot == Spot::Engine ? menu::natives::vehicleEngineHealth : menu::natives::vehicleTankHealth;
        isBroken = health.isKnown() && health.call<float>(target.ride) <= dead;
    }
    if (isBroken) {
        target.broken |= bitOf(spot);
        target.seen[static_cast<int32_t>(spot)] = Target::never;
    }
}

void learnTyres(Target &target) {
    if (target.knowsTyres) {
        return;
    }
    target.knowsTyres = true;
    if (menu::natives::vehicleTyresCanBurst.isKnown() && !menu::natives::vehicleTyresCanBurst.call<bool>(target.ride)) {
        for (int32_t i = personSpots; i < spotCount; i++) {
            target.broken |= isWheel(spotAt(i)) ? bitOf(spotAt(i)) : 0; /* bulletproof ones are of no use */
        }
    }
}

bool isAnySeen(const Target &target, const Spots &spots, float within) {
    for (int32_t i = spots.first; i < spots.end; i++) {
        if (target.seen[i] < within) {
            return true;
        }
    }
    return false;
}

/* Nothing is left to shoot at, or the engine is dead. */
bool isRideBroken(Target &target) {
    if (!isWhole(target, Spot::Engine)) {
        return true;
    }
    for (int32_t i = spotsOfRide.first; i < spotsOfRide.end; i++) {
        Vec3 point;
        if (isChosenPart(spotAt(i)) && isWhole(target, spotAt(i)) && target.find(spotAt(i), point)) {
            return false;
        }
    }
    return true;
}

/* Hardly moving for a moment. `seconds` since the last call are many for somebody new, so that counts at once. */
bool isRideStanding(Target &target, float seconds) {
    constexpr float slow = 1.5F; /* metres per second */
    constexpr float driving = 4.0F;
    constexpr float longEnough = 1.0F; /* seconds */
    const float speed = target.ride.speed();
    if (speed > driving) {
        target.stoodFor = 0.0F;
    } else if (speed < slow) {
        target.stoodFor += seconds;
    }
    return target.stoodFor >= longEnough;
}

void aimAtRide(Target &target, bool on) {
    if (target.aimsAtRide != on) {
        target.aimsAtRide = on;
        target.sinceTurn = 0.0F;
        target.hasSpot = false; /* choose again */
        target.freeFor = 0.0F;
    }
}

/* The vehicle or the person. Returns whether the vehicle should be looked at now and then while the person is aimed at,
 * as it only went out of sight. */
bool chooseObject(Target &target, float seconds) {
    constexpr float gone = 0.35F;      /* seconds without any part of it in sight; soon enough to keep the lock */
    constexpr float longEnough = 1.0F; /* before it changes for what can be seen */
    target.isOver = false;
    if (!target.ride || target.isRideFriendly || rideAim() == RideAim::Person) {
        aimAtRide(target, false);
        target.isOver = target.ride && target.isRideFriendly && rideAim() == RideAim::OnlyVehicle;
        return false;
    }
    learnTyres(target);
    inspect(target, Spot::Engine);
    if (target.aimsAtRide) {
        inspect(target, target.spot);
        if (target.wanted != target.spot) {
            inspect(target, target.wanted);
        }
    }
    const bool isBroken = isRideBroken(target);
    if (rideAim() == RideAim::OnlyVehicle) {
        aimAtRide(target, true);
        target.isOver = isBroken;
        return false;
    }
    if (isRideStanding(target, seconds) || isBroken) {
        aimAtRide(target, false);
        return false;
    }
    if (target.sinceTurn < longEnough) {
        return !target.aimsAtRide;
    }
    if (!target.aimsAtRide) {
        aimAtRide(target, target.sinceTurn >= Target::never || isAnySeen(target, spotsOfRide, freshSeconds));
    } else if (!isAnySeen(target, spotsOfRide, gone)) {
        aimAtRide(target, false);
    }
    return !target.aimsAtRide;
}

/* --- Looking --------------------------------------------------------------------------------- */

/* Whether nothing is in the way of one spot. */
bool look(Target &target, Spot spot, const Gaze &gaze, Shot shot) {
    const auto index = static_cast<int32_t>(spot);
    const float since = target.looked[index];
    target.looked[index] = 0.0F;
    Vec3 point;
    if (!target.find(spot, point)) {
        point = target.point; /* those without bones have only one spot */
    }
    const bool isFree = canSee(gaze.place(), point, target, spot) &&
                        (shot == Shot::NearTheTarget || canGunReach(point, target, spot));
    if (isFree) {
        target.seen[index] = 0.0F;
        const Spots aimed = spotsOf(target);
        target.unseen = index >= aimed.first && index < aimed.end ? 0.0F : target.unseen;
    }
    if (spot == target.wanted) {
        target.freeFor = isFree ? target.freeFor + (since < freshSeconds ? since : 0.0F) : 0.0F;
    }
    return isFree;
}

/* The one that nobody looked at for the longest, and the nearest to the crosshair of those that are new, so that each
 * gets its turn. */
bool findUnlooked(Target &target, const Gaze &gaze, const Spots &spots, Spot &other) {
    constexpr float round = 0.5F; /* seconds until one gets its turn again */
    constexpr float same = 0.01F;
    bool isFound = false;
    float nearest = 0.0F;
    float longest = 0.0F;
    for (int32_t i = spots.first; i < spots.end; i++) {
        Vec3 point;
        if (spotAt(i) == target.wanted || target.looked[i] < round || !isUsable(target, spotAt(i)) ||
            !target.find(spotAt(i), point)) {
            continue;
        }
        const float angle = gaze.onScreen(gaze.turnTo(point)).size();
        const float waited = target.looked[i] < Target::never ? target.looked[i] : Target::never;
        if (!isFound || waited > longest + same || (waited > longest - same && angle < nearest)) {
            isFound = true;
            nearest = angle;
            longest = waited;
            other = spotAt(i);
        }
    }
    return isFound;
}

/* The spot besides the wanted one to look at next: the one that is aimed at, or while nothing can be seen the
 * next one that nobody looked at for a while. */
bool findOther(Target &target, const Gaze &gaze, Spot &other) {
    if (target.spot != target.wanted && target.looked[static_cast<int32_t>(target.spot)] >= checkSeconds) {
        other = target.spot;
        return true;
    }
    if (target.unseen < checkSeconds * 2.0F) {
        return false; /* one is enough */
    }
    return findUnlooked(target, gaze, spotsOf(target), other);
}

/* Leaves a covered spot for the nearest that can be seen, and goes back once the wanted one is free for a moment. */
void chooseSpot(Target &target, const Gaze &gaze) {
    constexpr float backAfter = 0.25F; /* seconds */
    const Spot before = target.spot;
    if (target.spot != target.wanted && target.freeFor >= backAfter) {
        target.spot = target.wanted;
    } else if (target.seen[static_cast<int32_t>(target.spot)] >= freshSeconds) {
        float angle = 0.0F;
        Spot nearest = target.spot;
        if (findNearest(target, gaze, true, nearest, angle)) {
            target.spot = nearest;
        }
    }
    if (target.spot != before) {
        target.aimFrom(gaze);
    }
}

/* One look, which costs one or two rays, and twice as many for who sits in a vehicle. */
void check(Target &target, const Gaze &gaze) {
    const bool looksForRide = chooseObject(target, target.unchecked);
    target.unchecked = 0.0F;
    if (target.isOver) {
        return;
    }
    chooseWanted(target, gaze);
    Spot spot = target.wanted;
    const bool isOther = target.triesOthers && (findOther(target, gaze, spot) ||
                                                (looksForRide && findUnlooked(target, gaze, spotsOfRide, spot)));
    target.triesOthers = !isOther;
    if (isOther) {
        inspect(target, spot);
    }
    look(target, isOther && isUsable(target, spot) ? spot : target.wanted, gaze, Shot::FromTheGun);
    chooseSpot(target, gaze);
}

/* All spots at once, until one can be seen or there are no more rays. */
void checkForShot(Target &target, const Gaze &gaze, int32_t &rays) {
    chooseObject(target, target.unchecked);
    target.unchecked = 0.0F;
    while (!target.isOver) {
        const Spots spots = spotsOf(target);
        chooseWanted(target, gaze);
        inspect(target, target.wanted);
        bool isFree = false;
        if (isUsable(target, target.wanted)) {
            rays--;
            isFree = look(target, target.wanted, gaze, Shot::NearTheTarget);
        }
        for (int32_t i = spots.first; i < spots.end && rays > 0 && !isFree; i++) {
            Vec3 point;
            if (spotAt(i) == target.wanted || !isUsable(target, spotAt(i)) || !target.find(spotAt(i), point)) {
                continue;
            }
            inspect(target, spotAt(i));
            if (isUsable(target, spotAt(i))) {
                rays--;
                isFree = look(target, spotAt(i), gaze, Shot::NearTheTarget);
            }
        }
        chooseSpot(target, gaze);
        if (isFree || rays <= 0 || !target.aimsAtRide || rideAim() != RideAim::VehicleFirst) {
            return;
        }
        aimAtRide(target, false); /* nothing of the vehicle can be seen, but maybe the person */
    }
}

/* Asks once for each group in a search, as the answer is long to find. */
class Friends {
  public:
    bool has(const Person &person) {
        const PersonGroup group = groupOf(person);
        for (const Known &known : known_) {
            if (known.group == group) {
                return known.isFriend;
            }
        }
        const bool isOne = isFriend(person);
        known_.add({.group = group, .isFriend = isOne});
        return isOne;
    }

  private:
    struct Known {
        PersonGroup group;
        bool isFriend;
    };
    FixedList<Known, 8> known_;
};

/* The game's objects closest to the crosshair, the closest first. They cost no handles. */
class Crowd {
  public:
    struct One {
        uintptr_t object;
        float angle;
    };

    static List<const One> find(const Gaze &gaze, float widest) {
        gaze_ = gaze;
        widest_ = widest;
        found_.clear();
        eachObjectNear(EntityKind::Person, static_cast<float>(targetRules.reach), consider);
        return found_;
    }

  private:
    static void consider(uintptr_t object) {
        constexpr float halfHeight = 1.0F; /* metres; the head may be on the crosshair, not the middle */
        const Vec3 place = objectPosition(object);
        const float angle = gaze_.turnTo(place).size();
        if (angle > widest_ + (halfHeight / (place.distance(gaze_.place()) + halfHeight))) {
            return;
        }
        int32_t index = found_.size();
        while (index > 0 && found_[index - 1].angle > angle) {
            index--;
        }
        if (found_.isFull() && index < found_.size()) {
            found_.remove(found_.size() - 1);
        }
        found_.insert(index, {.object = object, .angle = angle});
    }

    static inline Gaze gaze_;
    static inline float widest_ = 0.0F;
    static inline FixedList<One, 32> found_;
};

} // namespace

bool canShootAt(const Person &person, const Vec3 &point) {
    const bool isNear = Player::current().distanceTo(point) <= static_cast<float>(targetRules.reach);
    if (!isNear || !isWanted(person) || isFriend(person)) {
        return false;
    }
    Target target = Target::of(person);
    target.sitIn(person.vehicle());
    return canSee(cameraPosition(), point, target, Spot::Body) && canGunReach(point, target, Spot::Body);
}

void logSight() {
    SightLog::finish();
}

void forgetSight() {
    SightLog::forget();
}

TargetRules targetRules;
const char *const aimPartNames[] = {"Head", "Body", "Nearest part", nullptr};
const char *const rideAimNames[] = {"The person", "The vehicle first", "Only the vehicle", nullptr};
const char *const ridePartNames[] = {"Automatic", "Tyres", "Engine", "Fuel tank", nullptr};

float withinHalfTurn(float angle) {
    const float turned = withinTurn(angle);
    return turned > pi ? turned - fullTurn : turned;
}

Gaze Gaze::now() {
    const Vec3 way = cameraForward();
    Gaze gaze;
    gaze.place_ = cameraPosition();
    gaze.arm_ = gaze.place_ - objectPosition(Player::current().object());
    gaze.heading_ = headingOf(way.x, way.y);
    gaze.pitch_ = headingOf(-way.z, way.horizontalLength());
    gaze.flatness_ = way.horizontalLength();
    return gaze;
}

Turn Gaze::turnTo(const Vec3 &point) const {
    const Vec3 way = point - place_;
    return {
        .left = withinHalfTurn(headingOf(way.x, way.y) - heading_),
        .up = headingOf(-way.z, way.horizontalLength()) - pitch_,
    };
}

Turn Gaze::aroundPlayer(const Turn &turn, const Vec3 &point) const {
    constexpr float most = 0.6F; /* for somebody right in front of the player */
    const Vec3 way = (point - place_).horizontal();
    const float part = clamp(-way.dot(arm_.horizontal()) / (way.lengthSquared() + 1.0F), -most, most);
    return {.left = turn.left / (1.0F - part), .up = turn.up};
}

Target Target::of(const Person &person) {
    Target target = {.person = person};
    for (int32_t i = 0; i < spotCount; i++) {
        target.looked[i] = target.seen[i] = never;
    }
    return target;
}

/* With the real bones, so it also fits people who sit or crouch. */
bool Target::find(Spot place, Vec3 &out) {
    constexpr uint32_t names[] = {textKeyOf("SKEL_Head"),       textKeyOf("SKEL_Neck_1"),     textKeyOf("SKEL_Pelvis"),
                                  textKeyOf("SKEL_L_UpperArm"), textKeyOf("SKEL_R_UpperArm"), textKeyOf("SKEL_L_Calf"),
                                  textKeyOf("SKEL_R_Calf"),     textKeyOf("wheel_lf"),        textKeyOf("wheel_rf"),
                                  textKeyOf("wheel_lm1"),       textKeyOf("wheel_rm1"),       textKeyOf("wheel_lr"),
                                  textKeyOf("wheel_rr"),        textKeyOf("engine"),          textKeyOf("petroltank")};
    static_assert(count(names) == spotCount, "one bone for each spot, and the neck for the body");
    constexpr Vec3 toMiddleOfHead = {.z = 0.08F}; /* metres; the bone is where the head turns */
    constexpr Vec3 toTyre = {.z = -0.25F};        /* the bone is in the middle of the wheel */
    const Entity whose = static_cast<int32_t>(place) < personSpots ? Entity(person) : Entity(ride);
    if (!natives::entityBone.isKnown() || !menu::natives::entityBonePosition.isKnown()) {
        return false;
    }
    const auto findBoneOf = [&](Spot spot, Vec3 &bone) {
        int16_t &number = bones[static_cast<int32_t>(spot)];
        constexpr int16_t none = 1;
        constexpr int16_t first = 2;
        if (number == 0) {
            const auto found = natives::entityBone.call<int32_t>(whose, names[static_cast<int32_t>(spot)]);
            number = static_cast<int16_t>(found < 0 ? none : found + first);
        }
        if (number == none) {
            return false;
        }
        bone = placeOfBone(whose, number - first);
        return true;
    };
    if (place == Spot::Body) {
        Vec3 neck;
        Vec3 pelvis;
        if (!findBoneOf(Spot::Body, neck) || !findBoneOf(Spot::Pelvis, pelvis)) {
            return false;
        }
        out = (neck + pelvis) * 0.5F;
        return true;
    }
    if (!findBoneOf(place, out)) {
        const uintptr_t vehicle = place == Spot::Engine ? ride.object() : 0;
        out = vehicle ? objectPosition(vehicle) : out; /* some boats and aircraft may have none: then their middle */
        return vehicle != 0;
    }
    if (isWheel(place)) {
        out += toTyre;
    }
    if (place == Spot::Head) {
        out += toMiddleOfHead;
    }
    return true;
}

/* The menu runs before everybody moves, and the picture is drawn after that. So where they will be is one step further,
 * less what the camera moves itself. Two steps together, as no two of a run are the same. */
void Target::move(const Vec3 &cameraStep, float seconds) {
    const float farthest = ride ? 3.0F : 0.7F; /* metres; more is no way to move */
    constexpr float leastSeconds = 0.001F;
    constexpr float newer = 0.3F;
    const uintptr_t object = ride ? ride.object() : person.object();
    const Vec3 now = object ? objectPosition(object) : Vec3{};
    const Vec3 own = now - place;
    const bool isStep = object != 0 && hasPlace && own.length() < farthest;
    lead = isStep ? ((hasStep ? (own + step) * 0.5F : own) - cameraStep) : Vec3{};
    if (isStep && seconds > leastSeconds) {
        pace += ((own.horizontal().length() / seconds) - pace) * newer;
    }
    step = own;
    place = now;
    hasStep = isStep;
    hasPlace = object != 0;
}

bool Target::isRunning() const {
    constexpr float walking = 2.5F; /* metres per second, the fastest */
    return !ride && pace > walking;
}

void Target::sitIn(const Vehicle &vehicle) {
    if (vehicle == ride) {
        return;
    }
    ride = vehicle;
    broken = 0;
    knowsTyres = hasPlace = hasStep = false;
    stoodFor = pace = 0.0F;
    lead = {};
    for (int32_t i = personSpots; i < spotCount; i++) {
        looked[i] = seen[i] = never;
        bones[i] = 0;
    }
}

void Target::aimFrom(const Gaze &gaze) {
    constexpr Vec3 toUsualHead = {.z = 0.62F};
    const bool wantsHead = static_cast<AimPart>(targetRules.part) == AimPart::Head;
    const Spot place = hasSpot ? spot : (wantsHead ? Spot::Head : Spot::Body);
    if (!find(place, point)) {
        const Vec3 middle = objectPosition(person.object());
        point = place == Spot::Head && !person.isAnimal() ? middle + toUsualHead : middle;
    }
    const Turn now = gaze.turnTo(point);
    turn = gaze.turnTo(point + lead);
    motion = {.left = withinHalfTurn(turn.left - now.left), .up = turn.up - now.up};
    angle = gaze.onScreen(turn).size();
    distance = point.distance(gaze.place());
}

float Target::rank() const {
    constexpr float dangerousSeconds = 4.0F;
    constexpr float dangerousPart = 0.5F;
    constexpr float forEachMetre = 0.02F * degree;
    const bool isDangerous = isEnemy || quiet < dangerousSeconds;
    return (angle * (isDangerous ? dangerousPart : 1.0F)) + (distance * forEachMetre);
}

void TargetList::clear() {
    targets_.clear();
    untilSearch_ = 0.0F;
    followed_ = {};
    hasGaze_ = false;
}

void TargetList::update(const Gaze &gaze, float widest, float seconds) {
    constexpr int32_t mostRays = 4;
    constexpr int32_t raysEach = 2; /* from the camera and from the gun */
    move(gaze, seconds);
    untilSearch_ -= seconds;
    if (untilSearch_ <= 0.0F) {
        untilSearch_ = searchSeconds;
        search(gaze, widest);
    }
    for (int32_t rays = 0; Target *target = nextToCheck();) {
        rays += target->ride ? raysEach * 2 : raysEach; /* also through the glass */
        if (rays > mostRays) {
            break; /* they wait the longest in the next frame */
        }
        check(*target, gaze);
    }
}

Vec3 TargetList::cameraStep(const Gaze &gaze) {
    Vec3 step;
    if (hasGaze_) {
        const float turned = gaze.heading() - before_.heading();
        const float sine = sin(turned);
        const float cosine = cos(turned);
        const Vec3 &arm = before_.arm();
        const Vec3 around = {.x = (arm.x * cosine) - (arm.y * sine) - arm.x, .y = (arm.x * sine) + (arm.y * cosine) - arm.y};
        step = gaze.place() - before_.place() - around;
    }
    before_ = gaze;
    hasGaze_ = true;
    return step;
}

void TargetList::move(const Gaze &gaze, float seconds) {
    const Vec3 ofCamera = cameraStep(gaze);
    for (int32_t i = targets_.size() - 1; i >= 0; i--) {
        Target &target = targets_[i];
        if (!target.person.isAlive()) {
            targets_.remove(i);
            continue;
        }
        target.move(ofCamera, seconds);
        target.aimFrom(gaze);
        target.unchecked += seconds;
        target.sinceTurn += target.sinceTurn < Target::never ? seconds : 0.0F;
        target.unseen += seconds;
        for (int32_t spot = 0; spot < spotCount; spot++) {
            target.looked[spot] += seconds;
            target.seen[spot] += seconds;
        }
        target.quiet += seconds;
        const bool shoots = (menu::natives::pedShooting.call<uint32_t>(target.person) & 1U) != 0;
        if (shoots && facesPlayer(target.person)) {
            target.quiet = 0.0F;
        }
    }
}

/* Those who were in the list before keep what is known about them. */
void TargetList::search(const Gaze &gaze, float widest) {
    static FixedList<Target, most> before; /* too large for the stack of a script */
    before = targets_;
    targets_.clear();
    static FixedList<Vehicle, 8> friendly; /* vehicles that must not be hit */
    friendly.clear();
    const bool minds = rideAim() != RideAim::Person;
    if (minds) {
        const Player self = Player::current();
        friendly.add(self.vehicle());
        friendly.add(self.lastVehicle());
    }
    Friends friends;
    const auto add = [&](const Person &person) {
        if (targets_.isFull() && !minds) {
            return;
        }
        if (friends.has(person)) {
            if (minds) {
                friendly.add(person.vehicle());
            }
            return;
        }
        if (targets_.isFull() || !isWanted(person)) {
            return;
        }
        Target target = Target::of(person);
        for (const Target &known : before) {
            if (known.person == person) {
                target = known;
            }
        }
        target.isEnemy = isEnemy(person);
        target.sitIn(person.vehicle());
        target.aimFrom(gaze);
        targets_.add(target);
    };
    const uintptr_t followed = followed_.object();
    const Vec3 player = objectPosition(Player::current().object());
    if (followed && objectPosition(followed).distance(player) <= static_cast<float>(targetRules.reach)) {
        add(followed_);
    }
    for (const Crowd::One &one : Crowd::find(gaze, widest)) {
        const Person person = Entity::of(one.object).asPerson();
        if (person && person != followed_) {
            add(person);
        }
    }
    for (Target &target : targets_) {
        target.isRideFriendly = target.ride && friendly.has(target.ride);
    }
}

/* First whom the player follows, then the best of those that nobody looked for yet, then who waits the longest. */
Target *TargetList::nextToCheck() {
    Target *next = nullptr;
    for (Target &target : targets_) {
        const bool isFollowed = target.person == followed_;
        const bool isHurried = isFollowed && target.unseen >= checkSeconds * 2.0F; /* went behind something */
        if (isHurried ? target.unchecked <= 0.0F : target.unchecked < checkSeconds) {
            continue;
        }
        if (isFollowed) {
            return &target;
        }
        const bool isNew = target.unchecked >= Target::never;
        const bool isNextNew = next && next->unchecked >= Target::never;
        if (!next || (isNew && !isNextNew) || (isNew && target.rank() < next->rank()) ||
            (!isNew && !isNextNew && target.unchecked > next->unchecked)) {
            next = &target;
        }
    }
    return next;
}

Target *TargetList::findNow(const Gaze &gaze, float widest) {
    int32_t rays = 10;
    clear();
    search(gaze, widest);
    while (rays > 0) {
        Target *const next = nextToCheck();
        if (!next) {
            break;
        }
        checkForShot(*next, gaze, rays);
        if (Target *target = best(widest)) {
            return target;
        }
    }
    return nullptr;
}

Target *TargetList::followed() {
    for (Target &target : targets_) {
        if (target.person == followed_) {
            return &target;
        }
    }
    return nullptr;
}

Target *TargetList::best(float widest) {
    constexpr float followedPart = 0.6F;
    Target *best = nullptr;
    float bestRank = 0.0F;
    for (Target &target : targets_) {
        if (!target.isVisible() || target.angle > widest + target.halfWidth()) {
            continue;
        }
        const float rank = target.rank() * (target.person == followed_ ? followedPart : 1.0F);
        if (!best || rank < bestRank) {
            best = &target;
            bestRank = rank;
        }
    }
    return best;
}

Target *TargetList::nextTo(const Turn &from, const Turn &direction, const Gaze &gaze) {
    constexpr float leastWay = 0.5F * degree;
    constexpr float steepest = 1.5F; /* how far to the side of the direction, for each step along it */
    const Turn start = gaze.onScreen(from);
    Target *next = nullptr;
    float shortest = 0.0F;
    for (Target &target : targets_) {
        const Turn end = gaze.onScreen(target.turn);
        const Turn way = {.left = withinHalfTurn(end.left - start.left), .up = end.up - start.up};
        const float along = (way.left * direction.left) + (way.up * direction.up);
        const float aside = __builtin_fabsf((way.left * direction.up) - (way.up * direction.left));
        const float length = along + aside;
        if (target.person != followed_ && target.isVisible() && along > leastWay && aside < along * steepest &&
            (!next || length < shortest)) {
            next = &target;
            shortest = length;
        }
    }
    return next;
}
