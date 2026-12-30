#include "teleport/places_page.hpp"

#include "common/common.hpp"
#include "common/double.hpp"
#include "teleport/check_marks.hpp"
#include "teleport/place_counts.hpp"
#include "teleport/place_search.hpp"
#include "teleport/place_weapons.hpp"
#include "teleport/travel.hpp"

using namespace ol;

namespace places {

namespace {

/* These pages stay as they are once they are made, so a search from any of them finds the places below it. */
constexpr int32_t mostSections = placeSectionCount;
static_assert(mostListsInSection <= Catalog::mostGroups && mostPlacesInList <= Catalog::mostEntries);
Catalog catalogs[mostSections];
Page sectionPages[mostSections];
Item sectionItems[mostSections];
Page listPages[mostLists];
Item listItems[mostLists];
char listLabels[mostLists][64];
int32_t sectionOf[mostLists];

void openList(const Page &page) {
    const auto list = static_cast<int32_t>(&page - listPages);
    const int32_t section = sectionOf[list];
    const auto first = static_cast<int32_t>(sectionPages[section].items.begin() - listItems);
    catalogs[section].openGroup(listPages[list], list - first);
}

/* A page with the parts of a long list, and the whole list as the first row. */
constexpr int32_t mostParts = placePartCount;
constexpr int32_t mostSplitLists = splitListCount;
Catalog partCatalog;
Page partPages[mostParts];
Page wholePages[mostSplitLists];
int32_t wholeListOf[mostSplitLists];
Item partItems[mostParts + mostSplitLists];
char partLabels[mostParts + mostSplitLists][64];

void openPart(const Page &page) {
    const auto part = static_cast<int32_t>(&page - partPages);
    partCatalog.openGroup(partPages[part], part);
}

/* A search leaves this page out, as it finds the same places in the parts. */
void openWhole(const Page &page) {
    const auto index = static_cast<int32_t>(&page - wholePages);
    const int32_t list = wholeListOf[index];
    const int32_t section = sectionOf[list];
    const auto first = static_cast<int32_t>(sectionPages[section].items.begin() - listItems);
    catalogs[section].openGroup(wholePages[index], list - first);
}

const char *writeCount(char (&text)[64], const char *name, const CatalogGroup &group) {
    TextWriter label(text);
    label.append(name, " (");
    if (const int32_t done = countDone(group); done > 0) {
        label.append(done).append(" of ");
    }
    return label.append(group.entries.size()).append(")").text();
}

const char *aboutMarks(int32_t linked, int32_t all) {
    return linked == 0 ? "The menu does not know the game's records for this list. You get a check mark when the game counts something "
                         "right where you are, or with Mark this place. An eye means that you have been there."
           : linked < all ? "The menu knows the game's records for some of these, and marks those by itself. The others get a check mark "
                            "when the game counts one where you are. An eye means that you have been there."
                          : "The game keeps a record of all of these, so the check marks come by themselves.";
}

/* The rows do not name the person who wants a vehicle, but their part does. */
const char *whoWants(const CatalogEntry &entry) {
    static const CatalogGroup *wanted;
    for (int32_t i = 0; wanted == nullptr && i < mostLists; i++) {
        const CatalogGroup *const group = listAt(i);
        if (group == nullptr) {
            return nullptr;
        }
        wanted = sameText(group->name, "Wanted Vehicles") ? group : nullptr;
    }
    if (wanted == nullptr || &entry < wanted->entries.begin() || &entry >= wanted->entries.end()) {
        return nullptr;
    }
    for (const CatalogGroup &part : placeParts) {
        if (&entry >= part.entries.begin() && &entry < part.entries.end()) {
            return part.name;
        }
    }
    return nullptr;
}

Texture pictureOf(const Item &item) {
    const PlaceWeapon *const found = weaponAt(item.context<CatalogEntry>());
    const WeaponInfo *const info = found != nullptr ? infoOf(found->weapon) : nullptr;
    Texture picture = info != nullptr ? info->picture : Texture{};
    picture.isOfUsual = info != nullptr && found->isSpecial;
    return picture;
}

const char *aboutPlace(const CatalogEntry &entry) {
    const PlaceWeapon *const found = weaponAt(entry);
    if (found == nullptr || !found->isSpecial) {
        return nullptr;
    }
    return showing::isRowShown ? "It has a special look. The picture shows the usual weapon of this kind. Stay on it, on foot, and "
                                 "somebody shows you the real one."
                               : "It has a special look. The picture shows the usual weapon of this kind.";
}

struct UsedParts {
    int32_t rows = 0;
    int32_t splitLists = 0;
};

/* Gives the page of a list its parts as rows. Leaves it alone when the list has none. */
void splitList(int32_t list, const CatalogGroup &group, UsedParts &used) {
    const int32_t first = used.rows;
    for (int32_t i = 0; i < placeParts.size() && i < mostParts; i++) {
        const CatalogGroup &part = placeParts[i];
        if (part.entries.begin() < group.entries.begin() || part.entries.begin() >= group.entries.end()) {
            continue;
        }
        if (used.rows == first) {
            if (used.splitLists == mostSplitLists) {
                return;
            }
            Page &whole = wholePages[used.splitLists];
            wholeListOf[used.splitLists++] = list;
            whole = {.title = group.name, .opened = openWhole};
            partItems[used.rows] = Submenu(writeCount(partLabels[used.rows], "All of them", group), whole).icon(group.icon);
            used.rows++;
        }
        partPages[i] = {.title = part.name, .opened = openPart, .keepsRows = true};
        partItems[used.rows] = Submenu(writeCount(partLabels[used.rows], part.name, part), partPages[i])
                                   .icon(group.icon)
                                   .about(aboutMarks(countLinked(part), part.entries.size()));
        used.rows++;
    }
    if (used.rows != first) {
        listPages[list] = {.title = group.name, .items = {&partItems[first], used.rows - first}};
    }
}

void openPlaces(const Page & /*page*/) {
    markFinds();
    int32_t sections = 0;
    int32_t lists = 0;
    UsedParts used;
    partCatalog = {.groups = placeParts,
                   .choose = goTo,
                   .needs = needs<Player::teleportNeeds>,
                   .usesIds = true,
                   .foundByOf = whoWants,
                   .pictureOf = pictureOf,
                   .aboutOf = aboutPlace,
                   .iconOf = doneIcon};
    for (const PlaceSection &section : placeSections) {
        if (sections == mostSections || lists + section.groups.size() > mostLists) {
            break;
        }
        catalogs[sections] = {.groups = section.groups,
                              .choose = goTo,
                              .needs = needs<Player::teleportNeeds>,
                              .usesIds = true,
                              .pictureOf = pictureOf,
                              .aboutOf = aboutPlace,
                              .iconOf = doneIcon};
        const int32_t first = lists;
        for (const CatalogGroup &group : section.groups) {
            writeCount(listLabels[lists], group.name, group);
            sectionOf[lists] = sections;
            listPages[lists] = {.title = group.name, .opened = openList, .keepsRows = true};
            splitList(lists, group, used);
            listItems[lists] = Submenu(listLabels[lists], listPages[lists])
                                   .icon(group.icon)
                                   .about(aboutMarks(countLinked(group), group.entries.size()));
            lists++;
        }
        sectionPages[sections] = {.title = section.name, .items = {&listItems[first], lists - first}};
        sectionItems[sections] = Submenu(section.name, sectionPages[sections]).icon(section.icon);
        sections++;
    }
    placesPage.items = {sectionItems, sections};
}

} // namespace

Page placesPage = {.title = "Places and collectibles", .opened = openPlaces, .keepsRows = true};

} // namespace places
