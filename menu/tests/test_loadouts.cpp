#include "check.hpp"
#include "fake_armoury.hpp"
#include "fake_keyboard.hpp"
#include "fake_variants.hpp"

#include "ol/ol.hpp"

#include <string>
#include <vector>

/* Weapons that are kept under a name, with their parts, look and ammo. */

using namespace ol;

namespace {

using test::FakeArmoury;

constexpr Weapon pistol = Weapon::KloseK17;
constexpr Weapon rifle = Weapon::Duke556;
constexpr Weapon grenade = Weapon::FragGrenade;
constexpr Weapon torch = Weapon::Flashlight;

constexpr uint32_t pistolBody = 0x701;
constexpr uint32_t rifleBody = 0x702;
constexpr uint32_t gold = 0x703; /* a special look of the pistol */
constexpr uint32_t barrel = 0x801;
constexpr uint32_t longBarrel = 0x802;
constexpr uint32_t scope = 0x803;
constexpr WeaponSlot barrels{0x21};
constexpr WeaponSlot sights{0x22};

/* The kind of ammo that the fake game has for a weapon. */
constexpr uint32_t kindOf(Weapon weapon) {
    return static_cast<uint32_t>(weapon) + 1;
}

struct Shop : FakeArmoury {
    Shop() {
        sell(pistol, pistolBody, {{barrel, barrels}});
        sell(rifle, rifleBody, {});
        sell(grenade, 0x704, {});
        sell(torch, 0x705, {});
        sellPart(longBarrel, barrels);
        sellPart(scope, sights);
        sellLook(gold);
        fake::Keyboard::use();
    }

    /* A pistol with other parts, and grenades. */
    void dress() {
        carry({.weapon = pistol, .looks = {{pistolBody, true, {{longBarrel, barrels}, {scope, sights}}}}});
        carry({.weapon = grenade, .looks = {{0x704, true, {}}}});
        ammo[kindOf(pistol)] = 120;
        ammo[kindOf(grenade)] = 7;
    }
};

void open() {
    test::openMenu();
    CHECK(test::choose("Weapons"));
    CHECK(test::choose("Saved loadouts"));
}

void save() {
    open();
    CHECK(test::choose("Save the weapons I have now"));
    CHECK_EQUAL(test::game.help, "Saved as Loadout 1.");
    fake::Keyboard::cancel();
    CHECK(test::choose("Loadout 1"));
}

} // namespace

TEST(aLoadoutComesBackWithItsPartsAndAmmo) {
    test::start();
    Shop shop;
    shop.dress();
    save();
    shop.lose();
    shop.carry({.weapon = rifle, .looks = {{rifleBody, true, {}}}});
    shop.ammo[kindOf(pistol)] = 0;
    shop.ammo[kindOf(grenade)] = 0;
    CHECK(test::choose("Give me this loadout"));
    test::frames(200);
    CHECK_EQUAL(test::game.help, "Loadout 1 is with you.");
    CHECK(shop.partsOn(pistol) == std::vector<uint32_t>({longBarrel, scope})); /* all of them in use */
    CHECK(shop.find(grenade) != nullptr);
    CHECK(shop.find(rifle) != nullptr); /* this one stays */
    CHECK_EQUAL(shop.ammo[kindOf(pistol)], 120);
    CHECK_EQUAL(shop.ammo[kindOf(grenade)], 7);
}

TEST(aLoadoutTakesOffPartsThatItDoesNotHave) {
    test::start();
    Shop shop;
    shop.carry({.weapon = pistol, .looks = {{pistolBody, true, {{barrel, barrels}}}}});
    shop.ammo[kindOf(pistol)] = 10;
    save();
    shop.lose();
    shop.dress(); /* more ammo than in the loadout, which stays */
    CHECK(test::choose("Give me this loadout"));
    test::frames(200);
    CHECK(shop.partsOn(pistol) == std::vector<uint32_t>({barrel}));
    CHECK_EQUAL(shop.ammo[kindOf(pistol)], 120);
    CHECK_EQUAL(shop.given, 0);
}

TEST(onlyThisLoadoutStoresOwnWeaponsAndTakesTheOthers) {
    test::start();
    Shop shop;
    shop.dress();
    save();
    shop.carry({.weapon = rifle, .owner = FakeArmoury::me, .looks = {{rifleBody, true, {}}}});
    shop.carry({.weapon = torch, .looks = {{0x705, true, {}}}});
    shop.carry({.weapon = Weapon::Molotov, .looks = {{0x706, true, {}}}});
    CHECK(test::choose("Only this loadout"));
    CHECK_EQUAL(test::game.help, "Press again to leave your other weapons and take Loadout 1.");
    test::frames(20);
    CHECK_EQUAL(shop.stored + shop.removed, 0);
    test::press(buttons::cross);
    test::frames(200);
    CHECK_EQUAL(shop.stored, 1);
    CHECK_EQUAL(shop.removed, 1);
    CHECK(shop.find(rifle) == nullptr);
    CHECK(shop.find(Weapon::Molotov) == nullptr);
    CHECK(shop.find(torch) != nullptr); /* a tool */
    CHECK(shop.find(pistol) != nullptr);
}

