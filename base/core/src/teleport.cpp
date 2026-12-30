#include "core/teleport.hpp"

#include "core/free_spot.hpp"
#include "core/street_search.hpp"
#include "core/towed.hpp"
#include "core/vehicle_spot.hpp"

#include "ol/camera.hpp"
#include "ol/game.hpp"
#include "ol/log.hpp"
#include "ol/text.hpp"
#include "ol/motion.hpp"
#include "ol/player.hpp"
#include "ol/ray.hpp"
#include "ol/vehicle.hpp"
#include "ol/vehicle_list.hpp"

namespace ol {

namespace {

constexpr float sky = 1000.0F;       /* above everything, to look for the ground */
constexpr float highAbove = 100.0F;  /* no ground to wait for */
constexpr float aboveGround = 1.0F;  /* the middle of a person */
constexpr float floorReach = 3.0F;   /* how far below the position a floor may be */
constexpr uint32_t firstLook = 15;   /* frames, so that results from before do not count */
constexpr uint32_t mostFrames = 180; /* for the world to load */
constexpr float lowFloorReach = 9.0F;     /* for a position on something high, such as a statue */
constexpr uint32_t mostFloorFrames = 90;  /* a floor that is there is loaded long before */
constexpr uint32_t loadFrames = 15; /* after the middle is there, for the streets around it */
constexpr int32_t mostSearches = 3;
constexpr uint32_t mostRoomFrames = 240; /* for the inside of a building, which comes after its floor */
constexpr uint32_t settleFrames = 10;    /* for the walls and furniture, once it says that it is there */

/* Objects come after the ground, so it looks for some time after the arrival whether one is where the player stands. */
constexpr uint32_t watchFrames = 150;
constexpr uint32_t watchEvery = 15;

/* The world loads around the player, so they are held near the ground. The given height may be a guess, so these are
 * tried, in metres above it. The first is not zero, to be over the ground rather than in it. */
constexpr float higher[] = {30.0F, 90.0F, 180.0F, 330.0F};
constexpr uint32_t framesPerHeight = 150;
constexpr uint32_t heights = sizeof higher / sizeof higher[0];

/* Holds the player still at the target while the game loads the world around them, and then lets go. The natives that
 * load a scene are not used: called from the controller hook, a far place made the game stand still (firmware 14.42). */
class Teleport {
  public:
    bool start(const Vec3 &target, Arrival arrival, Floor floor) {
        const Player player = Player::current();
        const Vehicle vehicle = player.vehicle();
        if (isRunning_ || !player.handle()) {
            return false;
        }
        moved_ = vehicle.handle() ? Entity(vehicle) : Entity(player);
        origin_ = moved_.position();
        float height = 0.0F;
        isFromFloor_ = surfaceBelow(origin_, height) && height > origin_.z - floorReach;
        target_ = target;
        isSmall_ = arrival == Arrival::NearView;
        isArt_ = arrival == Arrival::ArtView;
        artHeight_ = target.z;
        target_.z += isArt_ ? aboveGround : 0.0F;
        isOutside_ = arrival == Arrival::Outside;
        arrival_ = isSmall_ ? Arrival::View : isArt_ ? Arrival::ViewOnFloor : isOutside_ ? Arrival::OnFloor : arrival;
        floor_ = floor;
        isUnderRoof_ = false;
        started_ = pacedFrames();
        isRunning_ = true;
        isBeside_ = false;
        height_ = 0;
        search_ = Search::None;
        searches_ = 0;
        room_ = 0;
        isClearing_ = false;
        isWatching_ = false;
        isParking_ = false;
        isParked_ = false;
        wasParkingTried_ = false;
        parked_ = {};
        guarded_ = {};
        report(arrival_ == Arrival::Beside    ? "to the street beside"
               : arrival_ == Arrival::View    ? "to a view"
               : arrival_ == Arrival::ViewOnFloor ? "to a view on a floor"
               : arrival_ == Arrival::Inside  ? "to a floor under the roof"
               : arrival_ == Arrival::OnFloor ? "to a floor"
               : arrival_ == Arrival::Ground  ? "to the ground"
                                              : "to a point");
        const Vec3 way = moved_.forward().horizontal().normalized();
        way_ = way.lengthSquared() > 0.0F ? way : Vec3{.y = 1.0F};
        towed_.start(vehicle);
        isLettingGo_ = towed_.isLettingGo();
        if (!isLettingGo_) {
            begin();
        }
        return true;
    }

