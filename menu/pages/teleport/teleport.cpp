#include "teleport/teleport.hpp"

#include "common/common.hpp"
#include "teleport/check_marks.hpp"
#include "teleport/collecting.hpp"
#include "teleport/finds.hpp"
#include "teleport/look_at_weapon.hpp"
#include "teleport/nearest_left.hpp"
#include "teleport/place_search.hpp"
#include "teleport/places_page.hpp"
#include "teleport/scanning.hpp"
#include "teleport/tour.hpp"
#include "teleport/travel.hpp"

using namespace ol;
using namespace places;

/* The page itself. What its rows open is in the other files here. */

namespace {

/* --- Bookmarks --------------------------------------------------------------------------------- */

constexpr int32_t slots = 5;
constexpr const char *slotNames[] = {"1", "2", "3", "4", "5", nullptr};
int32_t slot;
uint32_t bookmarks[slots * 3]; /* the bits of x, y and z, which the settings can keep; zeros are empty */

void saveBookmark() {
    const Vec3 place = Player::current().position();
    const float numbers[] = {place.x, place.y, place.z};
    for (int32_t i = 0; i < 3; i++) {
        bookmarks[(slot * 3) + i] = __builtin_bit_cast(uint32_t, numbers[i]);
    }
    showHelp("Place saved.");
}

bool readBookmark(Vec3 &out) {
    const uint32_t *const bits = &bookmarks[slot * 3];
    out = {.x = __builtin_bit_cast(float, bits[0]),
           .y = __builtin_bit_cast(float, bits[1]),
           .z = __builtin_bit_cast(float, bits[2])};
    return (bits[0] | bits[1] | bits[2]) != 0;
}

void useBookmark() {
    Vec3 place;
    if (readBookmark(place)) {
        leaveScanning();
        go(place, Arrival::Exact);
    } else {
        showHelp("Nothing is saved here yet.");
    }
}

void writeBookmark(TextWriter &out) {
    Vec3 place;
    if (readBookmark(place)) {
        out.appendFixed(place.x, 0).append(", ").appendFixed(place.y, 0);
    } else {
        out.append("Empty");
    }
}

/* --- Nearby ------------------------------------------------------------------------------------ */

void goToWaypoint() {
    if (!menu::natives::waypointIsSet.call<bool>()) {
        showHelp("Set a waypoint on the map first.");
        return;
    }
    Vec3 place;
    if (!readWaypoint(place)) {
        showHelp("The game did not say where the waypoint is.");
        return;
    }
    leaveScanning();
    go({.x = place.x, .y = place.y, .z = guessHeight(place)}, arrivalAtPoint());
}

void goAhead() {
    constexpr float distance = 25.0F;
    const Player player = Player::current();
    go(alongGround(player.position(), player.forward().horizontal().normalized() * distance) + Vec3{.z = 1.0F},
       Arrival::Exact);
}

void goBackAgain() {
    if (Player::isTeleporting()) {
        showHelp("Still on the way to the last place.");
    } else if (!Player::teleportBack()) {
        showHelp("You have not teleported yet.");
    }
}

void goUp() {
    constexpr float distance = 50.0F;
    const Player player = Player::current();
    const Vehicle vehicle = player.vehicle();
    const Entity moved = vehicle ? Entity(vehicle) : Entity(player);
    moved.setPosition(moved.position() + Vec3{.z = distance});
}

void goToLastVehicle() {
    const Player player = Player::current();
    const Vehicle vehicle = player.lastVehicle();
    if (!vehicle) {
        showHelp("You have not used a vehicle yet, or it is gone.");
    } else if (vehicle.isSeatFree(seats::driver)) {
        player.enter(vehicle);
    } else {
        go(vehicle.position() + Vec3{.z = 2.0F}, Arrival::OnFloor);
    }
}

void writePosition(TextWriter &out) {
    const Vec3 place = Player::current().position();
    out.appendFixed(place.x, 1).append(", ").appendFixed(place.y, 1).append(", ").appendFixed(place.z, 1);
}

constexpr Item bookmarkItems[] = {
    Choice("Place", slot, slotNames).withoutPosition(),
    Info("Saved", writeBookmark),
    Action("Go there", useBookmark).needs(needs<Player::teleportNeeds>),
    Action("Save where I am", saveBookmark).about("Replaces what is in this place."),
};
constexpr Page bookmarksPage = {.title = "My places", .items = bookmarkItems, .hasFixedRows = true};

constexpr Item items[] = {
    Action("To the waypoint", goToWaypoint)
        .icon(icons::pin)
        .about("Set one on the map first. In a vehicle, it comes along. \"Where to land\" also counts here.")
        .needs(needs<Player::teleportNeeds, menu::natives::waypointIsSet, menu::natives::waypointPlace>),
    Action("Back to where I was", goBackAgain)
        .icon(icons::clock)
        .about("To where you were before the last teleport. Again, and you are back here.")
        .needs(needs<Player::teleportNeeds>),
    Action("To my last vehicle", goToLastVehicle).icon(icons::car).needs(needs<Player::teleportNeeds, Person::enterNeeds>),
    Action("25 m ahead", goAhead).icon(icons::crosshair).about("Also through walls.").needs(needs<Player::teleportNeeds>),
    Action("50 m up", goUp).icon(icons::helicopter).about("Straight up from where you stand.").needs(needs<natives::entityMove>),
    Section("Places"),
    Submenu("Places and collectibles", placesPage).icon(icons::raceFlag).about("Over 10,000 places in lists. Choose one to go there."),
    Submenu("My places", bookmarksPage).icon(icons::star).about("Five places that you save yourself."),
    Choice("Where to land", arrival, arrivalNames)
        .icon(icons::arrowDown)
        .about("For places and the waypoint. The best spot is the right floor, in front of what there is to see, or the nearest free "
               "point beside a building. Exactly there also goes inside."),
    Section("Where you are"),
    Info("Position", writePosition).icon(icons::pin),
};

/* --- The feature ------------------------------------------------------------------------------------ */

void init() {
    forgetCollecting();
    resetScanning();
    forgetVisit();
    nearest = {};
    NearestLeft::isOn = false;
    resetFindWatch();
    dropWrongMarks();
    findTourPlaces();
}

void frame() {
    watchFinds(markFound);
    updateVisit();
    nearest.update();
    collect();
    scan();
    updateArrival();
}

constexpr Setting settings[] = {
    {"teleport_arrival", arrival, arrivalNames, 0},
    {"teleport_scan_kind", scanKind, scanNames, 0},
    {"teleport_scans", scanNow},
    {"teleport_scan_wait", scanWait, waitNames, 0},
    {"teleport_phone_button", phoneButton, phoneNames, 0},
    {"teleport_pick_up_button", pickUpButton, buttonNames, 0},
    {"teleport_collect_amount", amount, amountNames, 0},
    {"teleport_list", tourList},
    {"teleport_list_places", tourNow},
    {"teleport_last_id", tourLastId},
    {"teleport_list_ids", tourIds},
    {"teleport_done", doneBits},
    {"teleport_visited", visitedBits},
    {"teleport_mark_version", markVersion},
    {"teleport_skips", skips, skipNames, 1},
    {"teleport_nearest_of", NearestLeft::which, nearestNames, 0},
    {"teleport_slot", slot, slotNames, 0},
    {"teleport_bookmarks", bookmarks},
};

/* Another save may be loaded, so nothing goes on there and the game's number of the mark means nothing any more. No natives:
 * the old world may be gone. */
constexpr Events teleportEvents = {.playEnded = [] {
    forgetCollecting();
    leaveScanning();
    forgetArrival();
    forgetVisit();
    placeMark.forget();
    nearest.forget();
}};

} // namespace

bool readWaypoint(Vec3 &out) {
    constexpr float edge = 20'000.0F; /* far outside the map */
    out = menu::natives::waypointPlace.call<Vec3>(); /* only x and y */
    const bool isOnMap = out.x > -edge && out.x < edge && out.y > -edge && out.y < edge; /* not for a NaN */
    return isOnMap && (out.x != 0.0F || out.y != 0.0F);
}

const Feature teleportFeature = {.settings = settings, .init = init, .frame = frame, .events = &teleportEvents,
                                 .stop = stopTeleportHelpers};

const Page teleportPage = {.title = "Teleport", .items = items};

void stopTeleportHelpers() {
    dropCollecting();
    leaveScanning();
    tellNothing();
    placeMark.takeAway();
    nearest.stop();
}

void goToPlace(uint64_t id) {
    if (const CatalogEntry *const entry = entryWithId(id)) {
        goTo(*entry);
    }
}

bool goToSpot(const Vec3 &spot) {
    return go(spot + standing, Arrival::OnFloor);
}

void markSpot(const Vec3 &spot) {
    placeMark.put(spot);
}

void unmarkSpot() {
    placeMark.takeAway();
}
