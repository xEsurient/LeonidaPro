#include "vehicle/fetch.hpp"

#include "common/common.hpp"
#include "teleport/place_search.hpp"
#include "vehicle/owned_cars.hpp"
#include "vehicle/vehicle.hpp"

using namespace ol;

namespace {

enum class Step : uint8_t {
    None,
    Going,     /* to the car */
    Finding,   /* the car, which comes into the world a moment later */
    Boarding,
    Returning, /* in the car */
    Leaving,   /* the car, as something went wrong */
    GoingHome, /* on foot */
};

constexpr const char *stepNames[] = {"off", "going", "finding it", "getting in", "returning", "getting out", "going home"};

struct Trip {
    Step step = Step::None;
    uint32_t since = 0; /* a paced frame */
    Entity player;      /* the character that began */
    Vec3 home;
    Vec3 parking; /* free room at home */
    uint32_t mark = 0;
    Vec3 place; /* of the car */
    Vehicle car;
    const char *trouble = nullptr; /* what to say at home */
    int32_t tries = 0;             /* to go home */
};

Trip trip;

void next(Step step) {
    trip.step = step;
    trip.since = pacedFrames();
    char text[64];
    log(TextWriter(text).append("fetch: ", stepNames[static_cast<int32_t>(step)]).text());
}

void end(const char *text) {
    trip = {};
    log("fetch: over");
    showHelp(text);
}

bool isLongerThan(uint32_t frames) {
    return pacedFrames() - trip.since > frames;
}

void goHome();

/* Without the car, which stays wherever it is. */
void giveUp(const char *trouble) {
    trip.trouble = trip.trouble != nullptr ? trip.trouble : trouble;
    log(trip.trouble);
    if (Player::current().vehicle()) {
        menu::natives::pedLeaveVehicle.call(Player::current(), 0, 0);
        next(Step::Leaving);
    } else {
        goHome();
    }
}

void goHome() {
    if (Player::teleport(trip.home, Arrival::OnFloor)) {
        trip.tries++;
        next(Step::GoingHome);
    }
}

/* The mark moves with the car, once that is in the world. */
void updateMark() {
    static owned::Marks marks;
    owned::readMarks(marks);
    for (const owned::Mark &mark : marks) {
        if (mark.number == trip.mark) {
            trip.place = mark.position;
        }
    }
}

/* Nobody else's car is taken, also when it stands close to theirs. One that belongs into a garage may stand at a mark too:
 * the game marks the places of a parking lot where it is, and has it in its list as in the garage. */
bool canBeTheirs(uintptr_t object) {
    static owned::Cars cars;
    const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(modelOf(object)));
    if (info == nullptr || !owned::readCars(cars)) {
        return false;
    }
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const owned::Car &car : cars) {
        if (car.nameKey != 0 && car.nameKey == info->textKey) {
            return true;
        }
    }
    return false;
}

Vehicle findCar() {
    constexpr float reach = 4.0F; /* metres */
    float closest = reach * reach;
    uintptr_t found = 0;
    for (const uintptr_t object : EntityList(EntityKind::Vehicle)) {
        const float distance = trip.place.distanceSquared(objectPosition(object));
        if (distance <= closest && canBeTheirs(object)) {
            closest = distance;
            found = object;
        }
    }
    return found != 0 ? Entity::of(found).asVehicle() : Vehicle();
}

/* For the log: whether something stood there that was not taken. */
void reportMissing() {
    float closest = 1e12F;
    uintptr_t nearest = 0;
    int32_t count = 0;
    for (const uintptr_t object : EntityList(EntityKind::Vehicle)) {
        const float distance = trip.place.distanceSquared(objectPosition(object));
        count++;
        if (distance < closest) {
            closest = distance;
            nearest = object;
        }
    }
    char text[160];
    TextWriter out(text);
    out.append("fetch: not at ").appendFixed(trip.place.x, 1).append(", ").appendFixed(trip.place.y, 1).append("; vehicles ", count);
    if (nearest != 0) {
        const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(modelOf(nearest)));
        out.append(", the nearest ").appendFixed(trip.place.distance(objectPosition(nearest)), 1);
        out.append(" m away: ", info ? info->englishName : "unknown", canBeTheirs(nearest) ? ", a model of theirs" : "");
    }
    log(text);
}

void lookForCar() {
    constexpr uint32_t settle = 20;   /* frames */
    constexpr uint32_t patience = 210;
    if (!isLongerThan(settle)) {
        return;
    }
    updateMark();
    if (const Vehicle car = findCar()) {
        if (!car.isSeatFree(seats::driver)) {
            giveUp("Somebody sits at the wheel of that car. It stays where it is.");
            return;
        }
        trip.car = car;
        if (const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(car.model()))) {
            owned::rememberSeen(trip.mark, info->textKey);
        }
        Player::current().enter(car);
        next(Step::Boarding);
    } else if (isLongerThan(patience)) {
        reportMissing();
        giveUp("The car was not there. You are back where you were.");
    }
}

void comeBack(const Player &player) {
    constexpr uint32_t patience = 150;
    if (player.vehicle() == trip.car) {
        if (Player::teleport(trip.parking, Arrival::OnFloor)) {
            next(Step::Returning);
        }
    } else if (!trip.car || isLongerThan(patience)) {
        giveUp("You could not get into the car. It stays where it is.");
    }
}

