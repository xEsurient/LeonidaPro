#include "check.hpp"
#include "fake_keyboard.hpp"
#include "game.hpp"
#include "menu.hpp"

#include "core/nav.hpp"
#include "core/search.hpp"

#include <string>
#include <vector>

using namespace ol;
using fake::Keyboard;

namespace {

void startWithKeyboard(const char *settings = nullptr) {
    test::start(settings);
    Keyboard::use();
    test::openMenu();
}

void searchFor(const char *text) {
    test::press(buttons::r3);
    Keyboard::confirm(text);
}

} // namespace

TEST(findsRowsOnThePageAndBelowIt) {
    startWithKeyboard();
    searchFor("car");
    CHECK(test::shows(">Search: car<"));
    CHECK(test::shows(">Cars<")); /* the page they are on */
    CHECK(test::shows(">Car A<"));
    CHECK(test::shows(">Car C<"));
    CHECK(!test::shows(">Scale<"));
    CHECK(test::shows(">1/4<"));

    test::press(buttons::circle);
    CHECK(test::shows("Main Page"));
}

TEST(aFoundRowWorks) {
    startWithKeyboard();
    searchFor("flag");
    const bool before = test::flag;
    test::press(buttons::cross);
    CHECK_EQUAL(test::flag, !before);
}

TEST(aFoundRowKeepsItsPicture) {
    startWithKeyboard();
    searchFor("car b");
    CHECK_EQUAL(selectedItem()->context<Texture>().name, 0xB1U);
    CHECK(test::shows(">Car B<"));
}

TEST(searchingAgainStartsAtTheSamePage) {
    startWithKeyboard();
    searchFor("car");
    test::press(buttons::padDown);
    searchFor("speed");
    CHECK(Keyboard::start == u"car");
    CHECK(test::shows(">Speed<"));
    CHECK(!test::shows(">Car A<"));
    test::press(buttons::circle);
    CHECK(test::shows("Main Page"));
}

TEST(tellsWhenNothingIsFound) {
    startWithKeyboard();
    searchFor("xyz");
    CHECK(test::shows(">Nothing found<"));
    test::press(buttons::cross);
    test::press(buttons::circle);
    CHECK(test::shows("Main Page"));
}

TEST(theMenuWaitsForTheKeyboard) {
    startWithKeyboard();
    test::press(buttons::r3);
    CHECK_EQUAL(Keyboard::opened, 1);
    test::press(buttons::circle); /* on the keyboard */
    CHECK(isMenuOpen());

    /* The HUD may be gone behind the keyboard. */
    test::game.isHudVisible = false;
    test::frames(100);
    CHECK(isMenuOpen());
    Keyboard::cancel();
    test::frame(buttons::circle);
    CHECK(isMenuOpen());
    test::game.isHudVisible = true;
    test::frames(3);
    CHECK(test::shows("Main Page"));
    test::press(buttons::circle);
    CHECK(!isMenuOpen());
}

TEST(theOpenComboEndsALostKeyboard) {
    startWithKeyboard();
    test::press(buttons::r3);
    test::frames(3);
    CHECK(isTyping());
    test::press(test::openCombo);
    CHECK(!isTyping());
    CHECK(!isMenuOpen());
}

TEST(onlyATapSearches) {
    startWithKeyboard();
    CHECK_EQUAL(test::frame(buttons::r3) & buttons::r3, buttons::r3);
    for (int32_t i = 0; i < 40; i++) {
        test::frame(buttons::r3);
    }
    test::frame();
    CHECK_EQUAL(Keyboard::opened, 0);

    test::frame(buttons::r3);
    test::frame(buttons::r3 | buttons::padRight); /* closes the menu */
    test::frame();
    CHECK(!isMenuOpen());
    CHECK_EQUAL(Keyboard::opened, 0);
}

TEST(searchingCanBeSwitchedOff) {
    startWithKeyboard("search_r3=0\n");
    CHECK_EQUAL(test::frame(buttons::r3) & buttons::r3, 0U);
    test::frame();
    CHECK_EQUAL(Keyboard::opened, 0);
}

/* --- What is found --------------------------------------------------------------------------- */

namespace {

constexpr CatalogEntry boats[] = {{.name = "Caf\u00c9 Racer"}, {.name = "Barge"}};
constexpr CatalogEntry bikes[] = {{.name = "Racer 500"}, {.name = "Old bike"}};
constexpr CatalogGroup groups[] = {{.name = "Boats", .entries = boats}, {.name = "Bikes", .entries = bikes}};
const char *chosen;
constexpr Catalog catalog = {
    .groups = groups,
    .choose = [](const CatalogEntry &entry) { chosen = entry.name; },
};
Page catalogPage = {.title = "Spawn"};

int32_t openings;
constexpr Item hiddenItems[] = {Info("Racer details", nullptr)};
constexpr Page hiddenPage = {
    .title = "Hidden",
    .items = hiddenItems,
    .opened = [](const Page & /*page*/) { openings++; },
};
extern const Page loopPage;
constexpr Item loopItems[] = {
    Section("Racer"),
    Submenu("Loop", loopPage),
    Submenu("Racers", hiddenPage),
};
constexpr Page loopPage = {.title = "Loop", .items = loopItems};

} // namespace

