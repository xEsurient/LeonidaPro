#include "check.hpp"
#include "fake_keyboard.hpp"
#include "game.hpp"
#include "menu.hpp"
#include "row_path_text.hpp"

#include "core/nav.hpp"
#include "core/notice.hpp"
#include "core/pins.hpp"
#include "core/shortcuts.hpp"
#include "core/wheel.hpp"

#include <string>
#include <string_view>

using namespace ol;

namespace {

constexpr uint32_t hold = buttons::r3 | buttons::r1;

/* A menu that has everything a row can be added to. */
class Shortcuts {
  public:
    explicit Shortcuts(const char *settings = "") {
        test::useShortcuts(true);
        test::start(settings);
        test::frame();
        test::car = 0;
    }

    Shortcuts(const Shortcuts &) = delete;
    Shortcuts &operator=(const Shortcuts &) = delete;

    ~Shortcuts() {
        test::frame();
        test::useShortcuts(false);
    }
};

/* Shows the page "Add to" for a row, from the first page. */
void openAddTo(std::initializer_list<const char *> way) {
    if (!isMenuOpen()) {
        test::openMenu();
    }
    size_t left = way.size();
    for (const char *label : way) {
        CHECK(--left == 0 ? test::select(label) : test::choose(label));
    }
    test::press(buttons::triangle);
    test::frame();
}

void goToFirstPage() {
    for (int32_t i = 0; i < 6 && !test::shows(">Main Page<"); i++) {
        test::press(buttons::circle);
        test::frame();
    }
}

bool says(std::string_view text) {
    const char *const notice = currentNotice();
    return notice && std::string_view(notice).find(text) != std::string_view::npos;
}

void pressHotkey(uint32_t button) {
    test::frame(hold);
    test::frame(hold | button);
    test::frame(hold);
    test::frame();
}

} // namespace

/* --- Paths ----------------------------------------------------------------------------------- */

TEST(aRowPathHasNames) {
    const RowPath car = RowPath("garage/fast").with("rocket");
    CHECK_EQUAL(car, RowPath("garage/fast/rocket"));
    CHECK_EQUAL(car.name(), "rocket");
    CHECK_EQUAL(car.parent(), RowPath("garage/fast"));
    CHECK_EQUAL(RowPath("garage").parent(), RowPath());
    CHECK_EQUAL(RowPath().with("garage"), RowPath("garage"));
    CHECK(!RowPath(std::string(250, 'a').c_str()).with("too_long"));
}

TEST(aListOfPathsKeepsItsOrder) {
    char text[32] = {};
    RowPaths paths(text, 4);
    CHECK_EQUAL(paths.size(), 0);
    CHECK(paths.add(RowPath("a")));
    CHECK(paths.add(RowPath("ccc")));
    CHECK(paths.insert(1, RowPath("bb")));
    CHECK(paths.insert(0, RowPath("d")));
    CHECK_EQUAL(text, "d|a|bb|ccc");
    CHECK(paths.isFull());
    CHECK(!paths.add(RowPath("e")));
    CHECK_EQUAL(paths.find(RowPath("bb")), 2);
    CHECK_EQUAL(paths.find(RowPath("b")), RowPaths::none);
    paths.move(0, 3);
    CHECK_EQUAL(text, "a|bb|ccc|d");
    paths.move(2, 0);
    CHECK_EQUAL(text, "ccc|a|bb|d");
    paths.remove(3);
    paths.remove(0);
    CHECK_EQUAL(text, "a|bb");
    CHECK(!paths.add(RowPath(std::string(40, 'x').c_str())));
    CHECK(paths.replace(0, RowPath("longer")));
    CHECK_EQUAL(text, "longer|bb");
    CHECK(!paths.replace(1, RowPath(std::string(40, 'x').c_str())));
    CHECK(!paths.replace(2, RowPath("c")));
    CHECK(paths.replace(0, RowPath("a")));
    CHECK_EQUAL(text, "a|bb");
    paths.remove(5);
    paths.remove(0);
    paths.remove(0);
    CHECK_EQUAL(text, "");
}

/* --- Pins ------------------------------------------------------------------------------------ */

