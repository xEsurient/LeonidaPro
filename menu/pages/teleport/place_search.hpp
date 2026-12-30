#pragma once

#include "teleport/place_list.hpp"
#include "teleport/scan_list.hpp"

#include "ol/ol.hpp"

/* Looking through the lists of places. The code of the teleport page is in several files, which share the namespace. */

namespace places {

inline constexpr float noHeight = -1000.0F;
inline constexpr ol::Vec3 standing = {.z = 1.0F};
inline constexpr int32_t mostLists = 200; /* also in the saved file */
inline constexpr int32_t sectionsWithFinds = 5; /* the first ones, up to Crates and Containers */
inline constexpr int32_t allSections = 1000;

/* The first place for which `isIt` returns true, or nullptr. */
template <typename Test> const ol::CatalogEntry *findPlace(Test isIt, int32_t sections = allSections) {
    for (int32_t i = 0; i < sections && i < placeSections.size(); i++) {
        for (const ol::CatalogGroup &group : placeSections[i].groups) {
            for (const ol::CatalogEntry &entry : group.entries) {
                if (isIt(entry)) {
                    return &entry;
                }
            }
        }
    }
    return nullptr;
}

template <typename Visit> void eachPlace(Visit visit, int32_t sections = allSections) {
    (void)findPlace(
        [&visit](const ol::CatalogEntry &entry) {
            visit(entry);
            return false;
        },
        sections);
}

const ol::CatalogEntry *entryWithId(uint64_t id);

/* The lists of all sections, counted from 0. */
const ol::CatalogGroup *listAt(int32_t index);

/* The height of the nearest place that has one. Nine of ten are right within 21 m, which is enough to load the world. */
float guessHeight(const ol::Vec3 &spot);

/* What is at a place, which decides where to stand. */
enum class Kind : uint8_t {
    Scan,     /* looked at from some metres away */
    Thing,    /* the same, but small, so never from far away */
    Wall,     /* the same, but also in a street next to a house */
    Item,     /* something on a floor */
    Building, /* seen from its street */
    High,     /* on top */
};

Kind kindOf(const ol::CatalogEntry &entry);

/* Whether a list of things to pick up has it too, such as a magazine among the curiosities. */
bool isPickedUp(const ol::CatalogEntry &entry);

/* The place of a scan in the lists, or nullptr. */
const ol::CatalogEntry *entryOf(const ScanTarget &target);

/* What the phone can scan there, or nullptr. */
const ScanTarget *scanAt(const ol::CatalogEntry &entry, bool &isLandmark);

/* The game's own data has the exact place of these, also the height. */
bool isArt(const ScanTarget &target);

} // namespace places
