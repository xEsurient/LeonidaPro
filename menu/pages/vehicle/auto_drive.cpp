#include "vehicle/vehicle.hpp"

#include "common/common.hpp"
#include "common/fight.hpp"
#include "teleport/teleport.hpp"

using namespace ol;

/* The game's own driver takes the wheel from the player, by the same orders that it gives to people on the streets.
 * Around that: which order to give, whether it gets anywhere, and that it ends when it should. */

namespace {

constexpr float speeds[] = {14.0F, 22.0F, 35.0F}; /* metres per second */
constexpr const char *speedNames[] = {"Calm", "Normal", "Fast", nullptr};
static_assert(count(speedNames) == count(speeds) + 1, "one name for each speed");

constexpr int32_t rules = 786603;         /* waits for others and at red lights */
constexpr int32_t alongRoute = 0x4000000; /* the one that the map shows */

constexpr uint32_t often = 15; /* paced frames, half a second */
constexpr int32_t ticksPerSecond = 2;

int32_t speed;

bool findWaypoint(Vec3 &out) {
    return menu::natives::waypointIsSet.call<bool>() && readWaypoint(out);
}

/* For the log: what the driver of the player does. */
void logDriver(const char *what, const char *more = "") {
    char text[160];
    log(TextWriter(text).append("driver: ", what, more).text());
}

class AutoDrive {
  public:
    [[nodiscard]] bool isOn() const { return way_ != Way::None; }

    void start() {
        const Player player = Player::current();
        const Vehicle vehicle = player.vehicle();
        Vec3 waypoint;
        if (!vehicle || !isAtTheWheel(player)) {
            showHelp("Sit at the wheel of a vehicle first.");
        } else if (!isForRoads(vehicle)) {
            showHelp("Only cars and motorcycles can drive themselves.");
        } else if (!findWaypoint(waypoint)) {
            showHelp("Set a waypoint on the map first.");
        } else {
            begin({}, vehicle, waypoint);
            showHelp("Driving to the waypoint. Steer, accelerate or brake to take the wheel.");
        }
    }

    /* The same with somebody else at the wheel, who sits there already. The player is a passenger. */
    void begin(const Person &driver, const Vehicle &vehicle, const Vec3 &waypoint) {
        *this = {};
        driver_ = driver;
        vehicle_ = vehicle;
        isStopped_ = true;
        head(waypoint);
    }

    /* The player got out. Until the next begin(). */
    [[nodiscard]] bool hasLostPlayer() const { return hasLostPlayer_; }

    /* A driver's vehicle did not come to a stand, whatever was done. */
    [[nodiscard]] bool isRestless() const { return isRestless_; }

    enum class Driver : uint8_t { Waits, Leaves };

    /* After the drive, while the driver is still at the wheel: the vehicle stays where it is. */
    void keepStanding(Driver does) {
        if (!isOn() && !isEnding() && isDriving(driver_)) {
            calm(does);
        }
    }

    /* At once, without waiting for it to stand, as when the driver is taken away. */
    void giveUpOrders() {
        if (takesLong_) {
            letGo();
            releaseAgainAt_ = pacedFrames() + releaseFrames;
            takesLong_ = false;
        }
    }

    /* Whether it still slows down, or takes its orders back. */
    [[nodiscard]] bool isEnding() const { return !isOn() && (brakes_ || !isStopped_); }

    /* The driver does not sit at the wheel any more, and did not leave by an order. Until the next begin(). */
    [[nodiscard]] bool hasLostDriver() const { return hasLostDriver_; }

    [[nodiscard]] float metresLeft() const { return distance(); }

    /* `withDriver` is for when the player does not drive afterwards. */
    void stop(const char *reason, const char *withDriver) { stop(hasDriver() ? withDriver : reason); }

    void stop(const char *reason) {
        if (!isOn()) {
            return;
        }
        brakes_ = brakes_ || hasDriver(); /* nobody else would stop it */
        way_ = Way::None;
        isStopped_ = false;
        releaseAgainAt_ = pacedFrames() + releaseFrames;
        if (!hasDriver()) {
            letGo();
        } else {
            /* It brakes first. Without an order while it still rolls, nobody knows what the driver does next. */
            takesLong_ = true;
            stoppedAt_ = pacedFrames();
            stoodFrames_ = clears_ = 0;
            menu::natives::pedDriveSpeed.call(driver_, 0.0F);
            logDriver("the drive ends: ", reason != nullptr ? reason : "without a word");
        }
        if (reason != nullptr) {
            showHelp(reason);
        }
    }

    void update() {
        if (!isOn()) {
            finishStop();
            return;
        }
        const Player player = Player::current();
        const bool isInIt = player && player.isAlive() && player.vehicle() == vehicle_;
        if (hasDriver()) {
            if (!isInIt) {
                logDriver("the player is not in the vehicle any more");
                hasLostPlayer_ = true;
                stop(nullptr);
            } else if (!isDriving(driver_)) {
                hasLostDriver_ = true;
                stop(nullptr); /* and the vehicle slows down */
            } else if (isEvery(often)) {
                look();
            }
        } else if (!isInIt || !isAtTheWheel(player)) {
            stop(nullptr);
            brakes_ = false;
        } else if (hasTakenWheel()) {
            stop("You drive again.");
            brakes_ = false;
        } else if (isEvery(often)) {
            look();
        }
    }