TEST(pinnedRowsComeFirst) {
    static constexpr Item items[] = {Info("A", nullptr), Info("B", nullptr), Info("C", nullptr), Info("D", nullptr)};
    constexpr Page page = {.title = "Page", .items = items};
    const PinnedRows pinned = {.rows = {2, 0}, .count = 2};
    const RowOrder order(page, pinned);
    CHECK_EQUAL(order.size(), 6);
    constexpr int32_t expected[] = {RowOrder::heading, 2, 0, RowOrder::heading, 1, 3};
    for (int32_t place = 0; place < count(expected); place++) {
        CHECK_EQUAL(order.rowAt(place), expected[place]);
        CHECK_EQUAL(order.isHeading(place), expected[place] == RowOrder::heading);
        if (expected[place] != RowOrder::heading) {
            CHECK_EQUAL(order.placeOf(expected[place]), place);
        }
    }
    CHECK_EQUAL(order.positionOf(5), 4);

    const PinnedRows all = {.rows = {3, 2, 1, 0}, .count = 4};
    CHECK_EQUAL(RowOrder(page, all).size(), 5);
}

TEST(aPinnedRowMovesToTheTopOfItsPage) {
    const Shortcuts shortcuts;
    openAddTo({"Garage", "Slow (2)", "Truck"});
    CHECK(test::shows(">Add to: Truck<"));
    CHECK(test::choose("Pin to top of Slow"));
    test::press(buttons::circle);
    test::frame();
    CHECK(test::shows(">Pinned<"));
    CHECK(test::shows(">Other rows<"));
    CHECK(test::shows(">1/2<")); /* the cursor stays on it */
    test::press(buttons::cross);
    CHECK_EQUAL(test::car, 22U);
    test::press(buttons::padDown);
    test::press(buttons::cross);
    CHECK_EQUAL(test::car, 21U);

    /* The other pages are as they were, and the next time it is the first row. */
    test::press(buttons::circle);
    CHECK(test::choose("Fast (2)"));
    test::frame();
    CHECK(!test::shows(">Pinned<"));
    CHECK(test::game.saved.empty() || test::game.saved.find("pinned_rows") != std::string::npos);
    CHECK_EQUAL(pinnedPaths().at(0), RowPath("garage/slow/truck"));

    test::press(buttons::circle);
    openAddTo({"Slow (2)", "Truck"});
    CHECK(test::choose("Pin to top of Slow"));
    test::press(buttons::circle);
    test::frame();
    CHECK(!test::shows(">Pinned<"));
}

TEST(aRowOfTheFirstPageCanBePinned) {
    const Shortcuts shortcuts("pinned_rows=harbor|garage\n");
    test::openMenu();
    test::frame();
    CHECK(test::shows(">Pinned<"));
    test::press(buttons::cross); /* the menu starts there */
    test::frame();
    CHECK(test::shows(">Harbor<"));
    CHECK(test::shows(">Small (1)<"));
}

/* --- Quick access ---------------------------------------------------------------------------- */

TEST(quickAccessHasRowsFromAnywhere) {
    const Shortcuts shortcuts;
    test::openMenu();
    CHECK(test::choose("Quick access"));
    test::frame();
    CHECK(test::shows(">Triangle on any row adds it here<"));
    goToFirstPage();
    openAddTo({"Inner", "Speed"});
    CHECK(test::choose("Quick access"));
    goToFirstPage();
    openAddTo({"Garage", "Fast (2)", "Comet"});
    CHECK(test::choose("Quick access"));
    goToFirstPage();
    openAddTo({"Garage", "Slow (2)"});
    CHECK(test::choose("Quick access"));
    goToFirstPage();

    CHECK(test::choose("Quick access"));
    const int32_t before = test::speed;
    CHECK(test::select("Speed"));
    test::press(buttons::padRight);
    CHECK_EQUAL(test::speed, before + 1);
    CHECK(test::choose("Comet"));
    CHECK_EQUAL(test::car, 12U);
    CHECK(test::choose("Slow (2)"));
    CHECK(test::choose("Tractor"));
    CHECK_EQUAL(test::car, 21U);
    test::press(buttons::circle);
    test::frame();
    CHECK(test::shows(">Quick access<"));
}

