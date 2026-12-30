#include "check.hpp"
#include "fake_car.hpp"
#include "fake_wardrobe.hpp"
#include "game.hpp"

#include "ol/ol.hpp"

#include <string>
#include <vector>

/* The long lists of the menu share one room. A hotkey opens another one behind the back of the page that waits in the
 * closed menu, so every row has to be there again when the menu opens. */

using namespace ol;

namespace {

std::vector<std::string> rowsNow() {
    std::vector<std::string> rows;
    const Item *const first = selectedItem();
    if (first == nullptr) {
        return rows;
    }
    CHECK(first >= longList::rows && first < longList::rows + longList::mostRows);
    for (const Item &row : longList::rows) {
        if (row.label()[0] == '\0') {
            break;
        }
        rows.push_back(std::string(row.label()) + "|" + std::to_string(row.currentIcon().texture) + "|" +
                       (row.target() != nullptr ? "with" : "without"));
    }
    return rows;
}

void clearRows() {
    for (Item &row : longList::rows) {
        row = Item();
    }
}

void checkAfterAnotherList() {
    test::press(test::openCombo);
    clearRows();
    test::press(test::openCombo); /* opens it anew */
    const std::vector<std::string> before = rowsNow();
    CHECK(before.size() > 1);
    test::press(test::openCombo);
    clearRows();
    static int32_t another;
    longList::take(&another);
    for (char &letter : longList::texts) {
        letter = '#';
    }
    test::press(test::openCombo);
    CHECK(rowsNow() == before);
}

} // namespace

TEST(theClothesComeBackAfterAnotherLongList) {
    test::start();
    test::FakeWardrobe wardrobe;
    for (uint32_t i = 0; i < 520; i++) {
        wardrobe.sell(1000 + i, ClothesSlot::Hats, test::FakeWardrobe::men);
        if (i == 7 || i == 250 || i == 499) { /* the pretend game has few texts */
            wardrobe.name(1000 + i, "Hat number " + std::to_string(i), "Red");
        }
    }
    wardrobe.wear({1003});
    test::openMenu();
    CHECK(test::choose("Clothes and looks"));
    CHECK(test::choose("Wardrobe"));
    CHECK(test::choose("Head"));
    CHECK(test::choose("Hats"));
    checkAfterAnotherList();
    CHECK(test::choose("Hat number 7, Red"));
    CHECK(wardrobe.worn() == std::vector<uint32_t>({1007}));

    /* The check mark comes a second later. It must not get into the list of somebody else. */
    test::press(test::openCombo);
    static int32_t another;
    longList::take(&another);
    longList::rows[7] = Info("Of another list", nullptr);
    test::frames(120);
    CHECK_EQUAL(std::string(longList::rows[7].label()), "Of another list");
}

TEST(thePartsOfACarComeBackAfterAnotherLongList) {
    test::start();
    std::vector<VehiclePart> parts;
    std::vector<uint32_t> worn;
    for (uint32_t i = 1; i <= 300; i++) {
        parts.push_back({.id = i * 7919, .slot = i % 3 == 0 ? PartSlot::Horn : PartSlot::Rims});
        worn.push_back(i * 7919);
    }
    FakeCar::use(parts, worn);
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Change parts and paint"));
    CHECK(test::choose("Horn (100)"));
    checkAfterAnotherList();
    CHECK(test::choose("Take it off"));
    CHECK(!FakeCar::wears(3 * 7919));
    test::press(buttons::circle);
    CHECK(test::choose("Rims (200)"));
    checkAfterAnotherList();
}

TEST(theVersionsAndTheGarageComeBackAfterAnotherLongList) {
    test::start("garage3=000005000001\ncar_name3=Mine\ngarage40=000005000001\n");
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Saved vehicles"));
    CHECK(test::shows("Bank 1, slot 4: Mine"));
    checkAfterAnotherList();
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Get a vehicle"));
    CHECK(test::choose("Every version of a vehicle"));
    CHECK(test::choose("Boats (32)"));
    CHECK(test::choose("Airboat 09 (44)"));
    checkAfterAnotherList();
}
