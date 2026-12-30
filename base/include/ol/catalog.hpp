#pragma once

#include "ol/long_list.hpp"
#include "ol/menu.hpp"

/* Pages for a long list in groups, such as the vehicles: one page with the groups, and one for each
 * group with its entries and their pictures. */

namespace ol {

struct CatalogEntry {
    const char *name = "";
    uint64_t id = 0;
};

static_assert(sizeof(CatalogEntry) == 16, "the lists of the menu have many thousands of them");

struct CatalogGroup {
    const char *name = "";
    uint32_t icon = 0;
    List<const CatalogEntry> entries;
};

struct Catalog {
    static constexpr int32_t mostGroups = 51;
    static constexpr int32_t mostEntries = longList::mostRows; /* in one group */

    List<const CatalogGroup> groups;
    void (*choose)(const CatalogEntry &entry) = nullptr;
    const OffsetId *needs = nullptr;
    const Item *above = nullptr; /* one more item, above the groups */

    /* The game's own name for an entry in the player's language, or nullptr to show the name in the list. A note at
     * the end of that name, such as "(old)", stays behind the game's name. */
    const char *(*gameNameOf)(const CatalogEntry &entry) = nullptr;

    /* For lists that may get another order, or names that are there twice: quick access and the like then find an entry by
     * its id. The lower 32 bits have to be different within a group. */
    bool usesIds = false;

    /* More words that a search finds an entry by, such as who makes a car: see Item::foundBy. For one of several catalogs
     * with the same entries, so that such a search lists each of them once. Not a part of the entries, as there are many
     * thousands of them. */
    const char *(*foundByOf)(const CatalogEntry &entry) = nullptr;

    /* The picture of an entry, or nullptr when they have none. It gets the item, whose context<CatalogEntry>() is the
     * entry. Not a part of the entries, for the same reason. */
    Texture (*pictureOf)(const Item &item) = nullptr;

    /* What is shown under the menu while an entry is selected, or nullptr for nothing. */
    const char *(*aboutOf)(const CatalogEntry &entry) = nullptr;

    /* An icon in front of an entry, or 0 for none. */
    uint32_t (*iconOf)(const CatalogEntry &entry) = nullptr;

    /* Fills the page with the groups. Call it from the page's `opened`. */
    void open(Page &page) const;

    /* Fills the page with the entries of one group. */
    void openGroup(Page &page, int32_t group) const;
};

} // namespace ol