TEST(aWeaponThatTheGameKeepsDoesNotHoldUpTheLoadout) {
    test::start();
    Shop shop;
    shop.dress();
    save();
    shop.lose();
    shop.carry({.weapon = rifle, .looks = {{rifleBody, true, {}}}});
    shop.isStuck = true;
    CHECK(test::choose("Only this loadout"));
    test::press(buttons::cross);
    test::frames(400);
    CHECK_EQUAL(test::game.help, "Loadout 1 is with you. You kept others that the game did not take.");
    CHECK(shop.find(pistol) != nullptr);
}

TEST(aLoadoutShowsTheLookThatWasSaved) {
    test::start();
    Shop shop;
    shop.carry({.weapon = pistol, .looks = {{pistolBody, false, {{barrel, barrels}}}, {gold, true, {}}}});
    save();
    shop.lose();
    shop.carry({.weapon = pistol, .looks = {{pistolBody, true, {{barrel, barrels}}}, {gold, false, {}}}});
    CHECK(test::choose("Give me this loadout"));
    test::frames(100);
    CHECK(shop.guns[0].looks[1].isUsed);
    CHECK(!shop.guns[0].looks[0].isUsed);
    shop.lose(); /* now the game only has the ordinary one to give */
    CHECK(test::choose("Give me this loadout"));
    test::frames(100);
    CHECK_EQUAL(test::game.help, "Loadout 1 is with you. 1 looks different.");
}

TEST(aLoadoutChangesTheGunInTheHandsAndNotOneOfSomebodyElse) {
    test::start();
    Shop shop;
    shop.dress();
    save();
    shop.lose();
    shop.carry({.weapon = pistol, .carrier = 0xc0000102, .looks = {{pistolBody, true, {{barrel, barrels}}}}});
    CHECK(test::choose("Give me this loadout"));
    test::frames(200);
    CHECK(shop.partsOn(pistol) == std::vector<uint32_t>({longBarrel, scope}));
    CHECK_EQUAL(shop.guns[0].looks[0].parts[0].id, barrel);
}

TEST(tellsWhichWeaponsOfALoadoutTheGameRefused) {
    test::start();
    Shop shop;
    shop.dress();
    save();
    shop.lose();
    shop.refused = {pistol};
    CHECK(test::choose("Give me this loadout"));
    test::frames(200);
    CHECK_EQUAL(test::game.help, "Loadout 1 is with you. The game did not add 1 weapon.");
    CHECK(shop.find(grenade) != nullptr);
}

TEST(aLoadingScreenAndEverythingOffStopALoadout) {
    for (const bool isLoading : {true, false}) {
        test::start();
        Shop shop;
        shop.dress();
        save();
        shop.lose();
        CHECK(test::choose("Give me this loadout"));
        test::game.help.clear();
        if (isLoading) {
            test::game.loading = 1;
            test::frames(5);
            test::game.loading = 0;
        } else {
            for (int32_t i = 0; i < 4; i++) {
                test::press(buttons::circle);
            }
            test::openMenu();
            shop.lose();
            shop.given = 0;
            CHECK(test::choose("Turn everything off"));
        }
        const int32_t given = shop.given;
        test::frames(200);
        CHECK_EQUAL(shop.given, given);
    }
}

TEST(aLoadoutIsThereAtTheNextStart) {
    std::string saved;
    {
        test::start();
        Shop shop;
        shop.dress();
        open();
        CHECK(test::choose("Save the weapons I have now"));
        fake::Keyboard::confirm("Bank job");
        for (int32_t i = 0; i < 4; i++) {
            test::press(buttons::circle);
        }
        test::frames(5);
        saved = test::game.saved;
    }
    test::start(saved.c_str());
    Shop shop;
    open();
    CHECK(test::choose("Bank job"));
    CHECK(test::shows("2 weapons"));
    CHECK(test::choose("Give me this loadout"));
    test::frames(200);
    CHECK(shop.partsOn(pistol) == std::vector<uint32_t>({longBarrel, scope}));
    CHECK(test::choose("Delete this loadout"));
    test::press(buttons::cross);
    test::frames(3);
    CHECK(!test::shows("Bank job"));
}

TEST(aLoadoutFromABrokenFileGivesNothing) {
    /* A weapon with more parts than there are numbers. */
    test::start("loadout0=1111111111113fffff\nloadout_name0=Odd\n");
    Shop shop;
    open();
    CHECK(test::choose("Odd"));
    CHECK(test::shows("0 weapons"));
    CHECK(test::choose("Give me this loadout"));
    test::frames(60);
    CHECK_EQUAL(shop.given, 0);
}