TEST(findsTheEntriesOfACatalog) {
    catalog.open(catalogPage);
    const Page &found = search(catalogPage, "RACER");
    CHECK_EQUAL(found.items.size(), 4); /* with the names of both groups */
    CHECK_EQUAL(std::string(found.items[0].label()), "Boats");
    CHECK_EQUAL(std::string(found.items[3].label()), "Racer 500");
    found.items[3].action()(found.items[3]);
    CHECK_EQUAL(std::string(chosen), "Racer 500");
    CHECK_EQUAL(found.picture(found.items[3]).name, 0U);

    CHECK_EQUAL(search(catalogPage, " cafe  ra ").items.size(), 2);
    CHECK_EQUAL(std::string(search(catalogPage, "racer x").items[0].label()), "Nothing found");
}

TEST(aFoundRowIsOpenedAgainBeforeItIsUsed) {
    catalog.open(catalogPage);
    const Page &found = search(catalogPage, "racer");
    CHECK_EQUAL(found.items.size(), 4);
    const PageRow row = openFound(found.items[1]); /* the other group has filled the same rows since */
    row.item->action()(*row.item);
    CHECK_EQUAL(std::string(chosen), "Caf\u00c9 Racer");
}

TEST(aSearchLeavesPagesAloneThatHaveToBeOpened) {
    openings = 0;
    const Page &found = search(loopPage, "racer");
    CHECK_EQUAL(found.items.size(), 1);
    CHECK_EQUAL(std::string(found.items[0].label()), "Racers");
    CHECK_EQUAL(openings, 0);
}

/* Catalogs share their pages, so another one may have them by the time a picture is shown. */
TEST(foundRowsKeepTheirPictures) {
    static constexpr Catalog painted = {
        .groups = groups,
        .choose = [](const CatalogEntry & /*entry*/) {},
        .pictureOf = [](const Item &item) { return Texture{.name = item.context<CatalogEntry>().id + 5}; },
    };
    static Page page = {.title = "Painted"};
    static Page other = {.title = "Other"};
    painted.open(page);
    const Page &found = search(page, "racer");
    CHECK_EQUAL(found.picture(found.items[1]).name, 5U);
    catalog.open(other);
    CHECK_EQUAL(found.picture(found.items[1]).name, 5U);
    CHECK_EQUAL(found.picture(found.items[0]).name, 0U); /* a heading */
}

/* A long list leaves room for the rows of the other pages, and each has the name of its list. */
TEST(longListsComeLast) {
    static Page first = {.title = "Give", .opened = [](const Page & /*page*/) { catalog.open(first); }, .keepsRows = true};
    static Page second = {.title = "Put down", .opened = [](const Page & /*page*/) { catalog.open(second); }, .keepsRows = true};
    static const Item rows[] = {Submenu("One", first), Submenu("Two", second), Info("Racer help", nullptr)};
    static constexpr Page page = {.title = "Start", .items = rows};
    const Page &found = search(page, "racer");
    CHECK_EQUAL(found.items.size(), 9);
    CHECK_EQUAL(std::string(found.items[0].label()), "Racer help");
    CHECK_EQUAL(std::string(found.items[1].label()), "Give: Boats");
    CHECK_EQUAL(std::string(found.items[5].label()), "Put down: Boats");
    CHECK(openFound(found.items[2]).page != nullptr);
}