    bool startBack() { return hasLast_ && start(last_, wasOnFloor_ ? Arrival::OnFloor : Arrival::Exact, Floor::Street); }

    void update() {
        const uint32_t waited = pacedFrames() - started_;
        if (!isRunning_) {
            towed_.update();
            guard();
            watch();
            return;
        }
        if (isLettingGo_) {
            waitForTrailer(waited);
            return;
        }
        stopFall();
        if (waited < firstLook) {
            return;
        }
        if (isParking_) {
            park();
        } else if (isClearing_) {
            standClear();
        } else if (room_ != 0) {
            waitForRoom();
        } else if (search_ == Search::Loading || search_ == Search::Looking) {
            lookForStreet();
        } else if (arrival_ == Arrival::OnFloor || arrival_ == Arrival::ViewOnFloor) {
            waitForFloor(waited);
        } else {
            waitForGround(waited);
        }
    }

    void cancelForLoad() {
        if (isRunning_ && moved_) {
            moved_.setFrozen(false);
            towed_.release();
        }
        reset();
    }

    void reset() {
        hasLast_ = false;
        moved_ = {};
        isRunning_ = false;
        isWatching_ = false;
        guarded_ = {};
        towed_.forget();
    }

    void stop() {
        if (isRunning_) {
            goHome();
        }
        reset();
    }

    [[nodiscard]] bool isRunning() const { return isRunning_; }

  private:
    void begin() {
        isLettingGo_ = false;
        started_ = pacedFrames();
        letGoOfGround();
        moved_.setFrozen(true);
        holdAt(needsGround() ? above(0) : target_);
    }

    /* A frozen vehicle may never let go of its trailer. */
    void waitForTrailer(uint32_t waited) {
        constexpr uint32_t longest = 15;
        if (!towed_.isLettingGo()) {
            begin();
        } else if (waited > longest) {
            report("the trailer stays");
            towed_.giveUp();
            begin();
        }
    }

    /* The game ties somebody to a thing that they stand on or hang from, such as a boat, and would take them back to it.
     * Who sits in a vehicle moves with it and stays in it. */
    void letGoOfGround() const {
        if (!isInVehicle() && areKnown(needs<natives::entityDetach>)) {
            natives::entityDetach.call(moved_, true, true);
        }
    }

    void holdAt(const Vec3 &position) const {
        moved_.setPosition(position);
        towed_.hold(position);
    }

    enum class Search : uint8_t { None, Loading, Looking, Done };

    [[nodiscard]] bool needsGround() const { return arrival_ == Arrival::Ground || needsSearch(); }

    [[nodiscard]] bool needsSearch() const {
        return arrival_ == Arrival::Beside || arrival_ == Arrival::View || arrival_ == Arrival::Inside;
    }

    /* A frozen player still falls on firmware 14.42, and two seconds of that hurt. */
    void stopFall() const {
        if (areKnown(needs<natives::entitySetVelocity>)) {
            moved_.setVelocity({});
            towed_.stopFall();
        }
    }

    /* The surface in the middle may be a roof. */
    void lookForStreet() {
        if (search_ == Search::Loading) {
            const uint32_t waited = pacedFrames() - searchStarted_;
            float height = 0.0F;
            if (waited > mostFrames) {
                search_ = Search::Done;
                started_ = pacedFrames();
            } else if (waited >= loadFrames && surfaceBelow({.x = target_.x, .y = target_.y, .z = from()}, height)) {
                constexpr float toAWall = 3.0F;
                surface_ = height;
                street_.start(target_, height, from(), toAWall, arrival_ == Arrival::View, isUnderRoof_, isSmall_);
                if (isArt_ && isUnderRoof_) {
                    street_.startArt(artHeight_);
                }
                search_ = Search::Looking;
                searches_++;
            }
            return;
        }
        StreetSearch::State state = street_.update();
        if (state == StreetSearch::State::Looking) {
            return;
        }
        if (state == StreetSearch::State::Nothing && searches_ < mostSearches) {
            startSearch(); /* more of the world may be there by then */
            return;
        }
        search_ = Search::Done;
        reportStreet(state);
        if (arrival_ == Arrival::Inside && state == StreetSearch::State::Beside && !isInVehicle() && goInside()) {
            enterRoom();
            return;
        }
        if (isAfloat()) {
            state = StreetSearch::State::AtMiddle;
        } else if (state == StreetSearch::State::Beside && street_.isTooFar()) {
            report("that is too far away, so nearer");
            state = street_.chooseNearer();
            reportStreet(state);
        }
        isBeside_ = state == StreetSearch::State::Beside;
        if (isBeside_) {
            middle_ = target_;
            target_ = street_.spot() + Vec3{.z = aboveGround};
        }
        finish(); /* the ground was seen there just now */
    }

