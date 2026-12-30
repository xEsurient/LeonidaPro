#include "check.hpp"
#include "clothes/lent_ties.hpp"
#include "clothes/street_list.hpp"
#include "common/double.hpp"
#include "fake_entities.hpp"
#include "fake_keyboard.hpp"
#include "fake_variants.hpp"
#include "fake_wardrobe.hpp"
#include "recorded.hpp"

#include "teleport/look_at_weapon.hpp"
#include "teleport/place_list.hpp"
#include "teleport/place_weapons.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cstring>
#include <set>
#include <string>
#include <vector>

/* Somebody like the player shows a weapon or clothes, and goes again. */

using namespace ol;

namespace {

using Entities = test::FakeEntities<2>;
using ModelLoaded = test::Recorded<natives::modelLoaded>;
using OutfitLoaded = test::Recorded<natives::outfitLoaded>;
using Frozen = test::Recorded<natives::entityFreeze>;
using InVehicle = test::Recorded<natives::pedVehicle>;

constexpr uint32_t hoboLook = 0x8be3aa44;
constexpr uint32_t batLook = 0xdb02c2bc;
constexpr uint64_t jason = 0xfbf1dae41545b75d;
constexpr uint32_t number = 77;
const uint32_t place = 11;
uint32_t outside;

struct ModelTable {
    uint32_t unknown1 = 0;
    uint32_t buckets = 1; /* the table starts here */
    uint32_t unknown2 = 0;
    uint32_t count = 1;
    const uint64_t *models = &jason;
    uint64_t unknown3 = 0;
    const uint32_t *places = &place;
    uint8_t unknown4[0x38] = {};
} table;

struct State {
    int32_t made;
    int32_t given;
    uint64_t receiver; /* who got the last weapon */
    float away = 2.0F; /* metres from the player to them */
    std::vector<uintptr_t> removed;
} now;

void begin(const char *settings = "") {
    test::start(settings);
    now = {};
    Entities::use(EntityKind::Person);
    alignas(8) static uint8_t archetype[0x80];
    std::memcpy(archetype + 0x60, &jason, sizeof jason);
    constexpr uint32_t human = 0xf6a70676;
    std::memcpy(archetype + 0x70, &human, sizeof human);
    const uint8_t *const kind = archetype;
    std::memcpy(fake::playerObject + 0x20, &kind, sizeof kind);
    test::put(values::entityKind, 0x30);
    test::put(values::entityArchetype, 0x20);
    test::put(values::archetypeModel, 0x60);
    test::put(values::archetypeSpecies, 0x70);
    test::put(values::entityId, 0x9c);
    ModelLoaded::use();
    ModelLoaded::result = 1;
    OutfitLoaded::use();
    OutfitLoaded::result = 1;
    Frozen::use();
    InVehicle::use();
    test::put(natives::entityPosition, +[](NativeContext *context) {
        const Vec3 where = {.x = context->args[0].u == Entities::handle(0).lo ? now.away : 0.0F};
        std::memcpy(context->result, &where, 16);
    });
    test::put(addresses::outfitFind, +[](uint64_t /*model*/, uint32_t look) { return Outfit{.id = 1, .variant = look}; });
    test::put(addresses::outfitLoad, +[](const Outfit * /*clothes*/) {});
    test::put(addresses::outfitRelease, +[](const Outfit * /*clothes*/) {});
    test::put(addresses::personCreate, +[](const uint8_t * /*options*/) {
        now.made++;
        Entities::set(0, 0x30, EntityKind::Person);
        Entities::set(0, 0x9c, number);
        return Entities::object(0);
    });
    test::put(addresses::personAdd, +[](uintptr_t /*object*/) {});
    test::put(addresses::entityDelete, +[](uintptr_t object) { now.removed.push_back(object); });
    test::put(addresses::modelTable, &table.buckets);
    test::put(addresses::outside, &outside);
}

InventoryData bag;
uintptr_t component[4];
const uint32_t refused = 7;

void openWeapons(test::FakeVariants &variants) {
    begin();
    variants.add(20, Weapon::ShrewsburyHobo, "Backdoor Hobo", hoboLook);
    variants.add(21, Weapon::ShrewsburyHobo, "Buntosaurus Bat", batLook);
    component[3] = reinterpret_cast<uintptr_t>(&bag);
    test::put(addresses::noRequest, &refused);
    test::put(addresses::inventoryOf, +[](uint32_t of) {
        now.receiver = of;
        return reinterpret_cast<uintptr_t>(component);
    });
    test::put(addresses::inventoryAdd, +[](uint32_t *request, void * /*contents*/, const void * /*item*/,
                                           const void * /*options*/) {
        *request = 1;
        now.given++;
    });
    test::put(natives::pedHasWeapon, +[](NativeContext *context) { context->result[0].u = 1; });
    test::put(natives::pedCurrentWeapon, +[](NativeContext *context) {
        const Weapon held = Weapon::ShrewsburyHobo;
        std::memcpy(context->args[2].p, &held, sizeof held);
    });
    test::putRest(needs<weaponVariantNeeds, Inventory::weaponNeeds, showing::needs>);
    test::openMenu();
    CHECK(test::choose("Weapons"));
    CHECK(test::choose("Look at a unique weapon (test)"));
}

void showHobo() {
    CHECK(test::choose("Backdoor Hobo"));
    test::frames(60);
    CHECK_EQUAL(now.made, 1);
    CHECK_EQUAL(now.given, 1);
    CHECK(now.removed.empty());
}

} // namespace