    /* Another speed was chosen. */
    void changeSpeed() const {
        if (isOn()) {
            menu::natives::pedDriveSpeed.call(driver(), pace());
        }
    }

    static bool isAtTheWheel(const Person &person) {
        return menu::natives::pedSeat.call<int32_t>(person) == seats::driver;
    }

  private:
    enum class Way : uint8_t { None, Route, Straight };

    static constexpr uint32_t releaseFrames = 10;
    static constexpr float lastStretch = 80.0F; /* metres */

    [[nodiscard]] bool hasDriver() const { return static_cast<bool>(driver_.handle()); }

    /* Who gets the orders. */
    [[nodiscard]] Person driver() const { return hasDriver() ? driver_ : Person(Player::current().handle()); }

    [[nodiscard]] bool isDriving(const Person &person) const {
        return person && person.isAlive() && person.vehicle() == vehicle_ && isAtTheWheel(person);
    }

    [[nodiscard]] float pace() const {
        constexpr float slow = 11.0F;
        return isSlow_ ? slow : speeds[speed];
    }

    /* Buttons that are still held from before do not count. */
    bool hasTakenWheel() {
        constexpr int32_t moved = 60;
        constexpr uint32_t driving = buttons::l2 | buttons::r2 | buttons::r1 | buttons::triangle;
        const Input &pad = padInput();
        const int32_t x = pad.leftStick.x;
        const bool isTouched = pad.isHeld(driving) || x > moved || x < -moved;
        isArmed_ = isArmed_ || !isTouched;
        return isArmed_ && isTouched;
    }

    void head(const Vec3 &waypoint) {
        waypoint_ = waypoint;
        isSlow_ = false;
        order(Way::Route);
    }

    void order(Way way) {
        const Person who = driver();
        way_ = way;
        closest_ = mark_ = distance();
        stillTicks_ = wastedTicks_ = 0;
        hasMoved_ = false;
        if (hasDriver()) {
            logDriver(way == Way::Route ? "drives, along the route" : "drives, straight there");
        }
        if (way == Way::Route) {
            menu::natives::pedDriveAround.call(who, vehicle_, pace(), rules | alongRoute, 1);
        } else {
            constexpr float stopDistance = 10.0F;
            const Vec3 place = {.x = waypoint_.x, .y = waypoint_.y, .z = vehicle_.position().z + 1.0F};
            menu::natives::pedDriveTo.call(who, vehicle_, place, pace(), rules, 1, stopDistance, stopDistance, 0, 0);
        }
        menu::natives::pedDriveSpeed.call(who, pace());
    }

    [[nodiscard]] float distance() const { return (waypoint_ - vehicle_.position()).horizontal().length(); }

    void arrive(const char *text) {
        brakes_ = true;
        stop(text);
    }

    void look() {
        constexpr float arrived = 20.0F;
        constexpr float otherPlace = 25.0F;
        Vec3 waypoint;
        const float left = distance();
        if (!findWaypoint(waypoint)) {
            /* The game takes it off the map close to the end. */
            left < lastStretch * 2.0F ? arrive("You have arrived.") : stop("The waypoint is gone. You drive again.", "The waypoint is gone.");
        } else if ((waypoint - waypoint_).horizontal().length() > otherPlace) {
            head(waypoint);
        } else if (left < arrived) {
            arrive("You have arrived.");
        } else {
            if (const bool isNear = left < lastStretch; isNear != isSlow_) {
                isSlow_ = isNear;
                changeSpeed();
            }
            checkProgress(left);
        }
    }

    void checkProgress(float left) {
        constexpr float standing = 1.0F;
        constexpr float closer = 25.0F;
        constexpr float tooFar = 40.0F;
        constexpr float nearRoad = 250.0F;
        constexpr int32_t noStart = 6 * ticksPerSecond;
        constexpr int32_t longStop = 25 * ticksPerSecond; /* longer than a red light */
        constexpr int32_t noCloser = 60 * ticksPerSecond;
        const bool isStanding = vehicle_.speed() < standing;
        stillTicks_ = isStanding ? stillTicks_ + 1 : 0;
        hasMoved_ = hasMoved_ || !isStanding;
        closest_ = left < closest_ ? left : closest_;
        if (left < mark_ - closer) {
            mark_ = left;
            wastedTicks_ = 0;
        } else if (!isStanding) {
            wastedTicks_++;
        }
        const bool isStuck = stillTicks_ > (hasMoved_ ? longStop : noStart);
        const bool wentPast = closest_ < lastStretch && left > closest_ + tooFar;
        if (!isStuck && !wentPast && wastedTicks_ < noCloser) {
            return;
        }
        if (way_ == Way::Route) {
            order(Way::Straight);
        } else if (left < nearRoad) {
            arrive("The road goes no nearer.");
        } else {
            stop("It cannot get through. You drive again.", "The driver cannot get through.");
        }
    }

    /* The vehicle keeps orders of its own, which would hold the accelerator and the brake. */
    void releaseVehicle() const {
        if (vehicle_) {
            menu::natives::vehicleForgetOrders.call(vehicle_);
            menu::natives::vehicleFreeControls.call(vehicle_);
        }
    }

    void letGo() {
        if (const Person who = driver(); who && who.vehicle() == vehicle_) {
            natives::pedClearTasks.call(who, 0, 0); /* they stay in the seat */
        }
        releaseVehicle();
    }