    /* Where to look down from. */
    [[nodiscard]] float from() const {
        constexpr float ceiling = 1.5F; /* above the middle of a person */
        return isUnderRoof_ ? floorHeight_ + aboveGround + ceiling : sky;
    }

    [[nodiscard]] bool isInVehicle() const { return moved_.kind() == EntityKind::Vehicle; }

    /* A boat to a place on the water stays there, and does not go to the shore. */
    [[nodiscard]] bool isAfloat() const {
        constexpr float dry = 0.6F; /* the sea is at 0 */
        return isInVehicle() && surface_ < dry && !standsOnGround(Vehicle(moved_.handle()));
    }

    /* A book or a car is on a floor that somebody can reach, so what looks like a roof has one below it. */
    bool goInside() {
        constexpr float deepest = 12.0F; /* below the street */
        const float street = street_.spot().z;
        FloorList floors;
        floors.find(target_, surface_, street - deepest);
        float height = 0.0F;
        if (!floors.choose(floor_, street, height) && !floors.choose(Floor::Street, street, height)) {
            report("no floor under the roof");
            return false;
        }
        target_.z = height + aboveGround;
        report("on a floor under the roof");
        return true;
    }

    void startSearch() {
        search_ = Search::Loading;
        searchStarted_ = pacedFrames();
    }

    void reportStreet(StreetSearch::State state) const {
        char line[160];
        TextWriter out(line);
        out.append("[ol] teleport: ")
            .append(state == StreetSearch::State::Beside     ? "street found"
                    : state == StreetSearch::State::AtMiddle ? "the middle is at street level"
                                                             : "no street found");
        const Vec3 &spot = street_.spot();
        out.append(", places seen ").append(street_.known()).append(", street below by ");
        out.appendFixed(street_.drop(), 0).append(", away by ");
        out.appendFixed((spot - target_).horizontalLength(), 0).append(", at ").appendFixed(spot.x, 0);
        out.append(", ").appendFixed(spot.y, 0).append(", ").appendFixed(spot.z, 0);
        log(line);
    }

    /* The camera stays as it was, so say where to look. */
    void tellWhereItIs() const {
        const Vec3 way = (middle_ - target_).horizontal();
        const Vec3 look = (addresses::cameraForward.get() != 0 ? cameraForward() : Player::current().forward()).horizontal().normalized();
        const float ahead = way.normalized().dot(look);
        const float right = way.normalized().dot({.x = look.y, .y = -look.x});
        constexpr float mostly = 0.7F;
        char text[96];
        TextWriter(text)
            .append("It is ")
            .appendFixed(way.horizontalLength(), 0)
            .append(ahead > mostly    ? " m ahead of you."
                    : ahead < -mostly ? " m behind you."
                    : right > 0.0F    ? " m to your right."
                                      : " m to your left.");
        showHelp(text);
    }

    void waitForFloor(uint32_t waited) {
        float height = 0.0F;
        if (surfaceBelow(target_, height) && height > target_.z - floorReach) {
            arriveOnFloor(height);
        } else if (waited <= mostFloorFrames) {
            return;
        } else if (surfaceBelow(target_, height) && height > target_.z - lowFloorReach) {
            target_.z = height + aboveGround;
            report("on the floor further down");
            arriveOnFloor(height);
        } else { /* outside, next to it */
            report("no floor");
            arrival_ = arrival_ == Arrival::ViewOnFloor ? Arrival::View : Arrival::Beside;
            started_ = pacedFrames();
            holdAt(above(0));
        }
    }

    void arriveOnFloor(float height) {
        if (arrival_ == Arrival::OnFloor) {
            enterRoom();
            return;
        }
        arrival_ = Arrival::View;
        isUnderRoof_ = true;
        floorHeight_ = height;
        target_.z = height + aboveGround;
        holdAt(target_);
        startSearch();
    }