TEST(aRowComesOffQuickAccessInTheSamePlace) {
    const Shortcuts shortcuts("quick_access=inner/flag|garage/fast/comet|inner/gone\n");
    openAddTo({"Quick access", "Flag"});
    CHECK(test::shows(">Add to: Flag<"));
    CHECK(test::shows(">Pin to top of Inner Page<"));
    CHECK(test::choose("Quick access"));
    test::press(buttons::circle);
    CHECK_EQUAL(quickAccessPaths().size(), 2);
    CHECK(!test::select("Flag"));

    CHECK(test::select("gone (gone)"));
    test::press(buttons::triangle);
    CHECK_EQUAL(quickAccessPaths().size(), 1);
    CHECK(!test::select("gone (gone)"));
}

TEST(theFirstRowsOfQuickAccessAreGivenOnce) {
    std::string saved;
    {
        const Shortcuts shortcuts;
        constexpr const char *first[] = {"inner/flag", "garage"};
        startQuickAccessWith(first);
        CHECK_EQUAL(quickAccessPaths().size(), 2);
        quickAccessPaths().remove(0);
        quickAccessPaths().remove(0);
        startQuickAccessWith(first);
        CHECK_EQUAL(quickAccessPaths().size(), 0);
    }
}

TEST(rowsThatChangeCannotBeAdded) {
    const Shortcuts shortcuts;
    test::openMenu();
    CHECK(test::choose("Nearby"));
    test::press(buttons::triangle);
    CHECK(says("The rows here change"));
    test::frame();
    CHECK(test::shows(">Nearby<"));
}

/* --- Hotkeys --------------------------------------------------------------------------------- */

TEST(aHotkeyUsesARow) {
    const Shortcuts shortcuts;
    openAddTo({"Inner", "Flag"});
    CHECK(test::choose("Hotkey"));
    test::frame();
    CHECK(test::shows(">Choose a hotkey<"));
    CHECK(test::choose("D-pad Left"));
    CHECK(says("Now on R3 + R1 + D-pad Left"));
    test::frame();
    CHECK(test::shows(">R3 + R1 + D-pad Left<")); /* back on the page before */
    test::press(test::openCombo);
    CHECK(!isMenuOpen());

    CHECK(test::flag);
    pressHotkey(buttons::padLeft);
    CHECK(!test::flag);
    test::frame();
    CHECK(test::shows(">Off<"));

    /* In the other order, and with one of them missing. */
    test::frame(buttons::r1);
    test::frame(hold);
    CHECK_EQUAL(test::frame(hold | buttons::padLeft) & buttons::padLeft, buttons::padLeft); /* not for the game */
    CHECK(test::flag);
    test::frame();
    test::frame(buttons::r1);
    CHECK_EQUAL(test::frame(buttons::r1 | buttons::padLeft), 0U);
    CHECK(test::flag);
    test::frame();
}

TEST(aHotkeyHoldKeepsTheMenuAndTheWheelClosed) {
    const Shortcuts shortcuts("quick_wheel_rows=inner/flag\nhotkey_r1_right=harbor/small/canoe\n"
                              "hotkey_r1_left=garage/fast/comet\n");
    pressHotkey(buttons::padRight);
    CHECK(!isMenuOpen());
    CHECK_EQUAL(test::car, 1031U);
    pressHotkey(buttons::padLeft);
    CHECK(!isQuickWheelOpen());
    CHECK_EQUAL(test::car, 12U);
    CHECK(test::flag);
    test::press(test::openCombo);
    CHECK(isMenuOpen());
}

TEST(buttonsWithoutAHotkeyDoWhatTheyAlwaysDid) {
    for (const char *settings : {"quick_wheel_rows=inner/flag\n", "quick_wheel_rows=inner/flag\nhotkey_r1_l1=inner/flag\n"}) {
        const Shortcuts shortcuts(settings);
        test::frame(hold);
        CHECK_EQUAL(test::frame(hold | buttons::cross | buttons::l2 | buttons::padDown), 0U);
        test::frame();
        test::frame(hold);
        test::frame(hold | buttons::padLeft);
        CHECK(isQuickWheelOpen());
        test::frame();
        pressHotkey(buttons::padRight);
        CHECK(isMenuOpen());
        test::press(test::openCombo);
        CHECK(!isMenuOpen());
        CHECK(test::flag);
    }
}

