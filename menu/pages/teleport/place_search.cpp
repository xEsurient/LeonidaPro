#include "teleport/place_search.hpp"

#include "common/common.hpp"
#include "teleport/place_counts.hpp"

using namespace ol;

namespace places {

static_assert(placeListCount <= mostLists);

namespace {

struct KindOfList {
    const char *name; /* of a section or of a list in it, which counts more */
    Kind kind;
};

constexpr KindOfList kindsOfLists[] = {
    {"Landmarks", Kind::Scan},
    {"Curiosities", Kind::Thing},
    {"Sculptures and Statues", Kind::Thing},
    {"Landmarks and Places", Kind::Scan},
    {"Street Art", Kind::Wall},
    {"Billboards and Murals", Kind::Wall},
    {"No Flusher Tags", Kind::Wall},
    {"Viewpoints", Kind::High},
    {"Base Jumps", Kind::High},
    {"Parachutes", Kind::High},
    {"Knife Flights", Kind::High},
    {"Under the Bridge Flights", Kind::High},
    {"Helipads", Kind::High},
    {"Banks", Kind::Building},
    {"Payday Loans", Kind::Building},
    {"Jewelry Stores", Kind::Building},
    {"Pawn Shops", Kind::Building},
    {"Shops and Garages", Kind::Building},
    {"Food and Drink", Kind::Building},
    {"World and Places", Kind::Building},
};

/* The scans are in the lists of places too, with the same numbers. */
bool isSamePlace(const ScanTarget &target, const CatalogEntry &entry) {
    constexpr float close = 0.1F;
    const Vec3 spot = spotOf(entry);
    return __builtin_fabsf(spot.x - target.x) < close && __builtin_fabsf(spot.y - target.y) < close;
}

} // namespace

const CatalogEntry *entryWithId(uint64_t id) {
    return findPlace([id](const CatalogEntry &entry) { return entry.id == id; });
}

const CatalogGroup *listAt(int32_t index) {
    for (const PlaceSection &section : placeSections) {
        if (index >= 0 && index < section.groups.size()) {
            return &section.groups[index];
        }
        index -= section.groups.size();
    }
    return nullptr;
}

float guessHeight(const Vec3 &spot) {
    float height = 0.0F;
    float nearest = 1e12F;
    eachPlace([&](const CatalogEntry &entry) {
        const Vec3 other = spotOf(entry);
        const float x = other.x - spot.x;
        const float y = other.y - spot.y;
        const float distance = (x * x) + (y * y);
        if (other.z > noHeight && distance < nearest) {
            nearest = distance;
            height = other.z;
        }
    });
    return height;
}

Kind kindOf(const CatalogEntry &entry) {
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            if (&entry < group.entries.begin() || &entry >= group.entries.end()) {
                continue;
            }
            const char *const names[] = {group.name, section.name};
            for (const char *name : names) {
                for (const KindOfList &list : kindsOfLists) {
                    if (sameText(name, list.name)) {
                        return list.kind;
                    }
                }
            }
        }
    }
    return Kind::Item;
}

bool isPickedUp(const CatalogEntry &entry) {
    constexpr float close = 0.1F;
    const Vec3 spot = spotOf(entry);
    return findPlace([&](const CatalogEntry &other) {
               const Vec3 place = spotOf(other);
               return &other != &entry && __builtin_fabsf(place.x - spot.x) < close &&
                      __builtin_fabsf(place.y - spot.y) < close && kindOf(other) == Kind::Item;
           }) != nullptr;
}

const CatalogEntry *entryOf(const ScanTarget &target) {
    return findPlace([&target](const CatalogEntry &entry) { return isSamePlace(target, entry); });
}

const ScanTarget *scanAt(const CatalogEntry &entry, bool &isLandmark) {
    isLandmark = true;
    for (const List<const ScanTarget> &list : scanLists) {
        for (const ScanTarget &target : list) {
            if (isSamePlace(target, entry)) {
                return &target;
            }
        }
        isLandmark = false; /* they are the first list */
    }
    return nullptr;
}

bool isArt(const ScanTarget &target) {
    constexpr int32_t artLists[] = {3, 5}; /* No Flusher tags and street art */
    for (const int32_t list : artLists) {
        for (const ScanTarget &art : scanLists[list]) {
            if (&art == &target) {
                return true;
            }
        }
    }
    return false;
}

} // namespace places
