#include "ol/catalog.hpp"

namespace ol {

namespace {

/* One catalog is open at a time, so all of them share these. */
const Catalog *current;
Item groupItems[Catalog::mostGroups + 1]; /* with the item above them */
char groupLabels[Catalog::mostGroups][64];
Page groupPages[Catalog::mostGroups];
size_t gameNamesLength;

/* The texts of the entries that are open: first their ids, then the names from the game, one after the other. */
constexpr int32_t idSize = 12;
constexpr int32_t idRoom = Catalog::mostEntries * idSize;
constexpr int32_t gameNameRoom = longList::textRoom - idRoom;
constexpr int32_t gameNameSize = 64;
static_assert(gameNameRoom >= Catalog::mostEntries * gameNameSize, "a full list has room for all of its names");

void choose(const Item &item) {
    current->choose(item.context<CatalogEntry>());
}

/* The items of a group, without the entries there is no room for. */
List<const Item> itemsOf(const CatalogGroup &group) {
    return {longList::rows, clamp(group.entries.size(), 0, Catalog::mostEntries)};
}

/* What stands in brackets at the end of a name, with the space before it. */
const char *noteOf(const char *name) {
    while (*name != '\0' && (name[0] != ' ' || name[1] != '(')) {
        name++;
    }
    return name;
}

/* Copied when it comes from the game, which may move its texts. */
const char *nameOf(const CatalogEntry &entry) {
    const char *const name = current->gameNameOf ? current->gameNameOf(entry) : nullptr;
    if (!name || gameNamesLength + gameNameSize > gameNameRoom) {
        return entry.name;
    }
    TextWriter copy(&longList::texts[idRoom + gameNamesLength], gameNameSize);
    copy.append(name, noteOf(entry.name));
    gameNamesLength += copy.length() + 1;
    return copy.text();
}

void writeEntries(const CatalogGroup &group) {
    longList::take(&current);
    gameNamesLength = 0;
    for (int32_t i = 0; i < itemsOf(group).size(); i++) {
        const CatalogEntry &entry = group.entries[i];
        Item &row = longList::rows[i];
        row = Action(nameOf(entry), choose).with(&entry).needs(current->needs);
        if (current->gameNameOf) {
            row = row.id(entry.name); /* the same in every language */
        }
        if (current->usesIds) {
            char *const id = &longList::texts[i * idSize];
            TextWriter(id, idSize).append("n", static_cast<uint32_t>(entry.id));
            row = row.id(id);
        }
        if (current->foundByOf) {
            row = row.foundBy(current->foundByOf(entry));
        }
        if (current->aboutOf) {
            row = row.about(current->aboutOf(entry));
        }
        const uint32_t icon = current->iconOf ? current->iconOf(entry) : 0;
        if (icon != 0) {
            row = row.mark(icon);
        }
    }
}

void openGroupPage(const Page &page) {
    writeEntries(current->groups[static_cast<int32_t>(&page - groupPages)]);
}

} // namespace

void Catalog::openGroup(Page &page, int32_t group) const {
    current = this;
    page.items = itemsOf(groups[group]);
    page.picture = pictureOf;
    writeEntries(groups[group]);
}

void Catalog::open(Page &page) const {
    current = this;
    int32_t used = 0;
    if (above) {
        groupItems[used++] = *above;
    }
    for (int32_t i = 0; i < groups.size() && i < mostGroups; i++) {
        const CatalogGroup &group = groups[i];
        TextWriter(groupLabels[i]).append(group.name, " (", group.entries.size(), ")");
        groupPages[i] = {
            .title = group.name,
            .items = itemsOf(group),
            .opened = openGroupPage,
            .picture = pictureOf,
            .keepsRows = true,
        };
        groupItems[used++] = Submenu(groupLabels[i], groupPages[i]).icon(group.icon);
    }
    page.items = {groupItems, used};
}

} // namespace ol
