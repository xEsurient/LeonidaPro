#include "vehicle/vehicle.hpp"

#include "common/common.hpp"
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
            *this = {};
            vehicle_ = vehicle;
            isStopped_ = true;
            head(waypoint);
            showHelp("Driving to the waypoint. Steer, accelerate or brake to take the wheel.");
        }
    }

    void stop(const char *reason) {
        if (!isOn()) {
            return;
        }
        way_ = Way::None;
        letGo();
        releaseAgainAt_ = pacedFrames() + releaseFrames;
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
        if (!player || !player.isAlive() || player.vehicle() != vehicle_ || !isAtTheWheel(player)) {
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
            menu::natives::pedDriveSpeed.call(Player::current(), pace());
        }
    }

  private:
    enum class Way : uint8_t { None, Route, Straight };

    static constexpr uint32_t releaseFrames = 10;
    static constexpr float lastStretch = 80.0F; /* metres */

    static bool isAtTheWheel(const Player &player) {
        return menu::natives::pedSeat.call<int32_t>(player) == seats::driver;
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
        const Player player = Player::current();
        way_ = way;
        closest_ = mark_ = distance();
        stillTicks_ = wastedTicks_ = 0;
        hasMoved_ = false;
        if (way == Way::Route) {
            menu::natives::pedDriveAround.call(player, vehicle_, pace(), rules | alongRoute, 1);
        } else {
            constexpr float stopDistance = 10.0F;
            const Vec3 place = {.x = waypoint_.x, .y = waypoint_.y, .z = vehicle_.position().z + 1.0F};
            menu::natives::pedDriveTo.call(player, vehicle_, place, pace(), rules, 1, stopDistance, stopDistance, 0, 0);
        }
        menu::natives::pedDriveSpeed.call(player, pace());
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
            left < lastStretch * 2.0F ? arrive("You have arrived.") : stop("The waypoint is gone. You drive again.");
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
            stop("It cannot get through. You drive again.");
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
        isStopped_ = false;
        if (const Player player = Player::current(); player && player.vehicle() == vehicle_) {
            natives::pedClearTasks.call(player, 0, 0); /* the player stays in the seat */
        }
        releaseVehicle();
    }

    /* Some of the driver's work ends a little later and could leave its order in the vehicle again. */
    void finishStop() {
        constexpr float standing = 1.0F;
        constexpr float slower = 0.9F;
        constexpr uint32_t longest = 120;
        if (!isStopped_ && pacedFrames() >= releaseAgainAt_) {
            isStopped_ = true;
            releaseVehicle();
        }
        if (!brakes_ || !hasPaceAdvanced()) {
            return;
        }
        if (hasTakenWheel() || !vehicle_ || vehicle_.speed() < standing ||
            pacedFrames() > releaseAgainAt_ + longest) {
            brakes_ = false;
        } else {
            const Vec3 now = vehicle_.velocity();
            vehicle_.setVelocity({.x = now.x * slower, .y = now.y * slower, .z = now.z});
        }
    }

    Way way_ = Way::None;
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
};

AutoDrive drive;

constexpr Setting settings[] = {{"vehicle_auto_drive_speed", speed, speedNames, 1}};

constexpr auto driveNeeds =
    listOf<menu::natives::waypointIsSet, menu::natives::waypointPlace, menu::natives::pedSeat,
           menu::natives::pedDriveAround, menu::natives::pedDriveTo, menu::natives::pedDriveSpeed,
           menu::natives::vehicleForgetOrders, menu::natives::vehicleFreeControls, natives::pedClearTasks,
           Entity::velocityNeeds>;

constexpr Item items[] = {
    Action("Drive me there", [] { drive.start(); })
        .icon(icons::pin)
        .about("Set a waypoint first. Steering, L2, R2, R1 or Triangle gives you the wheel back.")
        .needs(needs<driveNeeds>),
    Action("Stop", [] { drive.stop("You drive again."); }).needs(needs<driveNeeds>),
    Choice("Speed", speed, speedNames).onChange([] { drive.changeSpeed(); }),
};

} // namespace

void stopAutoDrive() {
    drive.stop(nullptr);
}

constexpr Events driveEvents = {.playEnded = [] { drive = {}; }};

const Feature autoDriveFeature = {
    .settings = settings, .init = driveEvents.playEnded, .frame = [] { drive.update(); }, .events = &driveEvents};

const Page autoDrivePage = {.title = "Drive to the waypoint", .items = items};