TEST(somebodyElseGetsTheWeaponAndGoesWithTheMenu) {
    test::FakeVariants variants;
    openWeapons(variants);
    test::frames(100); /* looking through the list does nothing */
    CHECK_EQUAL(now.made, 0);
    showHobo();
    CHECK_EQUAL(now.receiver, number); /* never the player */
    CHECK_EQUAL(Frozen::args[0].u, Entities::handle(0).lo);
    CHECK_EQUAL(Frozen::args[2].i, 1);
    test::press(test::openCombo);
    test::frames(3);
    CHECK((now.removed == std::vector<uintptr_t>{Entities::object(0)}));
    test::frames(200);
    CHECK_EQUAL(now.removed.size(), 1);
}

TEST(theSameWeaponAgainTakesThemAway) {
    test::FakeVariants variants;
    openWeapons(variants);
    showHobo();
    CHECK(test::choose("Backdoor Hobo"));
    CHECK_EQUAL(now.removed.size(), 1);
    test::frames(100);
    CHECK_EQUAL(now.made, 1);
}

TEST(anotherWeaponBringsSomebodyNew) {
    test::FakeVariants variants;
    openWeapons(variants);
    showHobo();
    CHECK(test::choose("Buntosaurus Bat"));
    CHECK_EQUAL(now.removed.size(), 1);
    test::frames(60);
    CHECK_EQUAL(now.made, 2);
    CHECK_EQUAL(now.given, 2);
    test::press(test::openCombo);
    test::frames(3);
    CHECK_EQUAL(now.removed.size(), 2);
}

TEST(theyGoWhenThePlayerWalksAway) {
    test::FakeVariants variants;
    openWeapons(variants);
    showHobo();
    now.away = 40.0F;
    test::frames(2);
    CHECK_EQUAL(now.removed.size(), 1);
}

TEST(everythingOffSendsThemAwayEvenBeforeTheyCome) {
    test::FakeVariants variants;
    openWeapons(variants);
    ModelLoaded::result = 0;
    CHECK(test::choose("Backdoor Hobo"));
    test::frames(5);
    showing::feature.stop();
    CHECK(showing::feature.isBusy());
    ModelLoaded::result = 1;
    test::frames(60);
    CHECK_EQUAL(now.given, 0);
    CHECK_EQUAL(static_cast<int32_t>(now.removed.size()), now.made);
    CHECK(!showing::feature.isBusy());
}

TEST(aLoadingScreenTakesThemAwayAfterIt) {
    test::FakeVariants variants;
    openWeapons(variants);
    showHobo();
    test::game.loading = 1;
    test::frames(5);
    CHECK(now.removed.empty());
    test::game.loading = 0;
    test::frames(100);
    CHECK_EQUAL(now.removed.size(), 1);
    CHECK(!showing::feature.isBusy());
}

TEST(notFromInsideAVehicle) {
    test::FakeVariants variants;
    openWeapons(variants);
    Entities::set(1, 0x30, EntityKind::Vehicle);
    test::put(natives::pedVehicle, +[](NativeContext *context) {
        const Handle in = Entities::handle(1);
        std::memcpy(context->result, &in, sizeof in);
    });
    CHECK(test::choose("Backdoor Hobo"));
    test::frames(60);
    CHECK_EQUAL(now.made, 0);
    CHECK_EQUAL(test::game.help, "Get out of the vehicle first.");
}

