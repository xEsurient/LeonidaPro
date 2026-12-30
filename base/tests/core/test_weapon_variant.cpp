#include "check.hpp"
#include "fake_variants.hpp"

/* Special weapons, from a table like the game's. */

using namespace ol;
using test::FakeVariants;

TEST(findsTheSpecialWeapons) {
    test::startWithoutHud();
    FakeVariants fake;
    fake.addOrdinary(10, Weapon::KloseK17);
    fake.add(20, Weapon::KloseK17, "Klose K17 Night Hawk");
    fake.add(30, Weapon::Basketball, "");
    fake.add(40, Weapon::KloseK17, "Not there");
    fake.unloadLast();

    WeaponVariant room[mostWeaponVariants];
    const List<const WeaponVariant> found = weaponVariants(room);
    CHECK_EQUAL(found.size(), 2);
    CHECK_EQUAL(found[0].id, 20);
    CHECK(found[0].weapon == Weapon::KloseK17);
    CHECK_EQUAL(nameOf(found[0]), "Klose K17 Night Hawk");
    CHECK(found[1].weapon == Weapon::Basketball);
    CHECK(nameOf(found[1]) == nullptr);
}

TEST(takesABareWeaponFromTheShop) {
    test::startWithoutHud();
    CHECK(!shopVariantOfBare(Weapon::HawkAndLittleMorgan));
    FakeVariants fake;
    fake.add(5, Weapon::HawkAndLittleMorgan, "Special");
    fake.addOrdinary(10, Weapon::HawkAndLittleMorgan);
    fake.addOrdinary(11, Weapon::KloseK17);
    fake.setUsualParts(Weapon::KloseK17, 7);
    CHECK_EQUAL(shopVariantOfBare(Weapon::HawkAndLittleMorgan).id, 10);
    CHECK(!shopVariantOfBare(Weapon::KloseK17));
    CHECK(!shopVariantOfBare(Weapon::Basketball));
}

TEST(givesABareWeaponWithItsParts) {
    static uint32_t variant;
    static uint32_t weapon;
    static uint8_t component[0x20];
    static uint8_t inventory[0x100];
    static uint32_t refused = 99;
    test::startWithoutHud();
    FakeVariants fake;
    fake.addOrdinary(10, Weapon::HawkAndLittleMorgan);
    fake.addOrdinary(11, Weapon::KloseK17);
    fake.setUsualParts(Weapon::KloseK17, 7);
    void *const all = inventory;
    std::memcpy(component + 0x18, &all, sizeof all);
    test::put(addresses::inventoryOf, +[](uint32_t /*number*/) { return reinterpret_cast<uintptr_t>(component); });
    test::put(addresses::lockEnter, +[](uintptr_t /*lock*/) {});
    test::put(addresses::lockLeave, +[](uintptr_t /*lock*/) {});
    test::put(addresses::inventoryAdd, +[](uint32_t *request, void * /*contents*/, const uint8_t *item, const void * /*options*/) {
        *request = 1;
        std::memcpy(&variant, item + 0x60, sizeof variant);
        std::memcpy(&weapon, item + 0x64, sizeof weapon);
    });
    test::put(addresses::noRequest, &refused);
    test::putRest(needs<Inventory::weaponNeeds>);
    CHECK(Player::current().inventory().giveWeapon(Weapon::HawkAndLittleMorgan));
    CHECK_EQUAL(variant, 10);
    CHECK_EQUAL(weapon, 0);
    CHECK(Player::current().inventory().giveWeapon(Weapon::KloseK17));
    CHECK_EQUAL(variant, 0);
    CHECK_EQUAL(weapon, static_cast<uint32_t>(Weapon::KloseK17));
}

TEST(keepsToTheRoomForSpecialWeapons) {
    test::startWithoutHud();
    FakeVariants fake;
    fake.add(20, Weapon::KloseK17, "One");
    fake.add(30, Weapon::KloseK17, "Two");
    WeaponVariant room[1];
    CHECK_EQUAL(weaponVariants(room).size(), 1);
}

TEST(hasNoSpecialWeaponsWithoutTheTable) {
    test::startWithoutHud();
    WeaponVariant room[4];
    CHECK_EQUAL(weaponVariants(room).size(), 0);
}
