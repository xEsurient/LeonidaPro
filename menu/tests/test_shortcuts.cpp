#include "check.hpp"
#include "game.hpp"

#include "core/moved_rows.hpp"
#include "core/pins.hpp"
#include "core/row_id.hpp"
#include "core/shortcuts.hpp"
#include "core/wheel.hpp"

#include "ol/ol.hpp"

#include <cstdio>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace ol;

namespace {

using Visit = std::function<void(const Page &page, const Item &item, const RowPath &path)>;

/* Goes to every page that always has the same rows. */
void visitAll(const Page &page, const RowPath &way, std::set<const Page *> &seen, const Visit &visit) {
    if (page.opened || !seen.insert(&page).second) {
        return;
    }
    for (const Item &item : page.items) {
        if (item.kind() == ItemKind::Section) {
            continue;
        }
        char id[rowIdCapacity];
        TextWriter out(id);
        writeRowId(out, page, item);
        const RowPath path = way.with(id);
        visit(page, item, path);
        if (item.kind() == ItemKind::Submenu) {
            visitAll(item.page(), path, seen, visit);
        }
    }
}

} // namespace

TEST(everyRowOfTheMenuIsFoundByItsPath) {
    test::start();
    test::frame();
    std::set<const Page *> seen;
    int32_t rows = 0;
    visitAll(menuDefinition.firstPage, {}, seen, [&](const Page &page, const Item &item, const RowPath &path) {
        rows++;
        CHECK(static_cast<bool>(path));
        CHECK(findRowById(page, path.name()) == &item);
        CHECK(currentPathOf(path) == path);
    });
    CHECK(rows > 200);
    CHECK(seen.size() < 300U); /* what a search for a moved row goes through at most is 400 */
}

TEST(aRowOfAPageWithAnotherNameIsFoundInTheMenu) {
    test::start();
    test::frame();
    std::set<const Page *> seen;
    std::map<std::string, int32_t> rowsNamed;
    std::set<const Page *> pagesNamed;
    std::map<std::string, RowPath> pathOfName;
    const auto nameOf = [](const Item &item) {
        char id[rowIdCapacity];
        TextWriter out(id);
        writePlainRowId(out, item);
        return std::string(id);
    };
    visitAll(menuDefinition.firstPage, {}, seen, [&](const Page & /*page*/, const Item &item, const RowPath &path) {
        const bool isSecondWay = item.kind() == ItemKind::Submenu && !pagesNamed.insert(&item.page()).second; /* to the same page */
        if (isKindToAdd(item) && !isSecondWay) {
            rowsNamed[nameOf(item)]++;
            pathOfName[nameOf(item)] = path;
        }
    });
    int32_t found = 0;
    int32_t shared = 0;
    for (const auto &[name, rowCount] : rowsNamed) {
        const RowPath old = RowPath("a_page_from_before").with(name.c_str());
        const RowPath now = currentPathOf(old);
        CHECK(now == old || now == pathOfName[name]);
        CHECK(rowCount == 1 || now == old);
        found += now == old ? 0 : 1;
        shared += rowCount > 1 ? 1 : 0;
    }
    CHECK(found > shared);
    std::printf("    rows found after a move: %d, names of several rows: %d\n", found, shared);
}

TEST(theMenuStartsWithoutAnythingAdded) {
    test::start();
    test::frame();
    CHECK_EQUAL(quickAccessPaths().size() + pinnedPaths().size() + wheelPaths().size(), 0);
    CHECK_EQUAL(hotkeyRule().hold, 0U);
}

TEST(aRowOfTheMenuGetsAHotkeyAndAPlaceOnQuickAccess) {
    test::start();
    test::openMenu();
    CHECK(test::choose("Settings"));
    CHECK(test::select("Theme"));
    const int32_t before = config.theme.accent;
    test::press(buttons::triangle);
    test::frame();
    CHECK(test::shows(">Add to: Theme<"));
    CHECK(test::choose("Quick access"));
    CHECK(test::choose("Hotkey"));
    CHECK(test::choose("L1"));
    test::press(test::openCombo);
    constexpr uint32_t hold = buttons::r3 | buttons::r1;
    test::frame(hold);
    test::frame(hold | buttons::l1);
    test::frame();
    CHECK_EQUAL(config.theme.accent, before + 1);

    test::press(test::openCombo);
    for (int32_t i = 0; i < 2; i++) { /* to the first page */
        test::press(buttons::circle);
    }
    CHECK(test::choose("Quick access"));
    CHECK(test::choose("Theme"));
    CHECK_EQUAL(config.theme.accent, before + 2);
}

/* A list that is filled when it is opened, several pages deep. */
TEST(aPlaceOfAListWorksFromQuickAccess) {
    test::start();
    test::openMenu();
    CHECK(test::choose("Teleport"));
    CHECK(test::choose("Places and collectibles"));
    const Item *row = selectedItem();
    for (int32_t i = 0; i < 4 && row && row->kind() == ItemKind::Submenu; i++) {
        test::press(buttons::cross);
        row = selectedItem();
    }
    CHECK(row && row->kind() == ItemKind::Action);
    const std::string label = row ? row->label() : "";
    test::press(buttons::triangle);
    test::frame();
    CHECK(test::shows(">Quick access<"));
    CHECK(test::choose("Quick access"));
    CHECK_EQUAL(quickAccessPaths().size(), 1);
    const OpenedRow opened = openRow(quickAccessPaths().at(0));
    CHECK(static_cast<bool>(opened));
    CHECK_EQUAL(std::string(opened ? opened.item->label() : ""), label);
}

/* The lists of weapons, vehicles, people and places are long, and their rows can still be found again. */
TEST(oneEntryOfALongListCanBeAdded) {
    for (const auto &way : {std::vector<const char *>{"Weapons", "All weapons"}, {"Weapons", "Put a weapon on the ground"},
                            {"Vehicles", "Get a vehicle"}, {"People", "People and animals"}, {"Items", "All items"}}) {
        test::start();
        test::openMenu();
        for (const char *const label : way) {
            CHECK(test::choose(label));
        }
        test::press(buttons::padDown);
        if (const Item *const group = selectedItem(); group && group->kind() == ItemKind::Submenu) {
            test::press(buttons::cross);
        }
        const Item *const row = selectedItem();
        CHECK(row && row->kind() == ItemKind::Action);
        const std::string label = row ? row->label() : "";
        test::press(buttons::triangle);
        test::frame();
        CHECK(test::choose("Quick access"));
        CHECK_EQUAL(quickAccessPaths().size(), 1);
        const OpenedRow opened = openRow(quickAccessPaths().at(0));
        CHECK_EQUAL(std::string(opened ? opened.item->label() : ""), label);
    }
}

/* Its path has the number of the place, as cards of one set have the same name but for the colour in brackets. */
TEST(aPlaceIsSavedByItsNumber) {
    test::start();
    test::openMenu();
    CHECK(test::choose("Teleport"));
    CHECK(test::choose("Places and collectibles"));
    for (int32_t i = 0; i < 4 && selectedItem() && selectedItem()->kind() == ItemKind::Submenu; i++) {
        test::press(buttons::cross);
    }
    test::press(buttons::triangle);
    test::frame();
    CHECK(test::choose("Quick access"));
    const std::string name = quickAccessPaths().at(0).name();
    CHECK(name.size() > 1 && name[0] == 'n' && name.find_first_not_of("0123456789", 1) == std::string::npos);
}