    /* One frame of standing still. Whenever it moves by itself again, the driver still has something to do, so that is
     * cleared once more, but not the order to get out. */
    void calm(Driver does) {
        constexpr float standing = 0.5F; /* metres per second */
        constexpr float slower = 0.9F;
        constexpr uint32_t framesBetween = 10;
        constexpr uint32_t longestBrake = 45;
        constexpr int32_t mostClears = 12;
        constexpr int32_t calmAgain = 90; /* frames; a push from another vehicle is forgotten then */
        if (!hasPaceAdvanced()) {
            return;
        }
        const Vec3 now = vehicle_.velocity();
        const bool stands = now.length() < standing;
        if (clears_ == 0 && (stands || pacedFrames() - stoppedAt_ > longestBrake)) {
            clears_ = 1; /* also of a driver who does not mind the brakes */
            letGo();
        }
        if (stands) {
            stoodFrames_++;
            if (stoodFrames_ > calmAgain) {
                clears_ = 1;
            }
            return;
        }
        stoodFrames_ = 0;
        const float part = clears_ > 0 ? 0.0F : slower;
        vehicle_.setVelocity({.x = now.x * part, .y = now.y * part, .z = now.z});
        if (clears_ > 0 && does == Driver::Leaves) {
            releaseVehicle();
        } else if (clears_ > 0 && isEvery(framesBetween)) {
            clears_++;
            letGo();
            if (clears_ == mostClears) {
                isRestless_ = true;
                logDriver("the vehicle moves again and again");
            }
        }
    }

    /* With a driver: brakes, clears what they have to do, and sees whether it stands. */
    void finishDriver() {
        constexpr int32_t longEnough = 15; /* paced frames after the orders are gone */
        constexpr uint32_t longest = 180;
        const bool isGone = !vehicle_ || !isDriving(driver_);
        const bool isLate = pacedFrames() - stoppedAt_ > longest;
        if (!isGone && !isLate) {
            calm(Driver::Waits);
            if (stoodFrames_ < longEnough) {
                return;
            }
        }
        if (isLate) {
            letGo();
        } else {
            releaseVehicle(); /* what the end of the driver's work may have left there */
        }
        takesLong_ = false;
        brakes_ = isGone && brakes_ && !isAtTheWheel(Player::current()); /* nobody at the wheel, but it may roll */
        isRestless_ = isRestless_ || (!isGone && isLate);
        releaseAgainAt_ = pacedFrames();
        char text[160];
        log(TextWriter(text)
                .append("driver: ", isGone ? "not at the wheel any more" : (isLate ? "the vehicle does not stand" : "the vehicle stands"))
                .append(" after ", static_cast<int32_t>(pacedFrames() - stoppedAt_), " frames, orders cleared ")
                .append(clears_, " times")
                .text());
    }

    /* Some of the driver's work ends a little later and could leave its order in the vehicle again. */
    void finishStop() {
        constexpr float standing = 1.0F;
        constexpr float slower = 0.9F;
        constexpr uint32_t longest = 120;
        if (takesLong_) {
            finishDriver();
            return;
        }
        if (!isStopped_ && pacedFrames() >= releaseAgainAt_) {
            isStopped_ = true;
            releaseVehicle();
        }
        if (!brakes_ || !hasPaceAdvanced()) {
            return;
        }
        if ((hasTakenWheel() && isAtTheWheel(Player::current())) || !vehicle_ || vehicle_.speed() < standing ||
            pacedFrames() > releaseAgainAt_ + longest) {
            brakes_ = false;
        } else {
            const Vec3 now = vehicle_.velocity();
            vehicle_.setVelocity({.x = now.x * slower, .y = now.y * slower, .z = now.z});
        }
    }

    Way way_ = Way::None;
    Person driver_; /* empty when it is the player */
    Vehicle vehicle_;
    Vec3 waypoint_;
    float closest_ = 0.0F; /* metres left */
    float mark_ = 0.0F;    /* the same when it last got clearly closer */
    int32_t stillTicks_ = 0;
    int32_t wastedTicks_ = 0;
    uint32_t releaseAgainAt_ = 0;
    bool hasMoved_ = false;
    bool isSlow_ = false;
    bool isArmed_ = false;
    bool isStopped_ = true;
    bool brakes_ = false;
    bool hasLostDriver_ = false;
    bool hasLostPlayer_ = false;
    bool takesLong_ = false;  /* a driver stops the vehicle */
    bool isRestless_ = false;
    uint32_t stoppedAt_ = 0;  /* paced frames */
    int32_t stoodFrames_ = 0; /* without a break */
    int32_t clears_ = 0;      /* of the driver's orders */
};

AutoDrive drive;

/* --- Somebody who drives the player ---------------------------------------------------------------- */

/* Comes out of nowhere, takes the wheel while the player moves over, and leaves at the end. When the player gets out on
 * the way, the driver stops and waits for a while. Only free seats are used, so
 * whoever sits in the vehicle stays there. */
class Chauffeur {
  public:
    [[nodiscard]] bool isOn() const { return step_ != Step::None; }