bool isNear(const Vec3 &place) {
    constexpr float reach = 60.0F; /* metres: it looks for free room */
    return (Player::current().position() - place).horizontalLength() < reach;
}

void arrive(const Player &player) {
    if (!isNear(trip.parking)) {
        giveUp("There was no way back with the car. It stays where it was.");
    } else if (player.vehicle() == trip.car) {
        end("Here it is.");
    } else {
        end("You are back, but not in the car. Look at the map for it.");
    }
}

void getOut(const Player &player) {
    constexpr uint32_t patience = 240;
    if (!player.vehicle()) {
        goHome();
    } else if (isLongerThan(patience)) {
        end("You could not get out of the car. Drive it back, or get out and teleport.");
    }
}

void arriveHome() {
    constexpr int32_t mostTries = 2;
    if (!isNear(trip.home) && trip.tries < mostTries) {
        goHome();
    } else {
        end(!isNear(trip.home) ? "The way back did not work. Use \"Teleport\" to go on."
            : trip.trouble     ? trip.trouble
                               : "You are back.");
    }
}

/* A mission or the police: neither is for a jump with a car. */
bool isInterrupted(const Player &player) {
    return isMissionOn() || player.wantedLevel() > 0;
}

void frame() {
    constexpr uint32_t seating = 130; /* frames, a bit longer than Player::enter() tries */
    const Player player = Player::current();
    if (trip.step == Step::None || Player::isTeleporting()) {
        return;
    }
    if (!player || !player.isAlive() || Entity(player) != trip.player) {
        trip = {}; /* the game puts them somewhere itself, or it is another character */
        log("fetch: the player is not the same any more");
        return;
    }
    const bool isOutward = trip.step == Step::Going || trip.step == Step::Finding || trip.step == Step::Boarding;
    if (isOutward && trip.trouble == nullptr && isInterrupted(player)) {
        trip.trouble = "A mission or the police came in between, so the car stays where it is.";
    }
    if (trip.step == Step::Boarding && trip.trouble != nullptr && player.vehicle() != trip.car && !isLongerThan(seating)) {
        return; /* until then the game may still put them into it, also from far away */
    }
    if (isOutward && trip.trouble != nullptr) {
        giveUp(trip.trouble);
        return;
    }
    switch (trip.step) {
    case Step::Going:
        if (isNear(trip.place)) {
            next(Step::Finding);
        } else {
            giveUp("The place of the car could not be reached. You are back where you were.");
        }
        break;
    case Step::Finding: lookForCar(); break;
    case Step::Boarding: comeBack(player); break;
    case Step::Returning: arrive(player); break;
    case Step::Leaving: getOut(player); break;
    case Step::GoingHome: arriveHome(); break;
    case Step::None: break;
    }
}

/* Whether the player stands under the open sky, on something solid. A car cannot come into a room. */
bool isOutside(const Vec3 &position) {
    constexpr float sky = 1000.0F;
    constexpr float feet = 2.0F; /* below the middle of a person */
    float height = 0.0F;
    return surfaceBelow({.x = position.x, .y = position.y, .z = sky}, height) && height < position.z &&
           height > position.z - feet;
}

void forget() {
    trip = {};
}

constexpr Events events = {.playEnded = forget};

} // namespace

namespace fetch {

bool isOn() {
    return trip.step != Step::None;
}

void cancel() {
    if (isOn() && trip.trouble == nullptr) {
        trip.trouble = "Stopped. The car stays where it is.";
        showHelp(trip.step == Step::Returning ? "You are on the way back already, with the car." : "Going back without the car.");
    }
}

void start(uint32_t mark, const Vec3 &place) {
    constexpr Vec3 beside = {.x = 3.0F};
    const Player player = Player::current();
    const Vec3 home = player.position(); /* before the teleport, which moves the player at once */
    Vec3 parking;
    if (isOn() || !player || !player.isAlive()) {
        return;
    }
    if (!areKnown(needs<tripNeeds>)) {
        showHelp("It is far away. Choose \"Go to it\", get in, then teleport back: it comes along.");
    } else if (isMissionOn()) {
        showHelp("Not during a mission.");
    } else if (player.wantedLevel() > 0) {
        showHelp("Not while the police look for you.");
    } else if (player.vehicle()) {
        showHelp("It is far away, so you go there to get it. Get out of your vehicle first.");
    } else if (!isOutside(home)) {
        showHelp("It is far away, so you go there to get it. Stand outside first, on the ground.");
    } else if (!findFreeSpace(VehicleModel::Granger, parking)) { /* one of the big ones */
        showHelp("There is no room for a car here. Go to a more open place.");
    } else if (Player::teleport(place + beside + places::standing, Arrival::OnFloor)) {
        trip = {.player = player, .home = home, .parking = parking, .mark = mark, .place = place};
        next(Step::Going);
        showHelp("Getting it for you: there, in, and back. Cross on it again stops that.");
    }
}

} // namespace fetch

/* "Turn everything off" and another version of the menu both wait until the player is back. */
const Feature fetchFeature = {
    .init = forget, .frame = frame, .events = &events, .isBusy = fetch::isOn, .stop = fetch::cancel};
