#include "people/people.hpp"

#include "common/common.hpp"
#include "common/fixed_list.hpp"

using namespace ol;

bool hasConvoy;
int32_t convoyCar;

/* Ordinary road cars with room for two in front. The first is the one the convoy always had. */
const char *const convoyCarNames[] = {"Granger", "Bison", "'98 Stanier", "'19 Buffalo", "Baller", nullptr};

namespace {

constexpr int32_t mostCars = 4;
constexpr int32_t ridersPerCar = 2;
constexpr float carLength = 12.0F; /* metres, with some room */
constexpr uint32_t often = 30;     /* paced frames */

/* The models of the names above, in their order. */
constexpr VehicleModel convoyCarModels[] = {VehicleModel::Granger, VehicleModel::Bison, VehicleModel::Stanier98,
                                            VehicleModel::Buffalo19, VehicleModel::Baller};
static_assert(count(convoyCarModels) == count(convoyCarNames) - 1);

/* Where the player drove, so that a car can be put on the road behind them. */
class Trail {
  public:
    struct Point {
        Vec3 position;
        Vec3 forward;
    };

    void follow(const Point &now) {
        constexpr float step = 10.0F; /* metres */
        constexpr float jump = 60.0F; /* a teleport */
        const float driven = points_.isEmpty() ? step : points_[points_.size() - 1].position.distance(now.position);
        if (driven > jump) {
            points_.clear();
        } else if (driven < step) {
            return;
        }
        if (points_.isFull()) {
            points_.remove(0);
        }
        points_.add(now);
    }

    /* The last place at least that far away, or nullptr when there is none yet. */
    [[nodiscard]] const Point *behind(const Vec3 &place, float distance) const {
        for (int32_t i = points_.size() - 1; i >= 0; i--) {
            if (points_[i].position.distance(place) >= distance) {
                return &points_[i];
            }
        }
        return nullptr;
    }

    void forget() { points_.clear(); }

  private:
    FixedList<Point, 16> points_;
};

Trail trail;

class Car {
  public:
    Car() = default;
    explicit Car(const Vehicle &vehicle) : vehicle_(vehicle) { vehicle.setInvincible(true); }

    [[nodiscard]] const Vehicle &vehicle() const { return vehicle_; }
    [[nodiscard]] bool isGivenUp() const { return isGivenUp_; }

    [[nodiscard]] bool has(const Person &guard) const { return riders_[0] == guard || riders_[1] == guard; }

    bool add(const Person &guard) {
        for (Person &rider : riders_) {
            if (!isGivenUp_ && !rider) {
                rider = guard;
                isUsed_ = isOrdered_ = false;
                hasHadDriver_ = true;
                return true;
            }
        }
        return false;
    }

    /* The dead stay in their seats, so a car without its driver is given up. */
    void check() {
        if (riders_[1] && !riders_[1].isAlive()) {
            riders_[1] = {};
        }
        if (!isGivenUp_ && hasHadDriver_ && (!riders_[0] || !riders_[0].isAlive())) {
            giveUp();
        }
    }

    void follow(const Vehicle &target, int32_t place) {
        if (isGivenUp_ || !riders_[0]) {
            return;
        }
        if (!isUsed_) {
            isUsed_ = true;
            for (const Person &rider : riders_) {
                if (rider) {
                    rider.stopFollowing(); /* or they get into the player's vehicle */
                }
            }
        }
        for (int32_t i = 0; i < ridersPerCar; i++) {
            if (riders_[i] && riders_[i].vehicle() != vehicle_) {
                riders_[i].enter(vehicle_, seats::driver + i);
                isOrdered_ = false;
            }
        }
        if (riders_[0].vehicle() == vehicle_) {
            drive(target, place);
            catchUp(target, place);
        }
    }

    /* The player is on foot: everybody gets out and comes along. */
    void stop() {
        if (!isUsed_) {
            return;
        }
        for (Person &rider : riders_) {
            if (!rider || !rider.isAlive()) {
                rider = {};
                continue;
            }
            if (rider.vehicle() == vehicle_) {
                menu::natives::pedLeaveVehicle.call(rider, 0, 0);
            }
            rider.followPlayer();
        }
        isUsed_ = isOrdered_ = false;
    }

    void giveUp() {
        isUsed_ = true; /* so that those who never got in follow again too */
        stop();
        riders_[0] = riders_[1] = {};
        vehicle_.setInvincible(false);
        isGivenUp_ = true;
        since_ = pacedFrames();
    }

    /* Whether everybody is out, or had the time for it, so that it can be taken away. */
    [[nodiscard]] bool isDone() const {
        constexpr uint32_t longest = 600;
        const bool isEmpty = vehicle_.isSeatFree(seats::driver) && vehicle_.isSeatFree(seats::passenger);
        return isGivenUp_ && (isEmpty || pacedFrames() - since_ > longest);
    }

  private:
    void drive(const Vehicle &target, int32_t place) {
        constexpr float speed = 40.0F;
        constexpr int32_t rules = 0x10003c; /* goes around others, and does not wait at lights */
        const int32_t distance = 10 * (place + 1);
        if (isOrdered_ && target == target_ && distance == distance_) {
            return;
        }
        isOrdered_ = true;
        target_ = target;
        distance_ = distance;
        movedAt_ = pacedFrames();
        menu::natives::pedDriverSkill.call(riders_[0], 1.0F);
        menu::natives::pedFollowVehicle.call(riders_[0], vehicle_, target, speed, rules, distance, 0);
    }