/* --- The row of a special weapon ------------------------------------------------------------------ */

TEST(whoStaysOnAWeaponSeesTheRealOne) {
    test::FakeVariants variants;
    openWeapons(variants);
    const std::string help = test::game.help;
    CHECK(test::select("Backdoor Hobo"));
    test::frames(60);
    CHECK_EQUAL(now.made, 1);
    CHECK_EQUAL(now.given, 1);
    CHECK_EQUAL(now.receiver, number); /* never the player */
    CHECK_EQUAL(test::game.help, help);
    test::frames(200);
    CHECK_EQUAL(now.made, 1);
    CHECK(test::select("Buntosaurus Bat"));
    test::frames(60);
    CHECK_EQUAL(now.removed.size(), 1U);
    CHECK_EQUAL(now.made, 2);
    CHECK(test::select("Assassin Nipper .38")); /* this version of the game lacks it */
    test::frames(60);
    CHECK_EQUAL(now.removed.size(), 2U);
    CHECK_EQUAL(now.made, 2);
    CHECK(!showing::feature.isBusy());
}

TEST(weaponsThatArePassedBringNobody) {
    test::FakeVariants variants;
    openWeapons(variants);
    for (int32_t i = 0; i < 6; i++) {
        CHECK(test::select(i % 2 == 0 ? "Backdoor Hobo" : "Buntosaurus Bat"));
        test::frames(4);
    }
    CHECK_EQUAL(now.made, 0);
}

TEST(theSpecialWeaponsShowTheRealOneToo) {
    test::FakeVariants variants;
    openWeapons(variants);
    test::press(buttons::circle);
    CHECK(test::choose("Special weapons"));
    CHECK(test::choose("Shotguns (2)"));
    CHECK(test::select("Shrewsbury Hobo")); /* the favourites know it by this, the player reads Backdoor Hobo */
    fake::loadedTextures = {infoOf(Weapon::ShrewsburyHobo)->picture.name};
    test::frames(60);
    CHECK(test::shows("Has a special look")); /* on the card */
    CHECK(test::shows("somebody shows you the real one"));
    CHECK_EQUAL(now.made, 1);
    CHECK_EQUAL(now.receiver, number);
    CHECK_EQUAL(now.given, 1);
    test::press(buttons::circle);
    test::frames(3);
    CHECK_EQUAL(now.removed.size(), 1U);
}

TEST(aPlaceWithAUniqueWeaponShowsTheRealOne) {
    test::FakeVariants variants;
    openWeapons(variants);
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Teleport"));
    CHECK(test::choose("Places and collectibles"));
    CHECK(test::choose("Loot and Weapons"));
    CHECK(test::choose("Unique Weapons (144)"));
    CHECK(test::select("Backdoor Hobo"));
    test::frames(60);
    CHECK_EQUAL(now.made, 1);
    CHECK_EQUAL(now.given, 1);
    CHECK_EQUAL(now.receiver, number);
    test::press(buttons::circle);
    test::frames(3);
    CHECK_EQUAL(now.removed.size(), 1U);
}

/* The lists of places have no ids of weapons, so their names have to lead there. */
TEST(everyUniquePlaceLeadsToItsOwnWeapon) {
    test::FakeVariants variants;
    openWeapons(variants);
    std::set<std::string> without;
    int32_t found = 0;
    const CatalogGroup *unique = nullptr;
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            unique = std::string(group.name) == "Unique Weapons" ? &group : unique;
            for (const CatalogEntry &entry : group.entries) {
                const PlaceWeapon *const weapon = weaponAt(entry);
                if (weapon == nullptr || !weapon->isSpecial) {
                    CHECK(!uniqueWeaponOf(&entry));
                    continue;
                }
                const uint32_t item = uniqueItemOf(&entry);
                found += item != 0 ? 1 : 0;
                if (item == 0) {
                    without.insert(entry.name);
                }
            }
        }
    }
    CHECK_EQUAL(found, 143);
    CHECK((without == std::set<std::string>{"Ghost Ship Knife"})); /* nobody says which of the knives it is */
    CHECK(unique != nullptr);
    const CatalogEntry copy = unique->entries[0];
    CHECK(!uniqueWeaponOf(&copy) && !uniqueWeaponOf(nullptr)); /* only the rows of the lists */
}

