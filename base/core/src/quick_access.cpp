#include "core/shortcuts.hpp"

namespace ol {

namespace {

constexpr int32_t mostRows = 40;
char saved[4096];
RowPaths paths(saved, mostRows);
bool wasStarted; /* so that the first rows do not come back after the player took them off */

RowCopy copies[mostRows];
Item items[mostRows];

constexpr Setting settings[] = {
    {"quick_access", saved},
    {"quick_access_started", wasStarted, false},
};

int32_t placeOf(const Item &item) {
    return static_cast<int32_t>(&item - items);
}

void fillPage(const Page & /*page*/) {
    const int32_t size = paths.size();
    for (int32_t i = 0; i < size; i++) {
        copies[i].update(paths.at(i));
        items[i] = copies[i].item;
    }
    if (size == 0) {
        items[0] = Info("Triangle on any row adds it here", nullptr);
    }
    quickAccessPage.items = {items, size > 0 ? size : 1};
}

} // namespace

const Feature quickAccessFeature = {.settings = settings, .switches = Switches::Stay};

Page quickAccessPage = {
    .title = "Quick access",
    .opened = fillPage,
    .picture =
        [](const Item &item) { return placeOf(item) < paths.size() ? copies[placeOf(item)].picture : Texture{}; },
};

void startQuickAccessWith(List<const char *const> first) {
    if (wasStarted) {
        return;
    }
    wasStarted = true;
    for (const char *path : first) {
        if (path && paths.find(RowPath(path)) < 0) {
            paths.add(RowPath(path));
        }
    }
}

RowPaths &quickAccessPaths() {
    return paths;
}

RowPath quickAccessPathOf(const Item &item) {
    const int32_t place = placeOf(item);
    return place < paths.size() ? copies[place].path : RowPath();
}

/* A page that only looks up values is not opened again, as the player may be changing one of them. */
PageRow openQuickAccessRow(const Item &item) {
    const int32_t place = placeOf(item);
    if (place >= paths.size() || !copies[place].isThere) {
        return {.page = &quickAccessPage, .item = &item};
    }
    if (copies[place].own.item) {
        return copies[place].own;
    }
    const OpenedRow found = openRow(copies[place].path);
    return found ? PageRow{.page = found.on.page, .item = found.item}
                 : PageRow{.page = &quickAccessPage, .item = &item};
}

} // namespace ol