    void call() {
        const Player player = Player::current();
        const Vehicle vehicle = player.vehicle();
        Vec3 waypoint;
        if (isOn()) {
            showHelp("You have a driver already.");
        } else if (isMissionOn()) {
            showHelp("Not during a mission.");
        } else if (!vehicle) {
            showHelp("Get in a vehicle first.");
        } else if (!isForRoads(vehicle)) {
            showHelp("A driver only takes cars and motorcycles.");
        } else if (!AutoDrive::isAtTheWheel(player) && !vehicle.isSeatFree(seats::driver)) {
            showHelp("Somebody else is at the wheel.");
        } else if (!findSeat(player, vehicle)) {
            showHelp("There is no free seat for you beside a driver.");
        } else if (!findWaypoint(waypoint)) {
            showHelp("Set a waypoint on the map first.");
        } else {
            returns_ = 0;
            come(vehicle);
        }
    }

    void update() {
        constexpr uint32_t framesBetween = 5;
        noteButtons();
        if (step_ == Step::Waiting) {
            holdDoor();
        }
        if (isTriangleOurs_) { /* until they let go of it, or the game would take it as the wish to get out */
            isTriangleOurs_ = padInput().isHeld(buttons::triangle);
            hideButtons(buttons::triangle);
        }
        if (step_ == Step::Waiting || step_ == Step::Leaving) {
            drive.keepStanding(step_ == Step::Waiting ? AutoDrive::Driver::Waits : AutoDrive::Driver::Leaves);
        }
        if (!isOn() || !isEvery(framesBetween)) {
            return;
        }
        waited_ += framesBetween;
        switch (step_) {
        case Step::Coming:
            if (waited_ > longestLoad) {
                step_ = Step::None; /* the answer never came */
            }
            break;
        case Step::Seating:
            takeSeats();
            break;
        case Step::Driving:
            if (isMissionOn()) {
                drive.stop("The driver stops for the mission.");
            }
            if (drive.hasLostDriver()) {
                bringBack();
            } else if (drive.hasLostPlayer()) {
                wait();
            } else if (!drive.isOn() && !drive.isEnding()) {
                leave();
            } else {
                guard();
            }
            break;
        case Step::Waiting:
            lookForPlayer();
            break;
        case Step::Leaving:
            goAway();
            break;
        default:
            break;
        }
    }

    /* The vehicle stops first, and then the driver gets out. */
    void dismiss() {
        if (step_ == Step::Driving) {
            drive.stop("The driver stops and gets out.");
        } else if (step_ == Step::Waiting && !isOver_) {
            endWaiting("The driver gets out.");
        } else if (step_ == Step::Coming || step_ == Step::Seating) {
            takeAway();
        }
    }

    /* At once, also out of a vehicle on the move. */
    void takeAway() {
        drive.giveUpOrders();
        if (person_) {
            person_.remove();
        }
        if (isOn()) {
            unlock();
            keepWheel({});
            freePlayer();
        }
        forget();
    }

    /* For a loading screen: the driver is gone with the world. One who is still on the way is not wanted then. */
    void forget() { *this = {}; }

  private:
    enum class Step : uint8_t { None, Coming, Seating, Driving, Waiting, Leaving };

    static constexpr uint32_t longestLoad = 400; /* paced frames */

    /* Where the player sits then, in the one they have or the first free one. */
    bool findSeat(const Player &player, const Vehicle &vehicle) {
        const auto now = menu::natives::pedSeat.call<int32_t>(player);
        if (now > seats::driver) {
            seat_ = now;
            return true;
        }
        return findFreeSeat(vehicle);
    }

    bool findFreeSeat(const Vehicle &vehicle) {
        const int32_t end = vehicle.insideSeatCount() + seats::driver;
        for (int32_t seat = seats::passenger; seat < end; seat++) {
            if (vehicle.isSeatFree(seat)) {
                seat_ = seat;
                return true;
            }
        }
        return false;
    }

    bool come(const Vehicle &vehicle) {
        constexpr uint64_t officeWorker = hashOf("s_m_x_aa_officeworkermid_00");
        constexpr float behind = 6.0F; /* metres */
        const Vec3 forward = vehicle.forward().horizontal().normalized();
        const PersonRequest request = {.model = officeWorker,
                                       .position = vehicle.position() - (forward * behind) + Vec3{.z = 1.0F},
                                       .forward = forward};
        if (!requestPerson(request, appeared)) {
            showHelp("Wait for the last person to appear.");
            return false;
        }
        drive.stop(nullptr); /* the vehicle may be driving itself */
        vehicle_ = vehicle;
        go(Step::Coming);
        return true;
    }

    static void appeared(const Person &person);

    void go(Step step) {
        step_ = step;
        waited_ = 0;
    }

    /* The player first, or both would want the same seat. */
    void takeSeats() {
        constexpr uint32_t longest = 90;
        constexpr uint32_t longestReturn = 240; /* somebody may have to get out first */
        constexpr uint32_t untilSteady = 10;
        const bool isLate = waited_ > (returns_ > 0 ? longestReturn : longest);
        const Player player = Player::current();
        Vec3 waypoint;
        if (!person_ || !person_.isAlive() || player.vehicle() != vehicle_ || isLate || isMissionOn()) {
            logDriver(isLate ? "could not take the wheel" : "does not come");
            showHelp(isLate ? "The driver could not take the wheel." : "The driver does not come.");
            takeAway();
        } else if (returns_ > 0 && waited_ < untilSteady) {
            return; /* the player was just put back in their seat */
        } else if (AutoDrive::isAtTheWheel(player)) {
            Person(player.handle()).enter(vehicle_, seat_);
        } else if (person_.vehicle() != vehicle_ || !AutoDrive::isAtTheWheel(person_)) {
            player.setStaysInSeat(true);
            if (const Person other = personAtWheel(); other && other != person_) {
                menu::natives::pedLeaveVehicle.call(other, 0, 0);
            } else {
                person_.enter(vehicle_, seats::driver);
            }
        } else if (!findWaypoint(waypoint)) {
            showHelp("The waypoint is gone.");
            leave();
        } else {
            logDriver("sits at the wheel");
            keepWheel(person_);
            menu::natives::pedDriverSkill.call(person_, 1.0F);
            drive.begin(person_, vehicle_, waypoint);
            showHelp("Your driver takes you to the waypoint.");
            go(Step::Driving);
        }
    }

