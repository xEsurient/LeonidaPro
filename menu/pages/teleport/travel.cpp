#include "teleport/travel.hpp"

#include "common/common.hpp"
#include "teleport/check_marks.hpp"
#include "teleport/place_search.hpp"
#include "teleport/scanning.hpp"
#include "teleport/tour.hpp"

using namespace ol;

namespace places {

int32_t arrival;
MapMark placeMark;

namespace {

constexpr int32_t bestSpot = 0;
constexpr int32_t groundThere = 1;
constexpr int32_t onTop = 2;
constexpr int32_t exactlyThere = 3;

const ScanTarget *faced; /* looked at when the player is there, or nullptr */

uint32_t hintAt; /* the frame for the text some seconds after the arrival, or 0 */
const char *tip; /* that text, or nullptr when it is about a scan */

Arrival arrivalFor(Kind kind, bool hasHeight) {
    const bool isSeen = kind == Kind::Scan || kind == Kind::Thing || kind == Kind::Wall;
    if (arrival == onTop || (!hasHeight && kind == Kind::High)) {
        return Arrival::Ground;
    }
    if (arrival == groundThere) {
        return kind == Kind::Thing ? Arrival::NearView : isSeen ? Arrival::View : Arrival::Beside;
    }
    if (arrival == exactlyThere) {
        return hasHeight ? Arrival::OnFloor : Arrival::Inside;
    }
    if (hasHeight) {
        return isSeen ? Arrival::ViewOnFloor : Arrival::OnFloor;
    }
    return kind == Kind::Scan   ? Arrival::View
           : kind == Kind::Thing ? Arrival::NearView
           : kind == Kind::Item ? Arrival::Inside
                                : Arrival::Beside;
}

bool goToView(const ScanTarget &target) {
    const bool goes = go(target.view + standing, Arrival::OnFloor);
    if (goes) {
        faced = &target;
    }
    return goes;
}

/* The levers of the Vice City Portal are on the outer walls of the substations; the buttons are inside. */
bool isOnOuterWall(const CatalogEntry &entry) {
    constexpr uint64_t levers[] = {7946, 7947, 7950, 7951, 7952, 7953};
    for (const uint64_t lever : levers) {
        if (entry.id == lever) {
            return true;
        }
    }
    return false;
}

/* Where a thing has a way in that the player has to go alone. The game does not load what is behind it from outside. */
struct WayIn {
    uint64_t id;
    Vec3 door;
    Vec3 thing; /* gets a mark on the map */
    const char *text;
};

constexpr WayIn waysIn[] = {
    {5120, {.x = -5646.20F, .y = -1604.50F, .z = 15.40F}, {.x = -5716.38F, .y = -1559.57F, .z = -16.64F},
     "The Brainwasher 1922 is in the bunker below, at the dot on the map. The code of the hatch is 085355. The pistol is on "
     "the table by the TV in the room with the chair, but only after the brainwashing. Take it before you leave."},
    {3167, {.x = -4528.39F, .y = 2691.10F, .z = 4.32F}, {.x = -4556.30F, .y = 2717.70F, .z = -12.20F},
     "The Explorer's Knife is in the cave below, at the dot on the map. Take the diving gear in the shed, dive into the hole "
     "and follow the yellow rope to the tunnel with the STOP sign."},
};

const WayIn *wayTo(const CatalogEntry &entry) {
    for (const WayIn &way : waysIn) {
        if (way.id == entry.id) {
            return &way;
        }
    }
    return nullptr;
}

} // namespace

Arrival arrivalAtPoint() {
    return arrival == onTop          ? Arrival::Ground
           : arrival == exactlyThere ? Arrival::Inside
                                     : Arrival::Beside; /* the nearest point under the sky that is not a roof */
}

bool go(const Vec3 &place, Arrival how, Floor floor) {
    const bool goes = Player::teleport(place, how, floor);
    if (!goes) {
        showHelp("Still on the way to the last place.");
    }
    return goes;
}

bool goToTarget(const ScanTarget &target, bool isLandmark) {
    if (target.view.x != 0.0F) {
        return goToView(target);
    }
    if (isArt(target)) {
        return go({.x = target.x, .y = target.y, .z = target.z}, Arrival::ArtView);
    }
    const Vec3 place = {.x = target.x, .y = target.y, .z = target.z + standing.z};
    return go(place, target.isInside ? Arrival::Inside : isLandmark ? Arrival::View : Arrival::NearView);
}

void tellSoon(const char *text) {
    tip = text;
    hintAt = pacedFrames() | 1U;
}

void tellNothing() {
    hintAt = 0;
}

void goTo(const CatalogEntry &entry) {
    if (!Player::isTeleporting()) {
        leaveScanning(); /* or it would aim, and go on to its next one, from here */
        hintAt = tip != nullptr ? 0 : hintAt;
        tip = nullptr;
        rememberPlace(entry);
        startVisit(entry);
    }
    if (const WayIn *const way = wayTo(entry)) {
        if (go(way->door + standing, Arrival::OnFloor)) {
            placeMark.put(way->thing);
            tellSoon(way->text);
        }
        return;
    }
    Kind kind = kindOf(entry);
    bool isLandmark = false;
    const ScanTarget *const target = arrival == bestSpot ? scanAt(entry, isLandmark) : nullptr;
    if (target != nullptr) {
        placeMark.takeAway();
        goToTarget(*target, isLandmark);
        return;
    }
    if (kind == Kind::Thing && isPickedUp(entry)) {
        kind = Kind::Item;
    }
    Vec3 spot = spotOf(entry);
    const PlaceFloor floor = floorOf(entry);
    Arrival how = arrivalFor(kind, spot.z > noHeight);
    if (spot.z <= noHeight) {
        spot.z = guessHeight(spot);
    }
    if (floor == PlaceFloor::Roof && (arrival == bestSpot || (arrival == exactlyThere && how == Arrival::Inside))) {
        how = Arrival::Ground;
    }
    if (floor == PlaceFloor::Water) { /* the ground is the bottom of the sea */
        spot.z = 0.0F;
        how = Arrival::Exact;
    }
    if (floor == PlaceFloor::Beside && arrival == bestSpot) {
        how = Arrival::Beside;
    }
    if (how == Arrival::OnFloor && isOnOuterWall(entry)) {
        how = Arrival::Outside;
    }
    if (how == Arrival::Beside || floor == PlaceFloor::Water) {
        placeMark.put(spot);
    } else {
        placeMark.takeAway();
    }
    const Floor inside = floor == PlaceFloor::Second  ? Floor::Second
                         : floor == PlaceFloor::Third ? Floor::Third
                         : floor == PlaceFloor::Top   ? Floor::Top
                         : floor == PlaceFloor::Below ? Floor::Below
                                                      : Floor::Street;
    go(spot + standing, how, inside);
}

void updateArrival() {
    constexpr int32_t pause = 120;
    if (faced != nullptr && !Player::isTeleporting()) {
        const Player player = Player::current();
        if (!player.vehicle()) {
            player.turnTo(Vec3{.x = faced->x, .y = faced->y} - player.position());
        }
        faced = nullptr;
    }
    if (hintAt == 0) {
        return;
    }
    if (Player::isTeleporting()) {
        hintAt = pacedFrames() | 1U;
    } else if (static_cast<int32_t>(pacedFrames() - hintAt) > pause) { /* it may be 1 ahead */
        hintAt = 0;
        const ScanTarget *const target = scanTarget();
        if (tip != nullptr) {
            showHelp(tip);
            tip = nullptr;
        } else if (target != nullptr) {
            char text[320];
            TextWriter(text).append(target->name, ": scan ", target->what, ". ", target->hint);
            showHelp(text);
        }
    }
}

void forgetArrival() {
    hintAt = 0;
    tip = nullptr;
    faced = nullptr;
}

} // namespace places