TEST(aHotkeyWaitsForTheGame) {
    const Shortcuts shortcuts("hotkey_r1_l1=inner/flag\n");
    const auto isIgnored = [] {
        const bool before = test::flag;
        CHECK_EQUAL(test::frame(hold | buttons::l1) & buttons::l1, 0U); /* the game has it */
        test::frame(hold);
        test::frame();
        return test::flag == before;
    };
    test::openMenu();
    test::frame(hold);
    CHECK(isIgnored());
    if (isMenuOpen()) {
        test::press(test::openCombo);
    }

    test::game.loading = 1;
    test::frame(hold);
    CHECK(isIgnored());
    test::game.loading = 0;
    test::frames(60);

    test::game.isHudVisible = false; /* a scene */
    test::frames(60);
    CHECK(isIgnored());
    test::game.isHudVisible = true;
    test::frames(60);

    const bool before = test::flag;
    test::frame(hold);
    test::game.clock += 5'000'000; /* the pause menu */
    test::frame(hold | buttons::l1);
    CHECK_EQUAL(test::flag, before);
    test::frame();
    pressHotkey(buttons::l1);
    CHECK_EQUAL(test::flag, !before);
}

TEST(aHotkeyOpensAPageAndACar) {
    const Shortcuts shortcuts("hotkey_r1_right=garage/slow\nhotkey_r1_l1=harbor/small/canoe\n");
    pressHotkey(buttons::l1);
    CHECK_EQUAL(test::car, 1031U);
    pressHotkey(buttons::padRight);
    CHECK(isMenuOpen());
    test::frame();
    CHECK(test::shows(">Slow<"));
    test::press(buttons::cross);
    CHECK_EQUAL(test::car, 21U);

    /* A page of the menu still has its own rows after a hotkey used others. */
    test::press(test::openCombo);
    pressHotkey(buttons::l1);
    test::press(test::openCombo);
    test::press(buttons::cross);
    CHECK_EQUAL(test::car, 21U);
}

TEST(aUsedHotkeyAsksFirst) {
    const Shortcuts shortcuts("hotkey_r1_up=garage/fast/comet\n");
    openAddTo({"Inner", "Flag"});
    CHECK(test::choose("Hotkey"));
    CHECK(test::choose("D-pad Up"));
    test::frame();
    CHECK(test::shows(">Replace Comet?<"));
    CHECK_EQUAL(hotkeyPath(0), RowPath("garage/fast/comet"));
    test::press(buttons::cross);
    CHECK_EQUAL(hotkeyPath(0), RowPath("inner/flag"));

    /* It has one button at most. */
    CHECK(test::choose("Hotkey"));
    CHECK(test::choose("L2"));
    CHECK(!hotkeyPath(0));
    CHECK_EQUAL(findHotkey(RowPath("inner/flag")), 5);
    goToFirstPage();

    CHECK(test::choose("Hotkeys"));
    CHECK(test::choose("L2"));
    test::frame();
    CHECK(test::shows(">Take off Flag?<"));
    test::press(buttons::cross);
    CHECK_EQUAL(findHotkey(RowPath("inner/flag")), -1);
}

TEST(aPageKeepsItsRowsWhileHotkeysAreChosen) {
    const Shortcuts shortcuts("hotkey_r1_up=harbor/small/canoe\n");
    openAddTo({"Garage", "Slow (2)", "Truck"});
    CHECK(test::choose("Hotkey"));
    test::press(buttons::circle);
    test::press(buttons::circle);
    test::press(buttons::cross);
    CHECK_EQUAL(test::car, 22U);
}

TEST(aSliderFitsQuickAccessOnly) {
    const Shortcuts shortcuts;
    openAddTo({"Inner", "Speed"});
    CHECK(test::choose("Hotkey"));
    test::frame();
    CHECK(test::shows(">Add to: Speed<"));
    CHECK(test::shows(">Not for a number<"));
}