    /* What makes the driver one of the player's own people, whom nobody in the vehicle pushes out, who does not mind
     * what happens outside, and whom the game does not take back for its streets. The player is in the same group, so
     * each is a friend to the other, and everybody else thinks of the driver what they think of the player. */
    void protect() const {
        if (groupOf(person_) != PersonGroup::Player) {
            logDriver("becomes a friend");
            setGroup(person_, PersonGroup::Player);
        }
        menu::natives::pedIgnoreEvents.call(person_, true); /* or they jump out when somebody shoots */
        person_.setInvincible(true);                        /* also stays in the seat in a crash */
    }

    /* The game forgets some of it. A passenger whom it lets move over pushes the driver out of the vehicle. */
    void guard() {
        constexpr uint32_t framesBetween = 60;
        constexpr float drivingOff = 3.0F; /* metres per second; whoever comes along is inside then */
        if (!drive.isOn()) {
            return;
        }
        Player::current().setStaysInSeat(true);
        if (waited_ % framesBetween != 0) {
            return;
        }
        protect();
        keepWheel(person_);
        if (vehicle_.speed() > drivingOff) {
            lock(); /* nobody pulls the driver out from the street */
        }
    }

    void lock() {
        constexpr int32_t locked = 2;
        if (!isLocked_ && vehicle_) {
            isLocked_ = true;
            menu::natives::vehicleLock.call(vehicle_, locked);
        }
    }

    void unlock() {
        constexpr int32_t open = 1;
        if (isLocked_ && vehicle_) {
            menu::natives::vehicleLock.call(vehicle_, open);
        }
        isLocked_ = false;
    }

    /* Nobody else gets the driver's seat then: neither a passenger who moves over nor who comes from the street. For
     * nobody it is everybody's again. */
    void keepWheel(const Person &whose) {
        const bool isKept = static_cast<bool>(whose.handle());
        if (vehicle_ && (isKept || isWheelKept_)) {
            constexpr int32_t first = 0; /* of the two that a vehicle can have */
            menu::natives::vehicleOnlyDriver.call(vehicle_, whose, first);
        }
        isWheelKept_ = isKept;
    }

    /* What the player pressed in the last second or two, for the log. */
    void noteButtons() {
        constexpr uint32_t second = 30;
        if (isEvery(second)) {
            pressedBefore_ = pressed_;
            pressed_ = 0;
        }
        pressed_ |= padInput().pressed;
    }

    /* Whether Triangle means this vehicle: they stand by it, and by no other. */
    [[nodiscard]] bool isPlayerBeside(const Player &player) const {
        constexpr float near = 8.0F; /* metres from its middle */
        const Vec3 place = player.position();
        const float distance = place.distanceSquared(vehicle_.position());
        if (distance > near * near) {
            return false;
        }
        const uintptr_t own = vehicle_.object();
        for (const uintptr_t object : EntityList(EntityKind::Vehicle)) {
            if (object != own && objectPosition(object).distanceSquared(place) < distance) {
                return false;
            }
        }
        return true;
    }

    /* In every frame of the wait. Triangle would pull the driver out at their door, so the game does not see it, and the
     * menu puts the player beside them. */
    void holdDoor() {
        const Player player = Player::current();
        if (isOver_ || isMissionOn() || !vehicle_ || !player.isAlive() || player.vehicle() || !person_ ||
            person_.vehicle() != vehicle_ || !isPlayerBeside(player)) {
            return;
        }
        hideButtons(buttons::triangle);
        if (!padInput().isPressed(buttons::triangle)) {
            return;
        }
        isTriangleOurs_ = true;
        if (vehicle_.isSeatFree(seat_) || findFreeSeat(vehicle_)) {
            logDriver("lets the player in");
            player.enter(vehicle_, seat_);
        } else {
            showHelp("There is no free seat for you beside the driver.");
        }
    }

    /* Somebody else than the player, or an empty one. */
    [[nodiscard]] Person personAtWheel() const {
        const uint32_t number = vehicle_.riderAt(seats::driver);
        if (number == 0 || AutoDrive::isAtTheWheel(Player::current())) {
            return {};
        }
        for (const uintptr_t object : EntityList(EntityKind::Person)) {
            if (numberOf(object) == number) {
                return Entity::of(object).asPerson();
            }
        }
        return {};
    }