    /* Puts it on the road behind the player when it is stuck or lost. */
    void catchUp(const Vehicle &target, int32_t place) {
        constexpr float near = 50.0F; /* metres */
        constexpr float lost = 150.0F;
        constexpr float slow = 1.0F;
        constexpr uint32_t patience = 300;
        const float distance = vehicle_.distanceTo(target);
        if (distance < near || (distance < lost && vehicle_.speed() > slow)) {
            movedAt_ = pacedFrames();
        }
        if (pacedFrames() - movedAt_ < patience) {
            return;
        }
        if (const auto *const point =
                trail.behind(target.position(), near + (carLength * static_cast<float>(place)))) {
            vehicle_.setPosition(point->position);
            vehicle_.turnTo(point->forward);
            vehicle_.putOnGround();
            movedAt_ = pacedFrames();
            isOrdered_ = false;
        }
    }

    Vehicle vehicle_;
    Person riders_[ridersPerCar]; /* the first one drives */
    Vehicle target_;              /* of the last order */
    int32_t distance_ = 0;
    uint32_t movedAt_ = 0;
    uint32_t since_ = 0;
    bool isUsed_ = false; /* the riders belong in their seats */
    bool hasHadDriver_ = false;
    bool isOrdered_ = false;
    bool isGivenUp_ = false;
};

FixedList<Car, mostCars> cars;
bool isWaiting; /* for a new car */

void appeared(const Vehicle &vehicle, VehicleResult /*result*/) {
    if (!isWaiting) {
        return;
    }
    isWaiting = false;
    if (!vehicle) {
        hasConvoy = false;
        changeConvoy();
        showHelp("The game could not make a car for your bodyguards.");
    } else if (!hasConvoy || !cars.add(Car(vehicle))) {
        vehicle.remove();
    }
}

void requestCar(const Vehicle &target) {
    const float distance = carLength * static_cast<float>(cars.size() + 1);
    const auto *const point = trail.behind(target.position(), distance);
    if (point == nullptr) {
        return; /* once the player has driven a little, there is a free piece of road */
    }
    /* Only cars made from now on get the chosen model; the ones driving keep going as they are. */
    isWaiting = requestVehicle(
        {.model = convoyCarModels[convoyCar], .position = point->position, .forward = point->forward}, appeared);
}

bool isInCar(const Person &guard) {
    for (const Car &car : cars) {
        if (car.has(guard)) {
            return true;
        }
    }
    return false;
}

void giveSeat(const Person &guard, const Vehicle &target) {
    if (!guard || !guard.isAlive() || isInCar(guard)) {
        return;
    }
    for (Car &car : cars) {
        if (car.add(guard)) {
            return;
        }
    }
    if (!isWaiting && !cars.isFull()) {
        requestCar(target);
    }
}

/* Takes away the cars that nobody needs. One that the player took is theirs. */
void clean(const Vehicle &ofPlayer) {
    for (int32_t i = cars.size() - 1; i >= 0; i--) {
        Car &car = cars[i];
        car.check();
        if (!car.vehicle() || car.vehicle() == ofPlayer) {
            if (!car.isGivenUp()) {
                car.giveUp();
            }
            cars.remove(i);
        } else if (car.isDone()) {
            car.vehicle().remove();
            cars.remove(i);
        }
    }
}

} // namespace

void forgetConvoy() {
    trail.forget();
    cars.clear();
    isWaiting = false;
}

void removeConvoy() {
    const Vehicle ofPlayer = Player::current().vehicle();
    for (const Car &car : cars) {
        if (car.vehicle()) {
            car.vehicle().setInvincible(false);
            if (car.vehicle() != ofPlayer) {
                car.vehicle().remove();
            }
        }
    }
    forgetConvoy();
}

void changeConvoy() {
    trail.forget();
    if (hasConvoy) {
        isWaiting = false;
        return;
    }
    for (Car &car : cars) {
        if (!car.isGivenUp()) {
            car.giveUp();
        }
    }
}

bool isConvoyThere() {
    return !cars.isEmpty();
}

void updateConvoy(List<const Person> guards) {
    constexpr uint32_t trailFrames = 5;
    if (!hasConvoy && cars.isEmpty()) {
        return;
    }
    const Player player = Player::current();
    if (!player) {
        return;
    }
    const Vehicle vehicle = player.vehicle();
    const bool isDriving = vehicle && isForRoads(vehicle);
    if (isDriving && isEvery(trailFrames)) {
        trail.follow({.position = vehicle.position(), .forward = vehicle.forward().horizontal().normalized()});
    }
    if (!isEvery(often)) {
        return;
    }
    clean(vehicle);
    if (!hasConvoy) {
        return;
    }
    if (!isDriving) {
        for (Car &car : cars) {
            if (!car.isGivenUp()) {
                car.stop();
            }
        }
        return;
    }
    for (const Person &guard : guards) {
        giveSeat(guard, vehicle);
    }
    for (int32_t i = 0; i < cars.size(); i++) {
        cars[i].follow(vehicle, i);
    }
}