/* --- Together with the rest ------------------------------------------------------------------ */

TEST(aNewMenuHasNothingAddedYet) {
    const Shortcuts shortcuts;
    CHECK_EQUAL(quickAccessPaths().size(), 0);
    CHECK_EQUAL(pinnedPaths().size(), 0);
    CHECK_EQUAL(wheelPaths().size(), 0);
    CHECK_EQUAL(hotkeyRule().hold, 0U);
    CHECK_EQUAL(hotkeyRule().used, 0U);
}

TEST(theMenuOpensOnTheSamePinnedRowAgain) {
    const Shortcuts shortcuts("pinned_rows=inner/speed\n");
    test::openMenu();
    CHECK(test::choose("Inner"));
    test::frame();
    CHECK(test::shows(">1/3<")); /* the pinned one */
    test::press(buttons::padDown);
    for (int32_t i = 0; i < 30; i++) {
        test::frame(buttons::circle);
    }
    CHECK(!isMenuOpen());
    test::frame();
    test::press(test::openCombo);
    test::frame();
    CHECK(test::shows(">Inner Page<"));
    CHECK(test::shows(">2/3<"));
    CHECK(test::shows(">Pinned<"));
}

/* --- Rows that moved ------------------------------------------------------------------------- */

TEST(aRowOnAnotherPageIsFoundAgain) {
    const Shortcuts shortcuts("quick_wheel_rows=hotkeys/flag\nquick_access=scale|hotkeys/speed\n"
                              "hotkey_r1_l1=wheel/flag\npinned_rows=hotkeys/flag\n");
    const RowPath flag("inner/flag");
    CHECK_EQUAL(wheelPaths().at(0), flag);
    CHECK_EQUAL(quickAccessPaths().at(0), RowPath("scale"));
    CHECK_EQUAL(quickAccessPaths().at(1), RowPath("inner/speed"));
    CHECK_EQUAL(findHotkey(flag), 4);
    CHECK_EQUAL(pinnedPaths().at(0), flag);
    pressHotkey(buttons::l1);
    CHECK(!test::flag);
    CHECK(test::game.saved.find("hotkey_r1_l1=inner/flag\n") != std::string::npos);
    CHECK(test::game.saved.find("quick_wheel_rows=inner/flag\n") != std::string::npos);
}

TEST(aRowOfARenamedPageIsFoundAgain) {
    const Shortcuts shortcuts("quick_wheel_rows=inner_menu/flag|main/tools/wheel\n"
                              "quick_access=old_cars/garage/fast/comet|garage/gone/comet\n");
    CHECK_EQUAL(wheelPaths().at(0), RowPath("inner/flag"));
    CHECK_EQUAL(wheelPaths().at(1), RowPath("wheel"));
    /* A car of a list, by the page that the list is on. What such a list has inside cannot be told. */
    CHECK_EQUAL(quickAccessPaths().at(0), RowPath("garage/fast/comet"));
    CHECK_EQUAL(quickAccessPaths().at(1), RowPath("garage/gone/comet"));
}

TEST(aNameThatTwoRowsHaveIsNotGuessed) {
    const Shortcuts shortcuts("quick_wheel_rows=garages/twin|inner/twin\nhotkey_r1_l1=inner_menu/twin\n");
    CHECK_EQUAL(wheelPaths().at(0), RowPath("garages/twin"));
    CHECK_EQUAL(wheelPaths().at(1), RowPath("inner/twin")); /* still in its place */
    CHECK_EQUAL(hotkeyPath(4), RowPath("inner_menu/twin"));
    pressHotkey(buttons::l1);
    CHECK_EQUAL(test::game.help, "The menu no longer has the row of this hotkey.");
}

TEST(aRowThatIsSavedTwiceIsNotAddedAgain) {
    const Shortcuts shortcuts("quick_access=inner/flag|wheel/flag\n");
    CHECK_EQUAL(quickAccessPaths().at(0), RowPath("inner/flag"));
    CHECK_EQUAL(quickAccessPaths().size(), 1);
}