TEST(realLooksCanBeTurnedOff) {
    test::FakeVariants variants;
    openWeapons(variants);
    test::press(buttons::circle);
    CHECK(test::choose("Show real looks in the lists"));
    CHECK(!showing::isRowShown);
    CHECK(test::choose("Look at a unique weapon (test)"));
    CHECK(test::select("Backdoor Hobo"));
    test::frames(100);
    CHECK_EQUAL(now.made, 0);
    showHobo(); /* Cross still does it */
}

TEST(crossKeepsWhoIsThereAndASecondOneSendsThemAway) {
    test::FakeVariants variants;
    openWeapons(variants);
    CHECK(test::select("Backdoor Hobo"));
    test::frames(60);
    CHECK_EQUAL(now.made, 1);
    test::press(buttons::cross);
    test::frames(60);
    CHECK_EQUAL(now.made, 1);
    CHECK(now.removed.empty());
    test::press(buttons::cross);
    test::frames(100);
    CHECK_EQUAL(now.removed.size(), 1U);
    CHECK_EQUAL(now.made, 1); /* and they do not come back by themselves */
}

TEST(aRowSaysNothingWhenNobodyCanCome) {
    test::FakeVariants variants;
    openWeapons(variants);
    const std::string help = test::game.help;
    Entities::set(1, 0x30, EntityKind::Vehicle);
    test::put(natives::pedVehicle, +[](NativeContext *context) {
        const Handle in = Entities::handle(1);
        std::memcpy(context->result, &in, sizeof in);
    });
    CHECK(test::select("Backdoor Hobo"));
    test::frames(60);
    CHECK_EQUAL(now.made, 0);
    CHECK_EQUAL(test::game.help, help);
}

TEST(turningEverythingOffEndsTheRowToo) {
    test::FakeVariants variants;
    openWeapons(variants);
    CHECK(test::select("Backdoor Hobo"));
    test::frames(60);
    CHECK_EQUAL(now.made, 1);
    turnFeaturesOff();
    CHECK_EQUAL(now.removed.size(), 1U);
    test::frames(100); /* another version waits for nobody */
    CHECK_EQUAL(now.made, 1);
    CHECK(!showing::feature.isBusy());
}

TEST(aLoadingScreenOnARowLeavesNobody) {
    test::FakeVariants variants;
    openWeapons(variants);
    CHECK(test::select("Backdoor Hobo"));
    test::frames(60);
    test::press(test::openCombo);
    test::frames(3);
    CHECK_EQUAL(now.removed.size(), 1U);
    test::openMenu(); /* on the same row */
    CHECK(test::select("Backdoor Hobo"));
    test::frames(60);
    CHECK_EQUAL(now.made, 2);
    test::game.loading = 1;
    test::frames(5);
    CHECK_EQUAL(now.removed.size(), 1U);
    test::game.loading = 0;
    test::press(test::openCombo);
    test::frames(100);
    CHECK_EQUAL(static_cast<int32_t>(now.removed.size()), now.made);
    CHECK(!showing::feature.isBusy());
}

TEST(theyStandBesideTheMenuInThePicture) {
    test::FakeVariants variants;
    openWeapons(variants);
    static const Vec3 east = {.x = 1.0F};
    static Vec3 asked;
    test::put(addresses::cameraForward, &east);
    test::put(addresses::personCreate, +[](const uint8_t *options) {
        std::memcpy(&asked, options + 0x40, sizeof(float) * 3);
        now.made++;
        Entities::set(0, 0x30, EntityKind::Person);
        Entities::set(0, 0x9c, number);
        return Entities::object(0);
    });
    CHECK(test::select("Backdoor Hobo"));
    test::frames(60);
    CHECK_EQUAL(now.made, 1);
    CHECK_EQUAL(asked.x, 2.0F);
    const Box menu = menuBoxes()[0];
    const bool isMenuRight = menu.x + (menu.width * 0.5F) > stageWidth * 0.5F;
    CHECK_EQUAL(asked.y, isMenuRight ? 1.0F : -1.0F); /* on the other side; south is to the right */
}