namespace {

constexpr Weapon revolver = Weapon::WorthamWCR1;
constexpr Weapon smallGun = Weapon::WorthamW10;

/* A pistol in the loadout, and two other small guns in both places. */
void fillPlaces(Shop &shop, uint32_t ownerOfFirst, uint32_t ownerOfSecond) {
    shop.carry({.weapon = pistol, .looks = {{pistolBody, true, {}}}});
    save();
    shop.lose();
    shop.sharing = {pistol, revolver, smallGun};
    shop.carry({.weapon = rifle, .looks = {{rifleBody, true, {}}}});
    shop.carry({.weapon = revolver, .owner = ownerOfFirst, .looks = {{0x711, true, {}}}});
    shop.carry({.weapon = smallGun, .owner = ownerOfSecond, .looks = {{0x712, true, {}}}});
}

} // namespace

TEST(aBorrowedGunOfTheSameSizeMakesRoomForTheSavedOne) {
    test::start();
    Shop shop;
    fillPlaces(shop, FakeArmoury::me, 0);
    CHECK(test::choose("Give me this loadout"));
    test::frames(200);
    CHECK(shop.find(pistol) != nullptr);
    CHECK(shop.find(revolver) != nullptr);
    CHECK(shop.find(smallGun) == nullptr);
    CHECK(shop.find(rifle) != nullptr);
    CHECK_EQUAL(shop.removed, 1);
    CHECK_EQUAL(shop.stored, 0);
    CHECK_EQUAL(test::game.help, "Loadout 1 is with you. Borrowed and gone to make room: Wortham W-10.");
}

TEST(anOwnGunThatMakesRoomGoesIntoStorage) {
    test::start();
    Shop shop;
    fillPlaces(shop, FakeArmoury::me, FakeArmoury::me);
    CHECK(test::choose("Give me this loadout"));
    test::frames(200);
    CHECK(shop.find(pistol) != nullptr);
    CHECK_EQUAL(shop.stored, 1);
    CHECK_EQUAL(shop.removed, 0);
    CHECK_EQUAL(test::game.help, "Loadout 1 is with you. Put into storage to make room: Wortham WCR1.");
}

TEST(nothingMakesRoomDuringAMission) {
    test::start();
    Shop shop;
    fillPlaces(shop, 0, 0);
    static const uint8_t isOn = 1;
    test::put(menu::addresses::missionFlag, &isOn);
    CHECK(test::choose("Give me this loadout"));
    test::frames(200);
    CHECK_EQUAL(shop.removed + shop.stored, 0);
    CHECK_EQUAL(test::game.help, "Loadout 1 is with you. The game did not add 1 weapon.");
}

TEST(aGunThatStaysDoesNotHoldUpTheRest) {
    test::start();
    Shop shop;
    fillPlaces(shop, 0, 0);
    shop.isStuck = true;
    CHECK(test::choose("Give me this loadout"));
    test::frames(400);
    CHECK_EQUAL(test::game.help,
                "Loadout 1 is with you. The game did not add 1 weapon. You kept others that the game did not take.");
}

/* The player can have one of each weapon only. */
TEST(theSpecialOneTakesThePlaceOfTheOrdinaryOne) {
    for (const bool isSoldOut : {false, true}) {
        test::start();
        test::FakeVariants variants;
        variants.add(5, pistol, "Golden K17", gold);
        Shop shop;
        shop.sellSpecial(5, pistol, gold);
        shop.carry({.weapon = pistol, .looks = {{gold, true, {}}}});
        shop.ammo[kindOf(pistol)] = 20;
        save();
        shop.lose();
        shop.carry({.weapon = pistol, .looks = {{pistolBody, true, {{barrel, barrels}}}}});
        shop.ammo[kindOf(pistol)] = 90;
        shop.isSpecialSoldOut = isSoldOut;
        CHECK(test::choose("Give me this loadout"));
        test::frames(400);
        CHECK(shop.find(pistol) != nullptr); /* never without one */
        CHECK_EQUAL(shop.guns.size(), 1U);
        CHECK_EQUAL(shop.find(pistol)->looks[0].id, isSoldOut ? pistolBody : gold);
        CHECK_EQUAL(shop.ammo[kindOf(pistol)], 90);
        CHECK_EQUAL(test::game.help,
                    isSoldOut ? "Loadout 1 is with you. 1 looks different." : "Loadout 1 is with you.");
    }
}

TEST(theSpecialOneThatIsThereStays) {
    test::start();
    test::FakeVariants variants;
    variants.add(5, pistol, "Golden K17", gold);
    Shop shop;
    shop.sellSpecial(5, pistol, gold);
    shop.carry({.weapon = pistol, .looks = {{gold, true, {}}}});
    save();
    CHECK(test::choose("Give me this loadout"));
    test::frames(200);
    CHECK_EQUAL(shop.removed + shop.stored + shop.given, 0);
}