TEST(findsRowsByWordsThatTheirLabelDoesNotShow) {
    static constexpr CatalogEntry cars[] = {
        {.name = "Sultan", .id = 1},
        {.name = "Futo GT", .id = 1},
        {.name = "Karina", .id = 2},
        {.name = "Bus"},
    };
    static constexpr CatalogGroup made[] = {{.name = "Cars", .entries = cars}};
    static constexpr Catalog makes = {
        .groups = made,
        .choose = [](const CatalogEntry &entry) { chosen = entry.name; },
        .foundByOf = [](const CatalogEntry &entry) { return entry.id == 1 ? "Karin" : entry.id == 2 ? "Vapid" : nullptr; },
    };
    static Page page = {.title = "Spawn"};
    makes.open(page);
    const Page &found = search(page, "karin");
    CHECK_EQUAL(found.items.size(), 4); /* with the name of the group */
    CHECK_EQUAL(std::string(found.items[1].label()), "Sultan");
    CHECK_EQUAL(std::string(found.items[2].label()), "Futo GT");
    CHECK_EQUAL(std::string(found.items[3].label()), "Karina");
    found.items[2].action()(found.items[2]);
    CHECK_EQUAL(std::string(chosen), "Futo GT");

    /* Each word may be in either of them. */
    CHECK_EQUAL(search(page, "KARIN fu").items.size(), 2);
    CHECK_EQUAL(std::string(search(page, "gt kar").items[1].label()), "Futo GT");
    CHECK_EQUAL(std::string(search(page, "vapid karin").items[1].label()), "Karina");
    CHECK_EQUAL(std::string(search(page, "karin bus").items[0].label()), "Nothing found");

    /* Another catalog with the same entries leaves them to that one. */
    static constexpr Catalog sounds = {.groups = made, .choose = [](const CatalogEntry & /*entry*/) {}};
    static Page soundPage = {.title = "Sound"};
    sounds.open(soundPage);
    CHECK_EQUAL(search(soundPage, "karin").items.size(), 2);
    CHECK_EQUAL(std::string(search(soundPage, "karin").items[1].label()), "Karina");

    /* With a whole word of them, the rows that only have it in their label come last. */
    static Page spawnPage;
    spawnPage = {
        .title = "Spawn",
        .opened = [](const Page & /*page*/) { makes.open(spawnPage); },
        .keepsRows = true,
    };
    static constexpr Item above[] = {Info("Karin poster", nullptr), Submenu("Spawn", spawnPage)};
    static constexpr Page first = {.title = "First", .items = above};
    const Page &named = search(first, "karin");
    CHECK_EQUAL(named.items.size(), 6);
    CHECK_EQUAL(std::string(named.items[0].label()), "Spawn: Cars");
    CHECK_EQUAL(std::string(named.items[3].label()), "Karina"); /* an entry with its own make */
    CHECK_EQUAL(std::string(named.items[4].label()), "First");
    CHECK_EQUAL(std::string(named.items[5].label()), "Karin poster");
    CHECK_EQUAL(search(first, "futo karin").items.size(), 2);
    const Page &part = search(first, "kari");
    CHECK_EQUAL(part.items.size(), 5);
    CHECK_EQUAL(std::string(part.items[0].label()), "Karin poster");

    static constexpr Item items[] = {Toggle("Flag", test::flag).foundBy("banner ensign"), Info("Other", nullptr)};
    static constexpr Page plain = {.title = "Plain", .items = items};
    CHECK_EQUAL(std::string(search(plain, "ensign").items[0].label()), "Flag");
    CHECK_EQUAL(search(plain, "ensign fl").items.size(), 1);
    CHECK_EQUAL(std::string(search(plain, "ensign other").items[0].label()), "Nothing found");
}

/* --- A page in the room of the long lists that is not steady --------------------------------- */

namespace {

std::vector<std::string> hats;
std::string worn;
extern Page hatPage;

void openHats(const Page & /*page*/) {
    longList::take(&hats);
    int32_t used = 0;
    for (const std::string &hat : hats) {
        char *const label = &longList::texts[used * 32];
        TextWriter(label, 32).append(hat.c_str());
        longList::rows[used++] = Action(label, [](const Item &item) { worn = item.label(); });
    }
    hatPage.items = {longList::rows, used};
}

Page hatPage = {.title = "Hats", .opened = openHats, .usesLongList = true};

void use(const Item &found) {
    const Item &row = *openFound(found).item;
    row.action()(row);
}

} // namespace

TEST(aFoundRowSurvivesAnotherLongList) {
    hats = {"Red cap", "Red hat", "Blue cap", "Red hood"};
    openHats(hatPage);
    const Page &found = search(hatPage, "red");
    CHECK_EQUAL(found.items.size(), 3);
    catalog.openGroup(catalogPage, 0); /* such as for a hotkey */
    CHECK(!longList::isTakenBy(&hats));
    for (Item &row : longList::rows) {
        row = Section("Of another list");
    }
    for (char &letter : longList::texts) {
        letter = '#';
    }
    CHECK_EQUAL(std::string(found.items[2].label()), "Red hood");
    use(found.items[2]);
    CHECK_EQUAL(worn, "Red hood");

    /* The page has others by now: the one with that name, or none. */
    hats = {"Red hood", "Blue cap", "Green cap", "Blue hat"};
    use(found.items[2]);
    CHECK_EQUAL(worn, "Red hood");
    worn = "";
    CHECK(openFound(found.items[0]).item->kind() == ItemKind::Info);
}