    /* A floor is often there before the room around it. Letting go then leaves the player in an empty shell. */
    void enterRoom() {
        room_ = areKnown(needs<natives::interiorAt, natives::interiorReady>) ? natives::interiorAt.call<int32_t>(target_) : 0;
        if (room_ <= 0) { /* outside */
            startClearing();
            return;
        }
        holdAt(target_); /* the game loads what is around the player */
        roomStarted_ = pacedFrames();
        roomReady_ = 0;
    }

    void waitForRoom() {
        const uint32_t waited = pacedFrames() - roomStarted_;
        const bool isReady = natives::interiorReady.call<int32_t>(room_) != 0;
        if (isReady && roomReady_ == 0) {
            roomReady_ = waited + 1;
        }
        if (isReady && waited + 1 >= roomReady_ + settleFrames) {
            report("the room is there");
        } else if (waited > mostRoomFrames) {
            report("the room did not load");
        } else {
            return;
        }
        room_ = 0;
        startClearing();
    }

    /* The pin of a thing can be the middle of it. */
    void startClearing() {
        if (isInVehicle() || !areKnown(needs<rayNeeds>)) {
            finish();
            return;
        }
        isClearing_ = true;
        freeSpot_.start(target_ - Vec3{.z = aboveGround}, isOutside_);
        standClear();
    }

    void standClear() {
        const FreeSpot::State state = freeSpot_.update();
        if (state == FreeSpot::State::Looking) {
            return;
        }
        isClearing_ = false;
        if (state == FreeSpot::State::Beside) {
            goInFront();
        } else {
            isWatching_ = true;
            watchStarted_ = pacedFrames();
            isLooking_ = false;
            looked_ = 0;
        }
        finish();
    }

    void goInFront() {
        report("something is there, so in front of it");
        middle_ = target_;
        target_ = freeSpot_.spot() + Vec3{.z = aboveGround};
        isBeside_ = true;
    }

    /* After the arrival, while the player still stands there. */
    void watch() {
        if (!isWatching_) {
            return;
        }
        constexpr float moved = 0.7F;
        const Player player = Player::current();
        const uint32_t waited = pacedFrames() - watchStarted_;
        if (waited > watchFrames || !player.handle() || player.vehicle().handle() ||
            (player.position() - target_).horizontalLength() > moved) {
            isWatching_ = false;
            return;
        }
        if (!isLooking_) {
            if (waited < looked_ + watchEvery) {
                return;
            }
            isLooking_ = true;
            freeSpot_.start(target_ - Vec3{.z = aboveGround}, isOutside_);
        }
        const FreeSpot::State state = freeSpot_.update();
        if (state == FreeSpot::State::Looking) {
            return;
        }
        isLooking_ = false;
        looked_ = waited;
        if (state == FreeSpot::State::Beside) {
            isWatching_ = false;
            goInFront();
            finish();
        }
    }

    void waitForGround(uint32_t waited) {
        float height = 0.0F;
        if (surfaceBelow({.x = target_.x, .y = target_.y, .z = sky}, height)) {
            if (needsSearch() && search_ == Search::None) {
                target_.z = height + aboveGround;
                waitOnGround(); /* rather than in the air */
                startSearch();
                return;
            }
            if (needsGround()) {
                target_.z = height + aboveGround;
            }
            finish();
        } else if (needsGround()) {
            tryHigher(waited / framesPerHeight);
        } else if (waited > mostFrames || target_.z > origin_.z + highAbove) {
            finish();
        }
    }

    void tryHigher(uint32_t height) {
        if (height >= heights) {
            goBack();
        } else if (height != height_) {
            height_ = height;
            report("trying higher");
            holdAt(above(height));
        }
    }

    /* A view is most often found here, where the search looks first. Waiting there and not on the thing itself saves a
     * second jump that can be seen. */
    [[nodiscard]] Vec3 waitingWay() const {
        constexpr float firstView = 8.0F; /* metres, as in StreetSearch::findView */
        return arrival_ == Arrival::View ? Vec3{.y = firstView} : Vec3{};
    }

    [[nodiscard]] Vec3 above(uint32_t height) const { return target_ + waitingWay() + Vec3{.z = higher[height]}; }