    /* All that tells why. */
    void logLoss() const {
        constexpr int32_t perSecond = 30;
        char text[400];
        TextWriter out(text);
        const Player player = Player::current();
        out.append("driver: not at the wheel after ", static_cast<int32_t>(waited_) / perSecond, " s, ")
            .append(static_cast<int32_t>(vehicle_.speed()), " m/s, ")
            .append(static_cast<int32_t>(drive.metresLeft()), " m left, stars ", player.wantedLevel());
        if (!person_) {
            out.append("; the game took them away");
        } else if (!person_.isAlive()) {
            out.append("; dead");
        } else if (person_.vehicle() == vehicle_) {
            out.append("; in seat ", menu::natives::pedSeat.call<int32_t>(person_));
        } else {
            out.append(person_.vehicle() ? "; in another vehicle" : "; on the street", ", ")
                .append(static_cast<int32_t>(person_.distanceTo(vehicle_)), " m away");
        }
        if (person_) {
            out.append(", group ", Hex{static_cast<uint32_t>(groupOf(person_))});
        }
        const Person other = personAtWheel();
        if (AutoDrive::isAtTheWheel(player)) {
            out.append("; THE PLAYER has the wheel");
        } else if (other && other != person_) {
            out.append("; SOMEBODY has the wheel, model ", Hex{other.model()}, ", group ")
                .append(Hex{static_cast<uint32_t>(groupOf(other))});
        } else {
            out.append(vehicle_.isSeatFree(seats::driver) ? "; nobody has the wheel" : "; the seat is taken");
        }
        out.append(isLocked_ ? "; doors locked" : "; doors open")
            .append("; the player in seat ", menu::natives::pedSeat.call<int32_t>(player), ", pressed ")
            .append(Hex{pressedBefore_ | pressed_}, ", holds ", Hex{padInput().held});
        log(text);
    }

    /* Once in a ride the same driver gets back in, or another one comes for who is dead or gone. */
    void bringBack() {
        logLoss();
        if (returns_++ > 0) {
            const bool isPlayer = AutoDrive::isAtTheWheel(Player::current());
            showHelp(isPlayer ? "You have the wheel now." : "Your driver was thrown out again, so the ride ends.");
            leave();
            return;
        }
        unlock();
        keepWheel({});
        /* They may be on the way to the wheel themselves, and would be pushed out of the vehicle by who sits there first. */
        const Player player = Player::current();
        if (player.vehicle() == vehicle_) {
            natives::pedClearTasks.call(player, 0, 0);
            Person(player.handle()).enter(vehicle_, seat_);
        }
        if (person_ && person_.isAlive()) {
            showHelp("Your driver gets back in.");
            go(Step::Seating);
            return;
        }
        if (person_) {
            person_.remove(); /* the dead keep their seat */
        }
        if (come(vehicle_)) {
            showHelp("Your driver is gone. Another one comes.");
        } else {
            takeAway();
        }
    }

    /* The player got out. The vehicle still brakes, but can be opened again already. */
    void wait() {
        unlock();
        freePlayer();
        logDriver("waits for the player");
        showHelp("Your driver waits. Get back in to drive on.");
        isOver_ = false;
        health_ = vehicle_.health();
        go(Step::Waiting);
    }

    void lookForPlayer() {
        constexpr uint32_t longest = 3 * 60 * 30; /* paced frames */
        constexpr uint32_t framesBetween = 60;
        constexpr float farthest = 80.0F; /* metres */
        const Player player = Player::current();
        const Vehicle now = player.vehicle();
        if (isOver_) {
            if (!drive.isEnding()) {
                leave();
            }
        } else if (isMissionOn()) {
            endWaiting("The driver stops for the mission.");
        } else if (!vehicle_ || (health_ > 0 && vehicle_.health() <= 0)) {
            endWaiting("The vehicle is gone, so the ride ends.");
        } else if (!person_ || !person_.isAlive()) {
            logLoss();
            endWaiting("Your driver is gone, so the ride ends.");
        } else if (!player.isAlive()) {
            endWaiting(nullptr);
        } else if (now == vehicle_) {
            driveOn(player);
        } else if (person_.vehicle() != vehicle_ || !AutoDrive::isAtTheWheel(person_)) {
            logLoss();
            endWaiting("Your driver lost the wheel, so the ride ends.");
        } else if (drive.isRestless()) {
            showHelp("The driver could not stop, so the ride ends.");
            logDriver("taken away, as the vehicle does not stand");
            takeAway();
        } else if (now) {
            endWaiting("You took another vehicle, so the ride ends.");
        } else if (waited_ > longest || player.distanceTo(vehicle_) > farthest) {
            endWaiting("Your driver does not wait any longer.");
        } else if (waited_ % framesBetween == 0) {
            protect();
            keepWheel(person_);
        }
    }

    /* Not while it still brakes, as that would clear the order to get out. */
    void endWaiting(const char *reason) {
        if (reason != nullptr) {
            showHelp(reason);
        }
        logDriver("stops waiting: ", reason != nullptr ? reason : "the player died");
        isOver_ = true;
        if (!drive.isEnding()) {
            leave();
        }
    }

    /* The player is in the vehicle again. */
    void driveOn(const Player &player) {
        Vec3 waypoint;
        if (AutoDrive::isAtTheWheel(player)) {
            endWaiting("You have the wheel now.");
        } else if (!findWaypoint(waypoint)) {
            endWaiting("The waypoint is gone, so the ride ends.");
        } else if (person_.vehicle() == vehicle_ && AutoDrive::isAtTheWheel(person_)) {
            seat_ = menu::natives::pedSeat.call<int32_t>(player);
            holdsPlayer_ = true;
            player.setStaysInSeat(true);
            logDriver("the player is back");
            drive.begin(person_, vehicle_, waypoint);
            showHelp("Your driver drives on.");
            go(Step::Driving);
        } else {
            endWaiting("Your driver lost the wheel, so the ride ends.");
        }
    }

