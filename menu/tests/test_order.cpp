#include "check.hpp"
#include "core/moved_rows.hpp"
#include "core/page_tree.hpp"
#include "core/pins.hpp"
#include "core/row_id.hpp"
#include "core/row_path.hpp"
#include "core/shortcuts.hpp"
#include "core/wheel.hpp"
#include "game.hpp"
#include "old_rows.hpp"
#include "old_settings.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace ol;

/* The order of the menu: what is on which page. */

namespace {

struct Row {
    std::string path, label, about, page;
    ItemKind kind;
    const Item *item;
    const void *value; /* the variable or the page behind it */
    int32_t depth;
    bool isListed; /* one of a list that is filled when it is opened */
};

const char *nameOf(ItemKind kind) {
    constexpr const char *names[] = {"heading", "action", "on/off", "number", "number", "choice", "page", "info"};
    return names[static_cast<int32_t>(kind)];
}

const void *valueOf(const Item &item) {
    switch (item.kind()) {
    case ItemKind::Toggle: return &item.toggle();
    case ItemKind::Number: return item.number().value;
    case ItemKind::Decimal: return item.decimal().value;
    case ItemKind::Choice: return item.choice().index;
    case ItemKind::Submenu: return &item.page();
    default: return nullptr;
    }
}

// NOLINTNEXTLINE(misc-no-recursion): not into a page that is on the way already
void walk(const Page &page, const std::string &path, std::vector<const Page *> way, bool isListed, std::vector<Row> &rows) {
    openUnseen(page);
    isListed = isListed || (page.opened && !page.hasFixedRows);
    way.push_back(&page);
    struct Below {
        size_t row;
        const Page *page;
    };
    std::vector<Row> here;
    for (const Item &item : page.items) {
        char id[rowIdCapacity] = {};
        if (item.kind() != ItemKind::Section) {
            TextWriter out(id);
            writeRowId(out, page, item);
        }
        here.push_back({path.empty() ? id : path + "/" + id, item.label(), item.explanation() ? item.explanation() : "", page.title,
                        item.kind(), &item, valueOf(item), static_cast<int32_t>(way.size()) - 1, isListed});
    }
    for (const Row &row : here) {
        rows.push_back(row);
        if (row.kind != ItemKind::Submenu || way.size() > 6) {
            continue;
        }
        const Page &below = *static_cast<const Page *>(row.value);
        bool isOnWay = false;
        for (const Page *each : way) {
            isOnWay = isOnWay || each == &below;
        }
        if (!isOnWay) {
            openUnseen(page);
            walk(below, row.path, way, isListed, rows);
        }
    }
}

std::vector<Row> allRows() {
    std::vector<Row> rows;
    walk(menuDefinition.firstPage, "", {}, false, rows);
    return rows;
}

} // namespace

/* MENU_TREE=<file> writes every row with its page, kind, id and explanation. */
TEST(theTreeIsWritten) {
    const char *const name = std::getenv("MENU_TREE");
    if (!name) {
        return;
    }
    test::start();
    test::putRest(needs<menu::natives::pedInfiniteAmmo, menu::natives::vehicleTracker>);
    test::frames(3);
    std::FILE *const file = std::fopen(name, "w");
    for (const Row &row : allRows()) {
        std::fprintf(file, "%d\t%s\t%s\t%s\t%s\t%s\t%d\n", row.depth, nameOf(row.kind), row.path.c_str(), row.label.c_str(), row.about.c_str(),
                     row.page.c_str(), row.isListed ? 1 : 0);
    }
    std::fclose(file);
}