    void waitOnGround() const {
        const Vec3 way = waitingWay();
        Vec3 place = target_ + way;
        float height = 0.0F;
        if (!surfaceBelow({.x = place.x, .y = place.y, .z = sky}, height)) {
            holdAt(target_);
            return;
        }
        place.z = height + aboveGround;
        holdAt(place);
        if (arrival_ == Arrival::View && !isInVehicle()) {
            moved_.turnTo(target_ - place);
        }
    }

    /* What to look at in the log when a place does not work. */
    void report(const char *result) const {
        char line[128];
        TextWriter out(line);
        out.append("[ol] teleport: ", result, " after ").append(static_cast<int32_t>(pacedFrames() - started_));
        out.append(" frames, height try ").append(static_cast<int32_t>(height_ + 1)).append(", at ");
        out.appendFixed(target_.x, 0).append(", ").appendFixed(target_.y, 0).append(", ").appendFixed(target_.z, 0);
        log(line);
    }

    void goBack() {
        report("nothing to stand on");
        goHome();
        showHelp("There is nothing to stand on there.");
    }

    /* Where a vehicle was, there is room for it. */
    void goHome() {
        target_ = origin_;
        isParked_ = false;
        release();
        towed_.land(placeAtTarget());
    }

    [[nodiscard]] VehiclePlace placeAtTarget() const {
        return {.ground = target_ - Vec3{.z = VehicleSize::of(moved_).bottom}, .way = way_};
    }

    void finish() {
        if (needsParking()) {
            startParking();
            return;
        }
        report("arrived");
        last_ = origin_;
        wasOnFloor_ = isFromFloor_;
        hasLast_ = true;
        release();
        towed_.land(isParked_ ? parked_ : placeAtTarget());
        if (isBeside_) {
            if (!isInVehicle()) {
                moved_.turnTo(middle_ - target_);
            }
            tellWhereItIs();
        }
    }

    void release() {
        letGoOfGround();
        moved_.setPosition(target_);
        stopFall();
        if (isParked_ && isInVehicle()) {
            putVehicle(Vehicle(moved_.handle()), parked_);
        }
        moved_.setFrozen(false);
        isRunning_ = false;
    }

    /* --- Room for a vehicle ---------------------------------------------------------------------- */

    /* An aircraft that goes to an exact place may be meant to be in the air there. */
    [[nodiscard]] bool needsParking() const {
        if (isParked_ || wasParkingTried_ || !isInVehicle() || !areKnown(needs<rayNeeds>)) {
            return false;
        }
        const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(moved_.model()));
        const bool flies = info != nullptr && (info->kind == VehicleKind::Helicopter || info->kind == VehicleKind::Plane);
        return standsOnGround(Vehicle(moved_.handle())) && VehicleSize::of(moved_) && !(flies && arrival_ == Arrival::Exact);
    }

    void startParking() {
        isParking_ = true;
        isLooking_ = false;
        parkingSince_ = pacedFrames();
        holdAt(target_); /* the walls there load later than the ground */
    }

    void park() {
        constexpr uint32_t framesForWalls = 15;
        constexpr float above = 1.0F;
        constexpr float below = 4.0F;
        if (pacedFrames() - parkingSince_ < framesForWalls) {
            return;
        }
        const Vehicle vehicle(moved_.handle());
        if (!isLooking_) {
            Vec3 ground;
            if (!groundNear(target_, above, below, vehicle, ground)) { /* in the air or on the water */
                endParking(false);
                return;
            }
            parked_ = {.ground = ground, .way = way_};
            spot_.start(vehicle, parked_, towed_.trailer(), towed_.place());
            isLooking_ = true;
        }
        const VehicleSpot::State state = spot_.update();
        if (state == VehicleSpot::State::Looking) {
            return;
        }
        if (state == VehicleSpot::State::Found) {
            const float away = spot_.place().ground.distance(parked_.ground);
            parked_ = spot_.place();
            report(away > 1.0F ? "something is there, so the vehicle goes beside it" : "there is room for the vehicle");
            endParking(true);
        } else if (towed_) {
            towed_.sendBack();
            showHelp("There is no room for the trailer there. It stays where it was.");
            spot_.leaveTrailer();
        } else {
            report("no room for the vehicle"); /* at least on the ground */
            endParking(true);
        }
    }