    void leave() {
        logDriver("gets out");
        unlock();
        keepWheel({});
        if (person_ && person_.isAlive() && person_.vehicle()) {
            menu::natives::pedLeaveVehicle.call(person_, 0, 0);
        }
        go(Step::Leaving);
        if (person_ && person_.isAlive() && !person_.vehicle()) {
            stepOut(); /* thrown out already */
        }
    }

    /* Out of the vehicle, some steps away, and then gone. A dead one stays in the seat, so that one goes at once. */
    void goAway() {
        constexpr uint32_t longestExit = 240;
        const bool isOut = !person_ || !person_.vehicle();
        if (!person_ || !person_.isAlive()) {
            endWalk(person_ ? "dead" : "the game took them away");
        } else if (!isOut && isOutside_) {
            endWalk(person_.vehicle() == vehicle_ ? "GOT BACK IN" : "got into another vehicle");
        } else if (!isOut) {
            if (waited_ > longestExit || drive.isRestless()) {
                endWalk("taken out of the seat");
            }
        } else if (!isOutside_) {
            stepOut();
        } else {
            walkOn();
        }
    }

    void stepOut() {
        isOutside_ = true;
        leftAt_ = waited_;
        char text[120];
        log(TextWriter(text)
                .append("driver: is out after ", static_cast<int32_t>(waited_), " frames, the vehicle does ")
                .append(static_cast<int32_t>(vehicle_ ? vehicle_.speed() : 0.0F), " m/s")
                .text());
        keepVehicle(); /* before the player moves over */
        freePlayer();
        exit_ = place_ = person_.position();
        metres_ = metresAway();
        walkAway();
    }

    /* With nothing to do, somebody who just drove a vehicle may well get into it again, and pull the player out for it.
     * So they always have an order, cannot get in, and are gone before they get there. */
    void walkOn() {
        constexpr uint32_t framesBetween = 30;
        constexpr uint32_t longestWalk = 240;
        constexpr uint32_t longestStand = 120;
        constexpr float away = 2.0F;      /* metres from where they got out */
        constexpr float towards = 1.5F;   /* metres back to the vehicle; more than a turn on the spot */
        constexpr float outOfSight = 4.0F;
        constexpr float slow = 0.3F;      /* metres in a second */
        const uint32_t walked = waited_ - leftAt_;
        const Vec3 now = person_.position();
        /* Only their own steps count, not those of the vehicle. One that drives may come past them. */
        const bool stands = vehicle_ && vehicle_.speed() < 1.0F;
        const float back = stands ? back_ + metresTo(place_) - metresTo(now) : 0.0F;
        back_ = back > 0.0F ? back : 0.0F;
        place_ = now;
        keepVehicle();
        if (back_ > towards) {
            endWalk("turned back to the vehicle");
        } else if (metresAway() > outOfSight && (now - cameraPosition()).dot(cameraForward()) < 0.0F) {
            endWalk("out of sight");
        } else if (walked > longestWalk) {
            endWalk("walked long enough");
        } else if (walked > longestStand && (now - exit_).horizontal().length() < away) {
            endWalk("did not walk away");
        } else if (walked % framesBetween == 0) {
            if (metresAway() < metres_ + slow) {
                walkAway(); /* the end of getting out may have taken the order away */
            }
            metres_ = metresAway();
        }
    }

    /* The wheel is the player's until the driver is gone. The doors are locked while the player sits inside, and open when
     * they want to get in. */
    void keepVehicle() {
        const Player player = Player::current();
        if (!isWheelKept_) {
            keepWheel(Person(player.handle()));
        }
        if (vehicle_ && player.vehicle() == vehicle_) {
            lock();
        } else {
            unlock();
        }
    }

    /* To their side of the vehicle and a little behind it, where the player seldom looks. */
    void walkAway() const {
        constexpr float far = 25.0F; /* metres; they are gone before that */
        constexpr float least = 0.5F;
        const Vec3 place = person_.position();
        const Vec3 side = vehicle_ ? (place - vehicle_.position()).horizontal() : Vec3{};
        const Vec3 behind = vehicle_ ? vehicle_.forward().horizontal() * -0.5F : Vec3{};
        const Vec3 outwards = side.length() > least ? side.normalized() : person_.forward().horizontal();
        person_.walkTo(place + ((outwards + behind).normalized() * far));
    }

    [[nodiscard]] float metresTo(const Vec3 &place) const { return (place - vehicle_.position()).horizontal().length(); }
    [[nodiscard]] float metresAway() const { return metresTo(person_.position()); }

    void endWalk(const char *why) {
        char text[200];
        TextWriter out(text);
        out.append("driver: gone, ", why, "; ", static_cast<int32_t>(isOutside_ ? waited_ - leftAt_ : 0), " frames outside");
        if (person_ && vehicle_) {
            out.append(", ", static_cast<int32_t>(metresAway()), " m from the vehicle");
        }
        out.append(", the player in seat ", menu::natives::pedSeat.call<int32_t>(Player::current()));
        log(text);
        takeAway();
    }