namespace {

/* What rows of an older version are called now. All others have the name that they had. */
constexpr SavedRow renamed[] = {
    {"Aimbot and recoil", "Aimbot"},
    {"Look at a unique weapon (test)", "Look at a unique weapon"},
    {"Contacts & strangers", "Contacts and strangers"},
    {"Races & challenges", "Races and challenges"},
    {"Gold medals", "Gold medals at the shooting ranges"},
    {"Display and sound", "Display"},
    {"Recover last spawn", "Bring the last one I got"},
    {"Spawn with tracker", "Leave the tracker on"},
    {"Spawn saved car", "Get the vehicle in this slot"},
    {"Save current car here", "Save my vehicle in this slot"},
    {"Rename saved vehicle", "Give it a name"},
    {"Max visible options", "Most rows at once"},
    {"Anchor", "Side of the screen"},
    {"Horizontal offset", "Move left or right"},
    {"Vertical offset", "Move up or down"},
    {"Main color", "Main colour"},
    {"Second color", "Second colour"},
};

/* Pages that are gone, as their rows are on the page above them now. Nobody has more of such a page than the page itself. */
constexpr SavedRow gonePages[] = {
    {"world/doors_safes_and_map", "World"},
    {"chaos/chaos_toys", "Chaos"},
    {"camera/field_of_view_and_first_person", "Camera"},
};

std::string nameNow(const char *path, const char *label) {
    for (const SavedRow &gone : gonePages) {
        if (std::string(gone.path) == path) {
            return gone.label;
        }
    }
    for (const SavedRow &each : renamed) {
        if (std::string(each.path) == label) {
            return each.label;
        }
    }
    return label;
}

} // namespace

/* Quick access, hotkeys, the quick wheel and pinned rows find each of them, and the right one of those with the same name. */
TEST(everySavedRowIsFoundInTheNewOrder) {
    test::start();
    test::putRest(needs<menu::natives::pedInfiniteAmmo, menu::natives::vehicleTracker>);
    test::frame();
    int32_t moved = 0;
    for (const SavedRow &old : savedRows) {
        const RowPath path = currentPathOf(RowPath(old.path));
        const OpenedRow now = openRow(path);
        moved += path == RowPath(old.path) ? 0 : 1;
        const std::string label = now ? now.item->label() : "nothing";
        CHECK_EQUAL(std::string(old.path) + ": " + label, std::string(old.path) + ": " + nameNow(old.path, old.label));
        CHECK(currentPathOf(path) == path); /* it stays there after the next load */
    }
    std::printf("    %d saved rows, %d of them in another place\n", static_cast<int32_t>(std::size(savedRows)), moved);
}

TEST(thePlayerPageStartsWithTheRelationship) {
    test::start();
    test::frame();
    std::vector<std::string> labels;
    for (const Row &row : allRows()) {
        if (row.page == "Player" && row.depth == 1) {
            labels.push_back(row.label);
        }
    }
    CHECK(labels.size() > 4);
    labels.resize(4);
    CHECK(labels == std::vector<std::string>({"Lucia and Jason", "Fitness and relationship", "Health", "God mode"}));
    test::openMenu();
    CHECK(test::choose("Player"));
    test::press(buttons::cross); /* the cursor is on the first row */
    CHECK(test::shows("Criminal profile"));
}

namespace {

std::map<std::string, std::string> linesOf(const std::string &file) {
    std::map<std::string, std::string> lines;
    std::istringstream in(file);
    for (std::string line; std::getline(in, line);) {
        const size_t middle = line.find('=');
        lines[line.substr(0, middle)] = line.substr(middle + 1);
    }
    return lines;
}

/* A path that is saved now, by the one of 1.51.5. */
void checkPath(const std::string &before, const RowPath &now) {
    CHECK_EQUAL(std::string(currentPathOf(RowPath(before.c_str())).text), std::string(now.text));
    CHECK(static_cast<bool>(openRow(now)));
}

} // namespace