    void endParking(bool onGround) {
        isParking_ = false;
        isLooking_ = false;
        wasParkingTried_ = true;
        isParked_ = onGround;
        if (onGround) {
            target_ = parked_.ground + Vec3{.z = VehicleSize::of(moved_).bottom};
            guarded_ = Vehicle(moved_.handle());
            guardedSince_ = pacedFrames();
        }
        finish();
    }

    /* The ground may load only after a vehicle has fallen through it. This puts it back up. */
    void guard() {
        constexpr uint32_t longest = 150;
        constexpr float slowestFall = 4.0F; /* metres per second */
        constexpr float above = 1.5F;
        constexpr float overRoof = 2.0F;
        if (!guarded_) {
            return;
        }
        if (pacedFrames() - guardedSince_ > longest || Player::current().vehicle() != guarded_ ||
            !areKnown(needs<Entity::velocityNeeds>)) {
            guarded_ = {};
            return;
        }
        const Vec3 velocity = guarded_.velocity();
        const Vec3 position = guarded_.position();
        if (-velocity.z < slowestFall || -velocity.z < velocity.horizontalLength()) {
            return;
        }
        const Vec3 from = {.x = position.x, .y = position.y, .z = parked_.ground.z + above};
        const Vec3 to = position + Vec3{.z = overRoof};
        RayEnd ground;
        if (from.z <= to.z || !castRay(from, to, RayKind::World, guarded_, ground) || !ground.hit) {
            return;
        }
        report("fell through the ground, so back up");
        guarded_.setVelocity({});
        putVehicle(guarded_, {.ground = ground.position, .way = parked_.way});
        guarded_.setVelocity({});
    }

    Towed towed_;
    VehicleSpot spot_;
    VehiclePlace parked_;           /* where the vehicle comes down */
    Vec3 way_;                      /* forward, at the start */
    Vehicle guarded_;               /* for some seconds after it came down */
    uint32_t guardedSince_ = 0;
    uint32_t parkingSince_ = 0;
    bool isLettingGo_ = false;      /* of the trailer, before anything moves */
    bool isParking_ = false;        /* looks for room */
    bool isParked_ = false;         /* `parked_` is on the ground */
    bool wasParkingTried_ = false;

    bool isRunning_ = false;
    Arrival arrival_ = Arrival::Exact;
    uint32_t started_ = 0;
    uint32_t height_ = 0; /* which of `higher` is tried */
    Entity moved_; /* the player or their vehicle */
    Vec3 origin_;
    bool isFromFloor_ = false; /* rather than in the air or in water */
    Vec3 last_;                /* where the last one that arrived began */
    bool wasOnFloor_ = false;
    bool hasLast_ = false;
    Vec3 target_;
    StreetSearch street_;
    Search search_ = Search::None;
    uint32_t searchStarted_ = 0;
    int32_t searches_ = 0;
    bool isSmall_ = false;
    bool isArt_ = false;
    float artHeight_ = 0.0F;
    int32_t room_ = 0; /* what the player waits for; not 0 while they do */
    uint32_t roomStarted_ = 0;
    uint32_t roomReady_ = 0; /* frames until it was there, from 1 */
    FreeSpot freeSpot_;
    bool isOutside_ = false;
    bool isClearing_ = false;
    bool isWatching_ = false;
    bool isLooking_ = false; /* while watching */
    uint32_t watchStarted_ = 0;
    uint32_t looked_ = 0; /* frames after the arrival */
    bool isBeside_ = false; /* next to the middle and not in it */
    Vec3 middle_;
    Floor floor_ = Floor::Street;
    float surface_ = 0.0F;     /* seen from above in the middle */
    bool isUnderRoof_ = false; /* the height is known, so the search stays on that floor */
    float floorHeight_ = 0.0F;
};

Teleport teleporter;

} // namespace

bool Player::teleport(const Vec3 &position, Arrival arrival, Floor floor) {
    return teleporter.start(position, arrival, floor);
}

bool Player::teleportBack() {
    return teleporter.startBack();
}

bool Player::isTeleporting() {
    return teleporter.isRunning();
}

void updateTeleport() {
    teleporter.update();
}

void resetTeleport() {
    teleporter.reset();
}

void cancelTeleportForLoad() {
    teleporter.cancelForLoad();
}

void stopTeleport() {
    teleporter.stop();
}

} // namespace ol