    /* The player may move over to the wheel again. */
    void freePlayer() {
        if (holdsPlayer_) {
            holdsPlayer_ = false;
            Player::current().setStaysInSeat(false);
        }
    }

    Step step_ = Step::None;
    bool holdsPlayer_ = false;
    Person person_;
    Vehicle vehicle_;
    int32_t seat_ = seats::passenger;
    int32_t returns_ = 0; /* in this ride */
    bool isLocked_ = false;
    bool isWheelKept_ = false;
    bool isTriangleOurs_ = false; /* it is still down after it let the player in */
    uint32_t pressed_ = 0;        /* buttons, in this second */
    uint32_t pressedBefore_ = 0;  /* and in the one before */
    uint32_t waited_ = 0; /* paced frames in this step */
    uint32_t leftAt_ = 0; /* and when the driver was on the street */
    Vec3 exit_;            /* where that was */
    Vec3 place_;           /* where they were last */
    float metres_ = 0.0F;  /* from the vehicle, a second ago */
    float back_ = 0.0F;    /* metres that they walked back to it */
    int32_t health_ = 0;     /* of the vehicle, when the wait began */
    bool isOver_ = false;    /* the driver does not wait any more, once the vehicle stands */
    bool isOutside_ = false; /* on the street again, at the end */
};

Chauffeur chauffeur;

void Chauffeur::appeared(const Person &person) {
    if (chauffeur.step_ != Step::Coming) {
        if (person) {
            person.remove(); /* nobody waits any more */
        }
        return;
    }
    if (!person) {
        chauffeur.takeAway(); /* also gives the player the seat back */
        logDriver("the game could not make one");
        showHelp("The game could not make a driver.");
        return;
    }
    chauffeur.person_ = person;
    chauffeur.holdsPlayer_ = true;
    chauffeur.protect();
    char text[120];
    log(TextWriter(text)
            .append("driver: is there, group ", Hex{static_cast<uint32_t>(groupOf(person))}, ", the player's ")
            .append(Hex{static_cast<uint32_t>(groupOf(Player::current()))}, ", thinks ")
            .append(static_cast<int32_t>(opinionOf(groupOf(person))), " of the player")
            .text());
    chauffeur.go(Step::Seating);
}

constexpr Setting settings[] = {{"vehicle_auto_drive_speed", speed, speedNames, 1}};

constexpr auto driveNeeds =
    listOf<menu::natives::waypointIsSet, menu::natives::waypointPlace, menu::natives::pedSeat,
           menu::natives::pedDriveAround, menu::natives::pedDriveTo, menu::natives::pedDriveSpeed,
           menu::natives::vehicleForgetOrders, menu::natives::vehicleFreeControls, natives::pedClearTasks,
           Entity::velocityNeeds>;
constexpr auto chauffeurNeeds =
    listOf<driveNeeds, personNeeds, Person::enterNeeds, Entity::removeNeeds, Vehicle::seatNeeds,
           menu::natives::pedDriverSkill, menu::natives::pedLeaveVehicle, menu::natives::pedIgnoreEvents,
           menu::natives::pedGroup, natives::pedSetGroup, Entity::invincibleNeeds,
           menu::natives::vehicleLock, menu::natives::vehicleOnlyDriver, Player::enterNeeds, natives::pedWalkTo>;

void stopBoth() {
    if (chauffeur.isOn()) {
        chauffeur.dismiss();
    } else {
        drive.stop("You drive again.");
    }
}

constexpr Item items[] = {
    Action("Drive me there",
           [] {
               if (chauffeur.isOn()) {
                   showHelp("You have a driver already.");
               } else {
                   drive.start();
               }
           })
        .icon(icons::pin)
        .about("Set a waypoint first. Steering, L2, R2, R1 or Triangle gives you the wheel back.")
        .needs(needs<driveNeeds>),
    Action("Get a driver", [] { chauffeur.call(); })
        .icon(icons::personSitting)
        .about("Takes you to the waypoint while you sit beside the wheel. Waits when you get out on the way.")
        .needs(needs<chauffeurNeeds>),
    Action("Stop", stopBoth).about("You have the wheel again. A driver stops and gets out.").needs(needs<driveNeeds>),
    Choice("Speed", speed, speedNames).about("For both of them. You can change it on the way.").onChange([] { drive.changeSpeed(); }),
};

} // namespace

bool isAutoDriving() {
    return drive.isOn() || drive.isEnding() || chauffeur.isOn();
}

void stopAutoDrive() {
    drive.stop(nullptr);
    if (chauffeur.isOn()) {
        logDriver("gone, everything is turned off");
    }
    chauffeur.takeAway();
}

namespace {

/* Nothing of the last save is there any more. */
void forgetDrives() {
    drive = {};
    if (chauffeur.isOn()) {
        logDriver("gone with the world");
    }
    chauffeur.forget();
}

constexpr Events driveEvents = {.playEnded = forgetDrives};

} // namespace

const Feature autoDriveFeature = {.settings = settings,
                                  .init = forgetDrives,
                                  .frame =
                                      [] {
                                          drive.update();
                                          chauffeur.update();
                                      },
                                  .events = &driveEvents,
                                  .stop = stopAutoDrive};

const Page autoDrivePage = {.title = "Drive to the waypoint", .items = items};
