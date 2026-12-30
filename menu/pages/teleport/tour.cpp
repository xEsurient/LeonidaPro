#include "teleport/tour.hpp"

#include "common/common.hpp"
#include "teleport/check_marks.hpp"
#include "teleport/collecting.hpp"
#include "teleport/travel.hpp"

using namespace ol;

namespace places {

uint32_t tourList[1];
uint32_t tourNow[mostLists];
uint32_t tourLastId[1];
uint32_t tourIds[mostLists];

namespace {

struct TourPlace {
    int32_t list = -1;
    int32_t row = 0; /* from 1 */
};

TourPlace tourPlaceOf(uint32_t id) {
    const CatalogGroup *group = nullptr;
    for (int32_t i = 0; i < mostLists && (group = listAt(i)) != nullptr; i++) {
        for (const CatalogEntry &entry : group->entries) {
            if (entry.id == id) {
                return {.list = i, .row = static_cast<int32_t>(&entry - group->entries.begin()) + 1};
            }
        }
    }
    return {};
}

} // namespace

void rememberPlace(const CatalogEntry &entry) {
    const CatalogGroup *group = nullptr;
    for (int32_t i = 0; i < mostLists && (group = listAt(i)) != nullptr; i++) {
        if (&entry >= group->entries.begin() && &entry < group->entries.end()) {
            tourList[0] = static_cast<uint32_t>(i) + 1;
            tourNow[i] = static_cast<uint32_t>(&entry - group->entries.begin()) + 1;
            tourLastId[0] = tourIds[i] = static_cast<uint32_t>(entry.id) + 1;
            return;
        }
    }
}

void findTourPlaces() {
    static uint32_t rows[mostLists];
    static uint32_t ids[mostLists];
    const CatalogGroup *group = nullptr;
    __builtin_memset(rows, 0, sizeof rows);
    __builtin_memset(ids, 0, sizeof ids);
    for (int32_t i = 0; i < mostLists && (group = listAt(i)) != nullptr; i++) {
        const int32_t size = group->entries.size();
        const TourPlace place = tourIds[i] != 0 ? tourPlaceOf(tourIds[i] - 1) : TourPlace{};
        TourPlace found = place;
        if (place.row == 0 && tourNow[i] != 0) { /* saved up to 1.39.0, or the place is gone and the rest moved up */
            const auto row = static_cast<int32_t>(tourNow[i] <= static_cast<uint32_t>(size) ? tourNow[i] : size);
            found = {.list = i, .row = tourIds[i] != 0 ? row - 1 : row};
        }
        if (found.row > 0) {
            rows[found.list] = static_cast<uint32_t>(found.row);
            ids[found.list] = static_cast<uint32_t>(listAt(found.list)->entries[found.row - 1].id) + 1;
        }
    }
    __builtin_memcpy(tourNow, rows, sizeof rows);
    __builtin_memcpy(tourIds, ids, sizeof ids);
    const TourPlace last = tourLastId[0] != 0 ? tourPlaceOf(tourLastId[0] - 1) : TourPlace{};
    if (last.row != 0) {
        tourList[0] = static_cast<uint32_t>(last.list) + 1;
    }
}

const CatalogGroup *tourGroup() {
    const auto list = static_cast<int32_t>(tourList[0]) - 1;
    return list < mostLists ? listAt(list) : nullptr;
}

void writeTourList(TextWriter &out) {
    const CatalogGroup *const group = tourGroup();
    out.append(group == nullptr ? "None yet" : group->name);
}

namespace {

void changePlace(int32_t by) {
    const CatalogGroup *const group = tourGroup();
    if (group == nullptr) {
        showHelp("Go to any place in Places and collectibles first. Its list goes on from there.");
        return;
    }
    if (Player::isTeleporting()) {
        showHelp("Still on the way to the last place.");
        return;
    }
    markFinds();
    const int32_t size = group->entries.size();
    int32_t next = static_cast<int32_t>(tourNow[tourList[0] - 1]) + by;
    while (by != 0 && next >= 1 && next <= size && isSkipped(group->entries[next - 1])) {
        next += by;
    }
    if (next > size) {
        showHelp("That was the last one in this list.");
        return;
    }
    goTo(group->entries[next < 1 ? 0 : next - 1]);
}

void goToNextPlace() {
    changePlace(1);
}

void goToPlaceAgain() {
    changePlace(0);
}

void goToPreviousPlace() {
    changePlace(-1);
}

/* Also takes the mark away again. */
void markPlace() {
    const CatalogGroup *const group = tourGroup();
    const int32_t now = group != nullptr ? static_cast<int32_t>(tourNow[tourList[0] - 1]) - 1 : -1;
    if (group == nullptr || !group->entries.contains(now)) {
        showHelp("Go to a place first.");
        return;
    }
    const CatalogEntry &entry = group->entries[now];
    setDone(entry, !isDone(entry));
    showHelp(isDone(entry) ? "Marked as done." : "Not done any more.");
}

void startListAgain() {
    if (tourGroup() == nullptr) {
        showHelp("Go to any place in Places and collectibles first.");
        return;
    }
    tourNow[tourList[0] - 1] = 0;
    tourIds[tourList[0] - 1] = 0;
    showHelp("The next one is the first again.");
}

void writeTourPlace(TextWriter &out) {
    const CatalogGroup *const group = tourGroup();
    if (group == nullptr) {
        out.append("-");
        return;
    }
    const auto now = static_cast<int32_t>(tourNow[tourList[0] - 1]);
    out.append(now).append(" of ", group->entries.size());
    if (group->entries.contains(now - 1)) {
        out.append(": ", group->entries[now - 1].name);
    }
}

constexpr Item tourItems[] = {
    Info("List", writeTourList).about("The one that you last chose a place in. To take another one, go to a place in it under Places and collectibles."),
    Info("Reached", writeTourPlace),
    Action("Next place", goToNextPlace)
        .about("Pick up or scan what is there, then come back for the next one. Each list remembers how far you are.")
        .needs(needs<Player::teleportNeeds>),
    Action("This place again", goToPlaceAgain).needs(needs<Player::teleportNeeds>),
    Action("Previous place", goToPreviousPlace).needs(needs<Player::teleportNeeds>),
    Action("Mark this place", markPlace)
        .icon(icons::check)
        .about("Gives it a check mark, or takes it away. For things that the menu cannot see in the game's records."),
    Choice("Skip", skips, skipNames).about("What Next place leaves out, here and in the phone scans."),
    Action("Start this list over", startListAgain).about("Goes back to its first place. The check marks stay."),
    Submenu("Collect by itself", collectPage).about("The menu goes from place to place and holds the pick-up button."),
};

} // namespace

const Page tourPage = {.title = "Go through a list", .items = tourItems, .hasFixedRows = true};

} // namespace places
