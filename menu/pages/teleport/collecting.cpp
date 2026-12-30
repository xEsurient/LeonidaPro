#include "teleport/collecting.hpp"

#include "common/common.hpp"
#include "teleport/place_search.hpp"
#include "teleport/scanning.hpp"
#include "teleport/tour.hpp"
#include "teleport/travel.hpp"

using namespace ol;

namespace places {

int32_t pickUpButton;
int32_t amount;

namespace {

constexpr uint32_t pickUpButtons[] = {buttons::square, buttons::triangle, buttons::cross,
                                      buttons::circle, buttons::l1,       buttons::padRight};

constexpr int32_t amounts[] = {3, 10, 100'000};

enum class Step : uint8_t { Off, Closing, Travel, Arrive, Press, Pause };

struct Collector {
    Step step = Step::Off;
    int32_t frames = 0; /* 30 a second, in this step; those in which the player is in control */
    int32_t tries = 0;
    int32_t visited = 0;
    int32_t missed = 0;
} collector;
uint32_t stoppedAt; /* the frame in which a button stopped it, or 0 */

void setStep(Step step) {
    collector.step = step;
    collector.frames = 0;
}

/* Whether the things in it lie around and can be picked up. */
bool canCollect(const CatalogGroup &group) {
    constexpr const char *sectionsWithThings[] = {"Collecting", "Collectible Cards", "Loot and Weapons",
                                                  "Crates and Containers"}; /* not Easter Eggs */
    constexpr const char *others[] = {"Found Vehicles", "Standout Vehicles", "Shipwrecks",
                                      "Cemeteries",     "Playlists",         "Meditation Spots"};
    for (const char *name : others) {
        if (sameText(group.name, name)) {
            return false;
        }
    }
    for (const PlaceSection &section : placeSections) {
        bool isIn = false;
        for (const char *name : sectionsWithThings) {
            isIn = isIn || sameText(section.name, name);
        }
        if (isIn && &group >= section.groups.begin() && &group < section.groups.end()) {
            return group.entries.size() > 0 && kindOf(group.entries[0]) == Kind::Item;
        }
    }
    return false;
}

void stopCollecting(const char *why) {
    char text[160];
    TextWriter(text).append(why, " Went to ", collector.visited).append(", could not reach ", collector.missed).append(".");
    showHelp(text);
    log(text);
    collector = {};
}

/* On the quick wheel or a hotkey, the first button of those already stopped it. Then the row must not start it again. */
bool wasJustStopped() {
    constexpr int32_t shortly = 90;
    const bool isRecent = stoppedAt != 0 && static_cast<int32_t>(pacedFrames() - stoppedAt) < shortly; /* it may be 1 ahead */
    stoppedAt = 0;
    return isRecent && !isMenuOpen();
}

void collectList() {
    const CatalogGroup *const group = tourGroup();
    if (collector.step != Step::Off) {
        stopCollecting("Stopped.");
        return;
    }
    if (wasJustStopped()) {
        showHelp("Stopped.");
        return;
    }
    if (group == nullptr) {
        showHelp("Go to any place in Places and collectibles first. Its list is the one that is collected.");
        return;
    }
    if (!canCollect(*group)) {
        showHelp("There is nothing to pick up in this list. Choose one such as Cocaine Flamingos.");
        return;
    }
    if (static_cast<int32_t>(tourNow[tourList[0] - 1]) >= group->entries.size()) {
        showHelp("You are at the end of this list. Choose Start this list over first.");
        return;
    }
    collector = {};
    leaveScanning();
    setStep(Step::Closing);
    showHelp(isMenuOpen() ? "Close the menu to start. Any button stops it." : "Starting. Any button stops it.");
}

/* One metre next to the thing and looking at it, for when it cannot be picked up from where the player landed. */
void stepAside(const Vec3 &spot, int32_t tries) {
    const Vec3 way = tries % 2 == 0 ? Vec3{.x = 1.0F} : Vec3{.y = -1.0F};
    const Player player = Player::current();
    const Vec3 from = {.x = spot.x, .y = spot.y, .z = player.position().z};
    player.setPosition(from + way);
    player.turnTo(way * -1.0F);
}

constexpr Item collectItems[] = {
    Info("List", writeTourList).about("The one that you last chose a place in."),
    Action("Start or stop", collectList)
        .about("Goes to each place that is left, holds the pick-up button, and goes on. Any button stops it.")
        .needs(needs<Player::teleportNeeds>),
    Choice("Pick-up button", pickUpButton, buttonNames).about("The one the game shows when you stand at one."),
    Choice("How many", amount, amountNames).about("Try 3 first, and save your game before."),
};

} // namespace

void collect() {
    constexpr int32_t second = 30;
    constexpr int32_t loading = 2 * second; /* for the thing to appear */
    constexpr int32_t holding = second;
    constexpr int32_t pressing = 2 * second; /* with the time after it */
    constexpr int32_t mostTries = 3;
    constexpr float reach = 15.0F;
    if (collector.step == Step::Off) {
        return;
    }
    const CatalogGroup *const group = tourGroup();
    const Player player = Player::current();
    if (group == nullptr || !player.isAlive()) {
        stopCollecting("Stopped.");
        return;
    }
    if (isMenuOpen()) {
        if (collector.step != Step::Closing) {
            stopCollecting("Stopped.");
        }
        return;
    }
    collector.frames += hasPaceAdvanced() ? 1 : 0;
    if (collector.step == Step::Closing) {
        if (collector.frames > second && padInput().held == 0) {
            setStep(Step::Travel);
        }
        return;
    }
    if (padInput().pressed != 0) {
        stopCollecting("Stopped.");
        stoppedAt = pacedFrames() | 1U;
        return;
    }
    if (Player::isTeleporting()) {
        collector.frames = 0;
        return;
    }
    const auto now = static_cast<int32_t>(tourNow[tourList[0] - 1]);
    const Vec3 spot = group->entries.contains(now - 1) ? spotOf(group->entries[now - 1]) : Vec3{};
    switch (collector.step) {
    case Step::Travel:
        if (now >= group->entries.size() || collector.visited + collector.missed >= amounts[amount]) {
            stopCollecting(now >= group->entries.size() ? "The list is done." : "Done.");
        } else if (player.vehicle()) {
            stopCollecting("Get out of the vehicle first.");
        } else {
            goTo(group->entries[now]);
            collector.tries = 0;
            setStep(Step::Arrive);
        }
        break;
    case Step::Arrive:
        if (collector.frames < loading) {
            break;
        }
        if ((player.position() - spot).horizontalLength() > reach) {
            collector.missed++;
            setStep(Step::Pause);
        } else {
            setStep(Step::Press);
        }
        break;
    case Step::Press:
        if (collector.frames <= holding) {
            pretendButtons(pickUpButtons[pickUpButton]);
        } else if (collector.frames > pressing) {
            collector.tries++;
            if (collector.tries < mostTries) {
                stepAside(spot, collector.tries);
                setStep(Step::Press);
            } else {
                collector.visited++;
                setStep(Step::Pause);
            }
        }
        break;
    case Step::Pause:
        if (collector.frames > second) {
            setStep(Step::Travel);
        }
        break;
    case Step::Off:
    case Step::Closing:
        break;
    }
}

void endCollecting() {
    if (collector.step != Step::Off) {
        stopCollecting("Stopped.");
    }
}

void dropCollecting() {
    collector = {};
}

void forgetCollecting() {
    collector = {};
    stoppedAt = 0;
}

const Page collectPage = {.title = "Collect by itself", .items = collectItems, .hasFixedRows = true};

} // namespace places