TEST(aSettingsFileOf1515KeepsAllItHas) {
    test::start(oldSettings);
    test::putRest(needs<menu::natives::pedInfiniteAmmo, menu::natives::vehicleTracker>);
    test::frames(3);
    const std::map<std::string, std::string> before = linesOf(oldSettings);
    const auto checkAll = [&](const char *key, const RowPaths &paths, int32_t lost) {
        std::istringstream in(before.at(key));
        int32_t count = 0;
        for (std::string path; std::getline(in, path, '|');) {
            CHECK(paths.find(currentPathOf(RowPath(path.c_str()))) >= 0);
            count++;
        }
        CHECK_EQUAL(paths.size(), count - lost);
        for (int32_t i = 0; i < paths.size(); i++) {
            CHECK(static_cast<bool>(openRow(paths.at(i))));
        }
    };
    checkAll("quick_access", quickAccessPaths(), 0);
    checkAll("quick_wheel_rows", wheelPaths(), 0);
    checkAll("pinned_rows", pinnedPaths(), 0);
    const char *const buttonKeys[] = {"up", "down", "left", "right", "l1", "l2", "cross", "circle", "square", "triangle"};
    for (int32_t i = 0; i < static_cast<int32_t>(std::size(buttonKeys)); i++) {
        checkPath(before.at(std::string("hotkey_r1_") + buttonKeys[i]), hotkeyPath(i));
    }
    /* a pinned row is first on the page that it is on now */
    CHECK_EQUAL(pinnedRowsOf(RowPath("chaos"), *openPage("chaos").page).count, 1);
    CHECK_EQUAL(pinnedRowsOf(RowPath("collectibles"), *openPage("collectibles").page).count, 1);

    /* every other line comes back as it was */
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("God mode"));
    CHECK(test::choose("God mode"));
    test::press(test::openCombo);
    const std::map<std::string, std::string> after = linesOf(test::game.saved);
    CHECK(!after.empty());
    for (const auto &[key, value] : before) {
        const bool isPath = key == "quick_access" || key == "quick_wheel_rows" || key == "pinned_rows" || key.starts_with("hotkey_r1_");
        CHECK(after.contains(key));
        const bool isUpdated = key == "teleport_mark_version"; /* by each version that knows more records of the game */
        if (!isPath && !isUpdated && after.contains(key)) {
            CHECK_EQUAL(key + "=" + after.at(key), key + "=" + value);
        }
    }
    std::printf("    %d lines of 1.51.5, %d lines now\n", static_cast<int32_t>(before.size()), static_cast<int32_t>(after.size()));
}

/* No page is empty or longer than a player wants to scroll, no two of its rows have the same name, and each page has its own title. */
TEST(pagesAreInGoodOrder) {
    test::start();
    test::putRest(needs<menu::natives::pedInfiniteAmmo, menu::natives::vehicleTracker>);
    test::frames(3);
    std::map<std::string, std::vector<Row>> pages;
    for (const Row &row : allRows()) {
        if (!row.isListed) {
            pages[row.kind == ItemKind::Section ? "heading" : row.path.substr(0, row.path.find_last_of('/') + 1)].push_back(row);
        }
    }
    for (const auto &[path, rows] : pages) {
        if (path == "heading") {
            continue;
        }
        CHECK(rows.size() <= 22);
        std::set<std::string> names;
        for (const Row &row : rows) {
            CHECK_EQUAL(path + row.label + (names.insert(row.label).second ? "" : " twice"), path + row.label);
            CHECK(row.about.size() <= 210);
            CHECK(row.about.find("  ") == std::string::npos);
            if (row.kind == ItemKind::Submenu && !static_cast<const Page *>(row.value)->opened) {
                CHECK(static_cast<const Page *>(row.value)->items.size() >= 3); /* fewer are not worth another press */
            }
        }
    }
    /* what goes on until it is switched off is never far away */
    CHECK_EQUAL(menuDefinition.firstPage.items.size(), 19);
    CHECK_EQUAL(std::string(menuDefinition.firstPage.items[18].label()), "Turn everything off");
}

/* OLD_TREE=<file of MENU_TREE of another version>: every row of it is found, also those of lists that are filled when they are opened. */
TEST(everyRowOfAnotherVersionIsFound) {
    const char *const name = std::getenv("OLD_TREE");
    if (!name) {
        return;
    }
    test::start();
    test::putRest(needs<menu::natives::pedInfiniteAmmo, menu::natives::vehicleTracker>);
    test::frames(3);
    std::ifstream file(name);
    int32_t rows = 0;
    for (std::string line; std::getline(file, line);) {
        std::istringstream in(line);
        std::string depth, kind, path, label;
        std::getline(in, depth, '\t');
        std::getline(in, kind, '\t');
        std::getline(in, path, '\t');
        std::getline(in, label, '\t');
        if (kind == "heading" || kind == "info") {
            continue;
        }
        rows++;
        const RowPath now = currentPathOf(RowPath(path.c_str()));
        const OpenedRow found = openRow(now);
        const std::string labelNow = found ? found.item->label() : "nothing";
        CHECK_EQUAL(path + ": " + labelNow, path + ": " + nameNow(path.c_str(), label.c_str()));
    }
    std::printf("    %d rows of %s\n", rows, name);
}