namespace {

constexpr uint32_t tee = 20;
constexpr uint32_t chinos = 30;
constexpr uint32_t cap = 40;
constexpr uint32_t beanie = 41;
constexpr uint32_t oldShirt = 22;

} // namespace

TEST(theDoubleWearsItAndThePlayerStaysAsTheyAre) {
    begin("clothes_shown_first=1\n");
    test::FakeWardrobe wardrobe;
    wardrobe.sell(tee, ClothesSlot::TShirts, test::FakeWardrobe::men);
    wardrobe.sell(oldShirt, ClothesSlot::Shirts, test::FakeWardrobe::men);
    wardrobe.sell(chinos, ClothesSlot::Trousers, test::FakeWardrobe::men);
    wardrobe.sell(cap, ClothesSlot::Hats, test::FakeWardrobe::men);
    wardrobe.sell(beanie, ClothesSlot::Hats, test::FakeWardrobe::men);
    wardrobe.name(cap, "Cap", "Red");
    wardrobe.name(beanie, "Beanie", "Blue");
    wardrobe.wear({tee, chinos});
    wardrobe.addOther(number, Entities::handle(0).lo, {oldShirt, chinos});
    test::put(natives::outfitLoaded, +[](NativeContext *context) { context->result[0].u = 1; });
    test::putRest(needs<Clothes::needs, showing::needs>);
    const std::vector<uint32_t> own = wardrobe.worn();
    test::openMenu();
    CHECK(test::choose("Clothes and looks"));
    CHECK(test::choose("Wardrobe"));
    CHECK(test::choose("Head"));
    CHECK(test::choose("Hats"));
    CHECK(test::choose("Cap, Red"));
    test::frames(120);
    CHECK_EQUAL(now.made, 1);
    CHECK((wardrobe.wornByOther() == std::vector<uint32_t>{tee, chinos, cap}));
    CHECK(wardrobe.worn() == own);
    CHECK(test::choose("Beanie, Blue"));
    test::frames(60);
    CHECK((wardrobe.wornByOther() == std::vector<uint32_t>{tee, chinos, beanie}));
    CHECK(test::choose("Beanie, Blue")); /* off again */
    test::frames(60);
    CHECK((wardrobe.wornByOther() == std::vector<uint32_t>{tee, chinos}));
    CHECK_EQUAL(now.made, 1);
    test::press(test::openCombo);
    test::frames(3);
    CHECK_EQUAL(now.removed.size(), 1);
    CHECK(wardrobe.worn() == own);
    CHECK_EQUAL(wardrobe.drafts, 0);
}

/* --- Clothes from the street ------------------------------------------------------------------------ */

namespace {

constexpr uint32_t navyTie = 0xc2919766;

const StreetKind &kindOf(ClothesSlot slot) {
    static const List<const StreetKind> all = streetKinds();
    return *std::ranges::find(all.begin(), all.end(), slot, &StreetKind::slot);
}

void dressStreet(test::FakeWardrobe &wardrobe) {
    wardrobe.sell(tee, ClothesSlot::TShirts, test::FakeWardrobe::men);
    wardrobe.sell(oldShirt, ClothesSlot::Shirts, test::FakeWardrobe::men);
    wardrobe.sell(chinos, ClothesSlot::Trousers, test::FakeWardrobe::men);
    wardrobe.sell(cap, ClothesSlot::Hats, test::FakeWardrobe::men);
    for (const StreetPiece &piece : kindOf(ClothesSlot::Hats).men) {
        wardrobe.add(piece.id, ClothesSlot::Hats);
    }
    wardrobe.sell(kindOf(ClothesSlot::Hats).men[0].like, ClothesSlot::Hats, test::FakeWardrobe::men);
    wardrobe.name(kindOf(ClothesSlot::Hats).men[0].like, "Baseball Cap", "Black");
    wardrobe.lend(navyTie, ClothesSlot::Neckwear, hashOf("a_m_m_aa_corporate_formal_mixed_high_00"), textKeyOf("outfit_16"));
    wardrobe.wear({tee, chinos, cap});
    wardrobe.addOther(number, Entities::handle(0).lo, {oldShirt, chinos});
    test::putRest(needs<ties::needs, showing::needs>);
}

std::vector<uint32_t> sorted(std::vector<uint32_t> ids) {
    std::ranges::sort(ids);
    return ids;
}

} // namespace

TEST(theDoubleWearsClothesFromTheStreet) {
    begin("clothes_shown_first=1\n");
    test::FakeWardrobe wardrobe;
    dressStreet(wardrobe);
    const std::vector<uint32_t> own = wardrobe.worn();
    const List<const StreetPiece> hats = kindOf(ClothesSlot::Hats).men;
    test::openMenu();
    CHECK(test::choose("Clothes and looks"));
    CHECK(test::choose("From people in the street"));
    CHECK(test::choose("Hats"));
    CHECK(test::choose("Baseball Cap 2"));
    test::frames(120);
    CHECK_EQUAL(now.made, 1);
    CHECK(sorted(wardrobe.wornByOther()) == sorted({tee, chinos, hats[1].id}));
    CHECK(wardrobe.worn() == own);
    for (int32_t i = 0; i < 8; i++) { /* more than a second later */
        test::game.clock += 200'000;
        test::frames(1);
    }
    CHECK(selectedItem()->currentIcon().texture == Icon(icons::check).texture); /* the mark is about them */
    CHECK(test::choose("Baseball Cap 3"));
    test::frames(60);
    CHECK(sorted(wardrobe.wornByOther()) == sorted({tee, chinos, hats[2].id}));
    CHECK(test::choose("Baseball Cap 3")); /* off again */
    test::frames(60);
    CHECK(sorted(wardrobe.wornByOther()) == sorted({tee, chinos}));
    CHECK_EQUAL(now.made, 1);
    CHECK(wardrobe.worn() == own);
    test::press(test::openCombo);
    test::frames(3);
    CHECK_EQUAL(now.removed.size(), 1U);
    CHECK(wardrobe.worn() == own);
    CHECK_EQUAL(wardrobe.drafts, 0);
    /* Without the switch, the player gets it. */
    test::openMenu();
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Show it on somebody else first (test)"));
    CHECK(test::choose("From people in the street"));
    CHECK(test::choose("Hats"));
    CHECK(test::choose("Baseball Cap 2"));
    test::frames(60);
    CHECK(sorted(wardrobe.worn()) == sorted({tee, chinos, hats[1].id}));
    CHECK_EQUAL(now.made, 1);
}

TEST(theDoubleWearsATieThatIsBorrowed) {
    begin("clothes_shown_first=1\n");
    test::FakeWardrobe wardrobe;
    dressStreet(wardrobe);
    const std::vector<uint32_t> own = wardrobe.worn();
    test::openMenu();
    CHECK(test::choose("Clothes and looks"));
    CHECK(test::choose("From people in the street"));
    CHECK(test::choose("Ties"));
    CHECK(test::choose("Navy, checked"));
    test::frames(200);
    CHECK_EQUAL(now.made, 1);
    CHECK(sorted(wardrobe.wornByOther()) == sorted({tee, chinos, cap, navyTie}));
    CHECK(wardrobe.worn() == own);
    CHECK(ties::isBusy());
    test::press(test::openCombo);
    test::frames(3);
    CHECK_EQUAL(now.removed.size(), 1U);
    wardrobe.addOther(number, Entities::handle(0).lo, {}); /* gone, and all they wore with them */
    test::frames(200);
    CHECK(!ties::isBusy()); /* what was borrowed is back */
    CHECK(wardrobe.worn() == own);
    CHECK(test::game.saved.find("street_tie=3264321382") == std::string::npos); /* nor does it come after a load */
}

TEST(theDoubleWearsAWholeOutfit) {
    begin("clothes_shown_first=1\n");
    test::FakeWardrobe wardrobe;
    dressStreet(wardrobe);
    fake::Keyboard::use();
    const uint32_t hat = kindOf(ClothesSlot::Hats).men[0].id;
    wardrobe.wear({oldShirt, chinos, hat});
    test::openMenu();
    CHECK(test::choose("Clothes and looks"));
    CHECK(test::choose("Saved outfits"));
    CHECK(test::choose("Save what I wear now"));
    fake::Keyboard::cancel();
    wardrobe.wear({tee, chinos, cap});
    const std::vector<uint32_t> own = wardrobe.worn();
    CHECK(test::choose("Outfit 1"));
    CHECK(test::choose("Put this outfit on"));
    test::frames(120);
    CHECK_EQUAL(now.made, 1);
    CHECK(sorted(wardrobe.wornByOther()) == sorted({oldShirt, chinos, hat}));
    CHECK(wardrobe.worn() == own);
}
