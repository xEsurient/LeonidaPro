#include "core/tasks.hpp"
#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_keyboard.hpp"
#include "fake_variants.hpp"
#include "game.hpp"
#include "recorded.hpp"
#include "core/row_id.hpp"
#include "core/row_path.hpp"
#include "items/giving.hpp"
#include "items/ground.hpp"
#include "items/worn_bag.hpp"
#include "weapons/drop.hpp"

#include "ol/ol.hpp"

#include <cstring>
#include <string>
#include <vector>

using namespace ol;

/* Weapons that the player drops. */

namespace {

using Has = test::Recorded<natives::pedHasWeapon>;
using Equip = test::Recorded<natives::pedEquipWeapon>;
using CanSwitch = test::Recorded<natives::pedCanSwitchWeapon>;
using Drop = test::Recorded<menu::natives::pedDropWeapon>;
using InVehicle = test::Recorded<natives::pedVehicle>;

Weapon held;

void start() {
    test::start();
    Has::use();
    Equip::use();
    CanSwitch::use();
    Drop::use();
    InVehicle::use();
    held = Weapon::None;
    test::put(
        natives::pedCurrentWeapon,
        +[](NativeContext *context) { std::memcpy(context->args[2].p, &held, sizeof held); });
    test::frame(); /* the features start with the first one */
}

} // namespace

TEST(dropsAWeaponOnceItIsInTheHands) {
    start();
    Has::result = 1;
    dropWeapon(Weapon::Duke1922, 0);
    test::frames(35);
    CHECK_EQUAL(Equip::count, 1);
    CHECK_EQUAL(Drop::count, 0);
    held = Weapon::Duke1922;
    test::frames(30);
    CHECK_EQUAL(Drop::count, 1);
    CHECK_EQUAL(Drop::args[2].u, 1);
    CHECK_EQUAL(Drop::args[3].u, 0);
    Has::result = 0;
    held = Weapon::None;
    test::frames(90);
    CHECK_EQUAL(Drop::count, 1);
    CHECK(test::game.help.find("on the ground") != std::string::npos);
}

TEST(givesUpWhenAWeaponCannotBeDropped) {
    start();
    Has::result = 1;
    held = Weapon::Duke1922;
    dropWeaponInHands();
    test::frames(400);
    const int32_t tries = Drop::count;
    CHECK(tries > 0);
    CHECK(tries < 10);
    CHECK(test::game.help.find("keep it") != std::string::npos);
    test::frames(100);
    CHECK_EQUAL(Drop::count, tries);
}

TEST(anotherSaveDropsNothing) {
    start();
    Has::result = 1;
    dropWeapon(Weapon::Duke1922, 0);
    test::frames(5);
    test::game.loading = 1;
    test::frames(3);
    test::game.loading = 0;
    held = Weapon::Duke1922;
    test::frames(120);
    CHECK_EQUAL(Equip::count, 0);
    CHECK_EQUAL(Drop::count, 0);
}

TEST(dropsNothingWithEmptyHands) {
    start();
    dropWeaponInHands();
    test::frames(100);
    CHECK_EQUAL(Drop::count, 0);
}

/* --- Items -------------------------------------------------------------------------------------- */

namespace {

using Objects = test::FakeEntities<2>;
using ModelRequest = test::Recorded<natives::modelRequest>;
using ModelLoaded = test::Recorded<natives::modelLoaded>;
using ModelRelease = test::Recorded<natives::modelRelease>;
using Keep = test::Recorded<natives::entityKeep>;
using RayStart = test::Recorded<natives::rayStart>;

constexpr auto someItem = static_cast<ItemId>(0x1234);
constexpr uint64_t duffelBag = 0xcc8b2ec5037e818d;
constexpr size_t archetypeField = 0x20;
constexpr size_t placeField = 0x70;
constexpr size_t numberField = 0x9c;
constexpr uint32_t refused = 7;

InventoryData bag;
uintptr_t component[4];
alignas(8) uint8_t archetype[0x80];
const uint32_t objectQueue[8] = {0, 0, 0, 0, 0, 0, 0, 4};
const void *queuePointer = objectQueue;

struct World {
    Vec3 player;
    Vec3 object;
    uint64_t model;
    int32_t gives;
    int64_t amount;
    uint32_t answer;
    bool isThere;
    int32_t removals;
    int32_t bagGives;
    bool givesBag;
    bool isSilent; /* adds the item, but answers with no request */
    bool isRemoval;
    int32_t has;
    bool hasBag;
    int32_t room = 1000; /* for loot */
    int32_t moves;
    bool staysSecond;
} world;

/* What Lucia and Jason have: the root has their weapons and a car, and a place that 1.28 put a bag in. */
struct Thing {
    uint64_t unknown1 = 0;
    const void *children = nullptr;
    uint64_t childCount = 0;
    uint64_t amount = 1;
    uint64_t id[2] = {};
    const Thing *parent = nullptr;
    const uint32_t *info = nullptr;
    uint32_t slot = 0;
    uint32_t state = 0;
};
static_assert(sizeof(Thing) == 0x48);

constexpr uint32_t stuckSlot = 0x018917f9;
constexpr uint32_t trunkSlot = 0x334bdc73;
constexpr uint32_t backSlot = 0x2a0de6f6;
constexpr uint32_t secondSlot = 0x42ed18b0;
constexpr uint32_t characterInfo[4] = {0, 0, 0x4f31c2d3};
constexpr uint32_t holderInfo[4] = {0, 0, 0xadd53a2d};
constexpr int32_t manyItems = 70; /* a real character has more than 64 */
constexpr uint32_t rootInfo[4] = {0, 0, 0x48c58e62};
constexpr uint32_t otherInfo[4] = {0, 0, 0x1234};
constexpr uint32_t bagInfo[4] = {0, 0, static_cast<uint32_t>(ItemId::StashBag)};

struct Tree { /* it points into itself, so never copy it */
    Thing root = {.id = {77, 78}, .info = rootInfo};
    Thing character = {.parent = &root, .info = characterInfo};
    Thing weapon = {.parent = &character, .info = otherInfo};
    Thing holder = {.id = {200, 201}, .parent = &character, .info = holderInfo};
    Thing worn = {.id = {300, 301}, .parent = &holder, .info = bagInfo, .slot = backSlot};
    Thing car = {.parent = &root, .info = otherInfo};
    Thing inTrunk = {.parent = &car, .info = bagInfo, .slot = trunkSlot};
    Thing stuck = {.id = {100, 101}, .parent = &root, .info = bagInfo, .slot = stuckSlot};
    const Thing *ofRoot[3] = {&character, &car, &stuck};
    const Thing *ofCar[1] = {&inTrunk};
    const Thing *ofCharacter[manyItems] = {};
    const Thing *ofHolder[1] = {&worn};
    const Thing *listed[1] = {&weapon};
} tree;

void addStuckBag() {
    tree.root.childCount = 3;
}

void addBagInTrunk() {
    tree.car.childCount = 1;
    world.hasBag = true;
}

void wearBag() {
    tree.holder.childCount = 1;
    world.hasBag = true;
}

constexpr int32_t changeNumber = 5;

void addToChange(NativeContext *context) {
    const auto *const change = static_cast<const uint32_t *>(context->args[1].p);
    CHECK_EQUAL(context->args[0].i, changeNumber);
    world.isRemoval = change[5] == static_cast<uint32_t>(ItemId::StashBag);
    if (!world.isRemoval) {
        CHECK_EQUAL(change[9], static_cast<uint32_t>(ItemId::StashBag));
        CHECK_EQUAL(change[10], 1U);
        CHECK_EQUAL(change[12], 200U); /* in the holder of this character */
        CHECK_EQUAL(change[14], 201U);
        CHECK_EQUAL(change[15], backSlot);
        world.bagGives++;
        return;
    }
    CHECK_EQUAL(change[5], static_cast<uint32_t>(ItemId::StashBag));
    CHECK_EQUAL(change[7], 100U); /* the stuck one */
    CHECK_EQUAL(change[9], 101U);
    world.removals++;
}

int32_t createObject(const void * /*queue*/, const uint8_t *options) {
    std::memcpy(&world.model, options + 0x60, sizeof world.model);
    std::memcpy(&world.object, options + 0x40, sizeof(float) * 3);
    std::memcpy(archetype + 0x60, &world.model, sizeof world.model);
    const void *const type = archetype;
    Objects::set(0, archetypeField, type);
    Objects::set(0, numberField, 9U);
    Objects::set(0, placeField, world.object);
    world.isThere = true;
    return 0;
}

void position(NativeContext *context) {
    const bool isPlayer = std::memcmp(context->args, &fake::player, sizeof fake::player) == 0;
    std::memcpy(context->result, isPlayer ? &world.player : &world.object, sizeof(Vec3));
}

void startWithItems() {
    start();
    world = {.player = fake::playerPosition, .object = {}, .model = 0, .gives = 0, .amount = 0, .answer = 3, .isThere = false};
    ModelRequest::use();
    ModelLoaded::use();
    ModelLoaded::result = 1;
    ModelRelease::use();
    Keep::use();
    RayStart::use();
    Objects::use(EntityKind::Object);
    tree.car.childCount = 0;
    tree.stuck.childCount = 0;
    tree.root.children = tree.ofRoot;
    tree.root.childCount = 2;
    tree.car.children = tree.ofCar;
    tree.holder.children = tree.ofHolder;
    tree.holder.childCount = 0;
    tree.worn.slot = backSlot;
    tree.worn.id[1] = 301;
    world.moves = 0;
    test::put(
        natives::inventoryMove, +[](NativeContext *context) {
            const auto *const what = static_cast<const uint32_t *>(context->args[2].p);
            const auto *const into = static_cast<const uint32_t *>(context->args[4].p);
            CHECK_EQUAL(context->argumentCount, 7);
            CHECK_EQUAL(what[1], 300U);
            CHECK_EQUAL(what[3], 301U);
            CHECK_EQUAL(context->args[3].u, 1U);
            CHECK_EQUAL(into[1], 200U);
            CHECK_EQUAL(static_cast<uint32_t>(context->args[5].u), backSlot);
            CHECK(context->args[6].p != nullptr);
            world.moves++;
            if (!world.staysSecond) {
                tree.worn.slot = backSlot;
                tree.worn.id[1] = 302; /* a new id */
            }
            context->result[0].u = 1;
        });
    tree.character.children = tree.ofCharacter;
    tree.character.childCount = manyItems;
    for (const Thing *&item : tree.ofCharacter) {
        item = &tree.weapon;
    }
    tree.ofCharacter[manyItems - 1] = &tree.holder;
    bag.items = reinterpret_cast<uintptr_t>(tree.listed);
    bag.count = 1;
    test::put(natives::inventoryChangeBegin, +[](NativeContext *context) { context->result[0].i = changeNumber; });
    test::put(natives::inventoryChangeAdd, addToChange);
    test::put(
        natives::inventoryChangeCommit, +[](NativeContext *context) {
            context->result[0].u = world.answer;
            if (world.isRemoval) {
                tree.root.childCount = 2; /* only the stuck one is ever taken */
            } else if (world.givesBag) {
                wearBag();
            }
        });
    test::put(natives::entityPosition, position);
    test::put(
        natives::rayResult, +[](NativeContext *context) {
            constexpr int32_t nothingHit = 0;
            std::memcpy(context->args[1].p, &nothingHit, sizeof nothingHit);
            context->result[0].u = 2;
        });
    test::put(addresses::noRequest, &refused);
    test::put(addresses::objectCreate, createObject);
    test::put(addresses::objectNumber, +[](uint32_t *number) { *number = 0; });
    test::put(addresses::objectQueue, &queuePointer);
    test::put(values::entityArchetype, archetypeField);
    test::put(values::entityPlace, placeField);
    test::put(values::entityCell, 0x7c);
    test::put(values::entityId, numberField);
    test::put(values::archetypeModel, 0x60);
    component[3] = reinterpret_cast<uintptr_t>(&bag);
    test::put(addresses::inventoryOf, +[](uint32_t /*number*/) { return reinterpret_cast<uintptr_t>(component); });
    test::put(
        addresses::inventoryGive,
        +[](uint32_t *request, const InventoryData * /*to*/, ItemId item, int64_t amount) {
            CHECK(item == someItem);
            world.gives++;
            if (world.has + amount > world.room || tree.worn.slot == secondSlot) { /* all or nothing */
                *request = world.isSilent ? 0 : world.answer;
                return;
            }
            world.has += world.hasBag ? static_cast<int32_t>(amount) : 0;
            world.amount = amount;
            *request = world.isSilent ? 0 : world.answer;
        });
}

} // namespace

TEST(anItemIsPickedUpByWalkingToIt) {
    startWithItems();
    ground::put(someItem, 5);
    test::frames(30);
    CHECK(world.isThere);
    CHECK_EQUAL(world.model, duffelBag); /* it has no model of its own */
    CHECK_EQUAL(Keep::count, 1);
    CHECK_EQUAL(world.gives, 0); /* not from where the player stands */
    world.player = world.object;
    test::frames(12);
    CHECK_EQUAL(world.gives, 1);
    CHECK_EQUAL(world.amount, 5);
    CHECK(test::game.help.find("Picked up") != std::string::npos);
    test::frames(60);
    CHECK_EQUAL(world.gives, 1);
}

TEST(aRefusedItemStaysAndIsTriedAgainLater) {
    startWithItems();
    world.answer = refused;
    ground::put(someItem, 1);
    test::frames(30);
    world.player = world.object;
    test::frames(60);
    CHECK_EQUAL(world.gives, 1); /* not again and again */
    world.player = fake::playerPosition;
    test::frames(12);
    world.answer = 3;
    world.player = world.object;
    test::frames(12);
    CHECK_EQUAL(world.gives, 2);
    CHECK(test::game.help.find("Picked up") != std::string::npos);
}

TEST(whatIsTakenAwayGivesNothing) {
    startWithItems();
    ground::put(someItem, 1);
    test::frames(30);
    ground::clear();
    world.player = world.object;
    test::frames(60);
    CHECK_EQUAL(world.gives, 0);
}

/* --- Items for a stash bag ---------------------------------------------------------------------- */

namespace {

alignas(8) uint8_t catalog[0x68];
alignas(8) uint8_t entry[0x68];
const void *catalogPointer = catalog;

void startWithLoot(int32_t amount = 2) {
    startWithItems();
    constexpr auto id = static_cast<uint32_t>(someItem);
    constexpr uint32_t loot = 0xfe403402;
    constexpr uint16_t size = 1;
    const void *const entries = entry;
    std::memcpy(entry, &id, sizeof id);
    std::memcpy(entry + 0x18, &loot, sizeof loot);
    std::memcpy(catalog + 0x58, &entries, sizeof entries);
    std::memcpy(catalog + 0x60, &size, sizeof size);
    test::put(addresses::itemCatalog, &catalogPointer);
    test::putRest(needs<Gun::partNeeds>);
    test::put(addresses::inventoryAmount, +[](const void * /*contents*/, ItemId item) {
        return item == someItem ? world.has : item == ItemId::StashBag && world.hasBag ? 1 : 0;
    });
    ground::put(someItem, amount);
    test::frames(30);
    world.player = world.object;
}

void second(int32_t halves) {
    for (int32_t i = 0; i < halves * 30; i++) {
        test::game.clock += 16'667;
        test::frame();
    }
}

} // namespace

TEST(lootComesWithABagWhenThereIsNone) {
    startWithLoot();
    world.givesBag = true;
    second(6);
    CHECK_EQUAL(world.bagGives, 1);
    CHECK_EQUAL(world.gives, 1);
    CHECK_EQUAL(world.has, 2);
    CHECK(test::game.help.find("Picked up") != std::string::npos);
    second(6);
    CHECK_EQUAL(world.gives, 1);
}

TEST(lootGoesInTheBagOnTheBack) {
    startWithLoot();
    wearBag();
    second(6);
    CHECK_EQUAL(world.bagGives, 0);
    CHECK_EQUAL(world.has, 2);
    CHECK(test::game.help.find("Picked up") != std::string::npos);
}

TEST(lootThatArrivedIsNotRefused) {
    startWithLoot();
    wearBag();
    world.isSilent = true;
    second(6);
    CHECK_EQUAL(world.gives, 1);
    CHECK_EQUAL(world.has, 2);
    CHECK(test::game.help.find("Picked up") != std::string::npos);
}

TEST(givesABagAndTakesTheStuckOneFirst) {
    startWithLoot();
    ground::clear();
    addBagInTrunk(); /* which is no reason to give none */
    addStuckBag();
    world.givesBag = true;
    const Inventory inventory = Player::current().inventory();
    CHECK_EQUAL(inventory.stashBags().worn, 0);
    test::openMenu();
    CHECK(test::choose("Items"));
    CHECK(test::choose("Give me a stash bag"));
    second(5);
    CHECK_EQUAL(world.removals, 1);
    CHECK_EQUAL(world.bagGives, 1);
    CHECK(!inventory.stashBags().isStuck);
    CHECK_EQUAL(inventory.stashBags().worn, 1);
    CHECK_EQUAL(inventory.stashBags().all, 2);
    CHECK(test::game.help.find("You have a stash bag") != std::string::npos);
    CHECK(test::choose("Give me a stash bag"));
    second(5);
    CHECK_EQUAL(world.bagGives, 1); /* one is enough */
}

TEST(anotherSaveGetsNoBagThatWasOnItsWay) {
    startWithLoot();
    ground::clear();
    addStuckBag();
    world.givesBag = true;
    test::openMenu();
    CHECK(test::choose("Items"));
    CHECK(test::choose("Give me a stash bag"));
    test::game.loading = 1; /* before the stuck one is gone */
    test::frames(3);
    test::game.loading = 0;
    second(10);
    CHECK_EQUAL(world.bagGives, 0);
    test::openMenu(); /* and it is not busy for good */
    CHECK(test::choose("Give me a stash bag"));
    second(5);
    CHECK_EQUAL(world.bagGives, 1);
}

TEST(saysWhenTheGameGivesNoBag) {
    startWithLoot();
    ground::clear();
    test::openMenu();
    CHECK(test::choose("Items"));
    CHECK(test::choose("Give me a stash bag"));
    second(5);
    CHECK_EQUAL(world.bagGives, 1);
    CHECK(test::game.help.find("did not put") != std::string::npos);
}

TEST(tellsWhenLootEndedUpInATrunk) {
    startWithLoot();
    addBagInTrunk(); /* and the game puts none on the back */
    second(6);
    CHECK_EQUAL(world.gives, 1);
    CHECK_EQUAL(world.has, 2);
    CHECK(test::game.help.find("in the trunk") != std::string::npos);
    second(4);
    CHECK_EQUAL(world.gives, 1); /* and it no longer lies there */
}

TEST(lootStaysOnTheGroundWithoutABag) {
    startWithLoot();
    second(6);
    CHECK_EQUAL(world.has, 0);
    CHECK(test::game.help.find("needs a stash bag") != std::string::npos);
    world.player = fake::playerPosition;
    second(1);
    addBagInTrunk();
    world.player = world.object;
    second(6);
    CHECK_EQUAL(world.has, 2);
}

TEST(takesAwayTheStuckBag) {
    startWithLoot();
    ground::clear();
    addBagInTrunk();
    addStuckBag();
    const Inventory inventory = Player::current().inventory();
    CHECK_EQUAL(inventory.stashBags().all, 2);
    CHECK(inventory.stashBags().isStuck);
    test::openMenu();
    CHECK(test::choose("Items"));
    CHECK(test::choose("Take away the stuck stash bag"));
    second(3);
    CHECK_EQUAL(world.removals, 1);
    CHECK_EQUAL(inventory.stashBags().all, 1); /* the one in the trunk stays */
    CHECK(!inventory.stashBags().isStuck);
    CHECK(test::game.help.find("is gone") != std::string::npos);
    CHECK(test::choose("Take away the stuck stash bag"));
    CHECK_EQUAL(world.removals, 1);
    CHECK(test::game.help.find("no stuck bag") != std::string::npos);
}

TEST(keepsAStuckBagWithSomethingInIt) {
    startWithLoot();
    ground::clear();
    addStuckBag();
    tree.stuck.childCount = 1;
    test::openMenu();
    CHECK(test::choose("Items"));
    CHECK(test::choose("Take away the stuck stash bag"));
    second(3);
    CHECK_EQUAL(world.removals, 0);
    CHECK(test::game.help.find("did not take") != std::string::npos);
}

TEST(doesNotGiveASpecialWeaponOverAnOrdinaryOne) {
    start();
    test::FakeVariants fake;
    fake.add(20, Weapon::KloseK17, "Klose K17 Night Hawk");
    test::putRest(needs<weaponVariantNeeds, Inventory::weaponNeeds>);
    Has::result = 1;
    test::openMenu();
    CHECK(test::choose("Weapons"));
    CHECK(test::choose("Special weapons"));
    const std::string group = std::string(nameOf(infoOf(Weapon::KloseK17)->kind)) + " (1)";
    CHECK(test::choose(group.c_str()));
    CHECK(test::choose("Klose K17 Night Hawk"));
    CHECK(test::game.help.find("Drop that one first") != std::string::npos);
    CHECK_EQUAL(Equip::count, 0);
}

TEST(anotherSaveGetsNoMoreGuns) {
    startWithLoot();
    ground::clear();
    static int32_t added;
    added = 0;
    test::put(addresses::inventoryAdd, +[](uint32_t * /*request*/, void * /*contents*/, const void * /*item*/,
                                           const void * /*options*/) { added++; });
    test::putRest(needs<Inventory::weaponNeeds>);
    Has::result = 0;
    test::openMenu();
    CHECK(test::choose("Weapons"));
    CHECK(test::choose("Give all guns"));
    test::frames(30);
    CHECK(added > 0);
    test::game.loading = 1;
    test::frames(3);
    test::game.loading = 0;
    const int32_t before = added;
    test::frames(300);
    CHECK_EQUAL(added, before);
}

TEST(turningEverythingOffEndsGivingGuns) {
    startWithLoot();
    ground::clear();
    test::put(addresses::inventoryAdd, +[](uint32_t * /*request*/, void * /*contents*/, const void * /*item*/,
                                           const void * /*options*/) {});
    test::putRest(needs<Inventory::weaponNeeds>);
    Has::result = 0;
    test::openMenu();
    CHECK(test::choose("Weapons"));
    CHECK(test::choose("Give all guns"));
    test::press(buttons::circle);
    CHECK_EQUAL(repeatingTasks(), 1);
    CHECK(test::choose("Turn everything off"));
    CHECK_EQUAL(repeatingTasks(), 0);
}

/* The game has them in the order of numbers that say nothing. Favourites keep the numbers from there. */
TEST(specialWeaponsAreSortedByName) {
    start();
    test::FakeVariants fake;
    fake.add(20, Weapon::KloseK17, "Zebra K17");
    fake.add(21, Weapon::KloseK17, "aqua K17");
    fake.add(22, Weapon::KloseK17, "Émile's K17");
    fake.add(23, Weapon::KloseK17, "Dusk K17");
    test::putRest(needs<weaponVariantNeeds, Inventory::weaponNeeds>);
    test::openMenu();
    CHECK(test::choose("Weapons"));
    CHECK(test::choose("Special weapons"));
    const WeaponInfo &info = *infoOf(Weapon::KloseK17);
    CHECK(test::choose((std::string(nameOf(info.kind)) + " (4)").c_str()));
    std::string kind;
    for (const char letter : std::string(nameOf(info.kind))) {
        kind += letter == ' ' ? '_' : static_cast<char>(letter | 0x20);
    }
    const std::string page = "weapons/special_weapons/" + kind;
    const FoundPage opened = openPage(page.c_str());
    CHECK(opened.page != nullptr);
    if (opened.page == nullptr) {
        return;
    }
    std::vector<std::string> names;
    for (const Item &item : opened.page->items) {
        names.emplace_back(item.label());
    }
    CHECK(names == std::vector<std::string>({"aqua K17", "Dusk K17", "Émile's K17", "Zebra K17"}));
    const auto label = [&](const char *id) {
        const Item *const item = findRowById(*opened.page, id);
        return std::string(item != nullptr ? item->label() : "");
    };
    CHECK_EQUAL(label("klose_k17"), "Zebra K17");
    CHECK_EQUAL(label("klose_k17_2"), "aqua K17");
    CHECK_EQUAL(label("klose_k17_4"), "Dusk K17");
}

/* --- The bag that everybody sees ------------------------------------------------------------------ */

namespace {

struct Shown {
    bool isThere;
    int32_t extras;
    int32_t orders;
    int32_t ties;
    bool movesItem;     /* to the second place, as on the console */
    uint32_t worksWith; /* the flags of the order that the game follows */
} shown;

constexpr int32_t carSlot = 0;
constexpr Handle bagHandle = Objects::handle(1);
constexpr uint32_t none = 99;

void parkCar(float away) {
    Objects::listAs(EntityKind::Vehicle);
    world.object = fake::playerPosition + Vec3{away, 0, 0};
    Objects::set(carSlot, placeField, world.object);
    Objects::set(carSlot, fake::kindField, static_cast<uint8_t>(EntityKind::Vehicle));
}

void startWithInvisibleBag() {
    startWithLoot();
    ground::clear();
    world.player = fake::playerPosition;
    wearBag();
    shown = {.worksWith = 2};
    test::put(
        menu::natives::entityAttachedAt, +[](NativeContext *context) {
            CHECK_EQUAL(context->argumentCount, 3);
            const Handle bag = shown.isThere && context->args[2].u == 0x831e3be5 ? bagHandle : Handle{};
            context->result[0].u = bag.lo;
            context->result[1].u = bag.hi;
        });
    test::put(
        menu::natives::vehicleSetExtraItem, +[](NativeContext *context) {
            uint64_t model = 0;
            const auto *const words = static_cast<const uint32_t *>(context->args[2].p);
            std::memcpy(&model, words, sizeof model);
            CHECK_EQUAL(context->args[0].u, Objects::handle(carSlot).lo);
            CHECK_EQUAL(model, duffelBag);
            CHECK_EQUAL(words[2], 0xf381087cU);
            CHECK_EQUAL(words[10], 0x49817119U);
            CHECK_EQUAL(context->args[3].u, 1U);
            shown.extras++;
        });
    test::put(
        menu::natives::vehicleStorageTask, +[](NativeContext *context) {
            const auto *const words = static_cast<const uint32_t *>(context->args[2].p);
            CHECK_EQUAL(words[1], 2U);
            CHECK_EQUAL(words[4], static_cast<uint32_t>(Objects::handle(carSlot).lo));
            CHECK_EQUAL(words[13], 2U);
            shown.orders++;
            shown.isThere = words[0] == shown.worksWith;
            if (shown.isThere && shown.movesItem) {
                tree.worn.slot = secondSlot;
            }
            context->result[0].u = 1;
        });
    test::put(
        menu::natives::inventorySetItemOf, +[](NativeContext *context) {
            const auto *const id = static_cast<const uint32_t *>(context->args[3].p);
            if (context->args[0].i == -1) {
                CHECK_EQUAL(id[1], 0U);
                return;
            }
            CHECK_EQUAL(context->args[1].u, bagHandle.lo);
            CHECK_EQUAL(id[0], 0U); /* the halves are the other way round for scripts */
            CHECK_EQUAL(id[1], 300U);
            CHECK_EQUAL(id[3], static_cast<uint32_t>(tree.worn.id[1]));
            shown.ties++;
        });
    test::putRest(needs<worn_bag::wornBagNeeds>);
}

void askForBag() {
    test::openMenu();
    CHECK(test::choose("Items"));
    CHECK(test::choose("Give me a stash bag"));
}

} // namespace

TEST(theGameHandsOutTheBagAtACar) {
    startWithInvisibleBag();
    parkCar(4);
    using Stop = test::Recorded<natives::pedStopTasks>;
    Stop::use();
    askForBag();
    second(6);
    CHECK_EQUAL(Stop::count, 1); /* no walk to the trunk after it */
    CHECK_EQUAL(shown.extras, 1);
    CHECK_EQUAL(shown.orders, 1);
    CHECK_EQUAL(shown.ties, 1);
    CHECK_EQUAL(world.bagGives, 0); /* the one in the inventory is used */
    CHECK(test::game.help.find("on your back") != std::string::npos);
    CHECK(test::choose("Give me a stash bag"));
    second(6);
    CHECK_EQUAL(shown.orders, 1); /* it is there already */
}

TEST(aNewBagIsShownToo) {
    startWithInvisibleBag();
    tree.holder.childCount = 0;
    world.givesBag = true;
    parkCar(4);
    askForBag();
    second(8);
    CHECK_EQUAL(world.bagGives, 1);
    CHECK_EQUAL(shown.ties, 1);
    CHECK(test::game.help.find("on your back") != std::string::npos);
}

TEST(walksToTheTrunkWhenTheQuickWayFails) {
    startWithInvisibleBag();
    parkCar(4);
    shown.worksWith = 0;
    using Stop = test::Recorded<natives::pedStopTasks>;
    Stop::use();
    askForBag();
    second(12);
    CHECK_EQUAL(Stop::count, 0); /* or the trunk stays open */
    CHECK_EQUAL(shown.orders, 2);
    CHECK_EQUAL(shown.ties, 1);
}

TEST(saysWhenThereIsNoCarForTheBag) {
    startWithInvisibleBag();
    parkCar(40);
    askForBag();
    second(6);
    CHECK_EQUAL(shown.orders, 0);
    CHECK(test::game.help.find("next to a car") != std::string::npos);
}

TEST(setsThePlayerFreeWhenNoBagComes) {
    startWithInvisibleBag();
    parkCar(4);
    shown.worksWith = none;
    using Stop = test::Recorded<natives::pedStopTasks>;
    Stop::use();
    askForBag();
    second(40);
    CHECK_EQUAL(shown.orders, 2);
    CHECK_EQUAL(shown.ties, 0);
    CHECK_EQUAL(Stop::count, 1);
    CHECK(test::game.help.find("did not show it") != std::string::npos);
}

/* All features share the room for tasks. */
TEST(aBagWithoutRoomForATaskIsNotWaitedForForever) {
    startWithInvisibleBag();
    parkCar(4);
    Task others[Scheduler::mostTasks];
    for (Task &other : others) {
        other = Scheduler::every({.seconds = 1000.0F}, [] {});
    }
    askForBag();
    CHECK_EQUAL(shown.orders, 0);
    CHECK(test::game.help.find("did not show it") != std::string::npos);
    for (Task &other : others) {
        other.cancel();
    }
    CHECK(test::choose("Give me a stash bag"));
    second(6);
    CHECK_EQUAL(shown.ties, 1);
    CHECK(test::game.help.find("on your back") != std::string::npos);
}

TEST(lootNeverMakesThePlayerWalk) {
    startWithInvisibleBag();
    tree.holder.childCount = 0;
    world.givesBag = true;
    shown.worksWith = none;
    parkCar(4);
    ground::put(someItem, 2);
    test::frames(30);
    parkCar(4);
    world.player = world.object;
    second(20);
    CHECK_EQUAL(world.has, 2);
    CHECK_EQUAL(shown.orders, 1); /* only the quick way */
    CHECK(giving::start(someItem, 2, [](ItemId /*item*/, giving::Outcome outcome, int32_t arrived) {
        CHECK(outcome == giving::Outcome::Given);
        CHECK_EQUAL(arrived, 2);
    }));
    second(20);
    CHECK_EQUAL(world.has, 4);
    CHECK_EQUAL(shown.orders, 1); /* and not again for the next item */
}

/* As on the console: a bag has room for 14 or so, and the game takes a request whole or not at all. */
TEST(takesWhatFitsAndLeavesTheRest) {
    startWithLoot(25);
    wearBag();
    world.isSilent = true;
    world.room = 14;
    second(10);
    CHECK_EQUAL(world.has, 14);
    CHECK(test::game.help.find("Picked up 14. No room for the other 11.") != std::string::npos);
    const int32_t before = world.gives;
    second(10);
    CHECK_EQUAL(world.gives, before); /* not again and again */
    world.player = fake::playerPosition;
    second(1);
    world.room = 100; /* they sold some */
    world.player = world.object;
    second(10);
    CHECK_EQUAL(world.has, 25);
    CHECK(test::game.help.find("Picked up.") != std::string::npos);
}

TEST(saysWhenTheBagIsFull) {
    startWithLoot();
    ground::clear();
    wearBag();
    world.has = world.room = 14;
    static giving::Outcome outcome;
    static int32_t arrived;
    outcome = giving::Outcome::Given;
    CHECK(giving::start(someItem, 25, [](ItemId /*item*/, giving::Outcome what, int32_t count) {
        outcome = what;
        arrived = count;
    }));
    second(10);
    CHECK(outcome == giving::Outcome::Refused);
    CHECK_EQUAL(arrived, 0);
    CHECK_EQUAL(world.has, 14);
}

/* Seen on the console: the bag showed, but was in the second place, and the game refused all loot. */
TEST(aBagInTheSecondPlaceGoesToTheFirst) {
    startWithInvisibleBag();
    parkCar(4);
    shown.movesItem = true;
    askForBag();
    second(8);
    CHECK_EQUAL(world.moves, 1);
    CHECK_EQUAL(tree.worn.slot, backSlot);
    CHECK_EQUAL(shown.ties, 2); /* also to the new id */
    CHECK(!Player::current().inventory().stashBags().isSecond);
    CHECK(test::game.help.find("on your back") != std::string::npos);
}

TEST(lootMendsABagInTheSecondPlace) {
    startWithLoot();
    wearBag();
    tree.worn.slot = secondSlot;
    CHECK(Player::current().inventory().stashBags().isSecond);
    second(10);
    CHECK_EQUAL(world.moves, 1);
    CHECK_EQUAL(world.has, 2);
    CHECK(test::game.help.find("Picked up") != std::string::npos);
}

TEST(aBagThatCannotBeMovedIsNoEndlessLoop) {
    startWithLoot();
    wearBag();
    tree.worn.slot = secondSlot;
    world.staysSecond = true;
    second(20);
    CHECK_EQUAL(world.moves, 1); /* once for each try to pick it up */
    CHECK_EQUAL(world.has, 0);
}

/* --- The lists ------------------------------------------------------------------------------------- */

/* Both lists fill the same rows, so this must not put it on the ground. */
TEST(anItemThatWasSearchedForIsGiven) {
    startWithItems();
    static ItemId given;
    given = ItemId::None;
    test::put(
        addresses::inventoryGive,
        +[](uint32_t *request, const InventoryData * /*to*/, ItemId item, int64_t /*amount*/) {
            given = item;
            *request = 3;
        });
    test::put(addresses::inventoryAmount, +[](const void * /*contents*/, ItemId /*item*/) { return 0; });
    fake::Keyboard::use();
    test::openMenu();
    CHECK(test::choose("Items"));
    test::press(buttons::r3);
    fake::Keyboard::confirm("first aid");
    CHECK(test::choose("First Aid Kit"));
    CHECK_EQUAL(static_cast<uint32_t>(given), 0xd2801c3fU);
    CHECK(!world.isThere);
}

TEST(saysWhenThereIsNoMoneyToTake) {
    start();
    test::putRest(needs<Player::moneyNeeds>);
    test::put(addresses::inventoryOf, +[](uint32_t /*number*/) { return uintptr_t{0}; });
    test::openMenu();
    CHECK(test::choose("Money"));
    CHECK(test::choose("Take away"));
    CHECK(test::game.help.find("no money to take") != std::string::npos);
}

TEST(anotherSaveCannotPickUpThePreviousSavesItems) {
    startWithItems();
    ground::put(someItem, 5);
    test::frames(30);
    CHECK(world.isThere);
    test::game.loading = 1;
    test::frame();
    world.player = world.object;
    test::game.loading = 0;
    test::frames(70);
    CHECK_EQUAL(world.gives, 0);
}

TEST(anItemOnTheGroundGoesAtALoadingScreen) {
    for (const bool isOtherSave : {false, true}) {
        startWithItems();
        static int32_t deleted;
        deleted = 0;
        test::put(addresses::entityDelete, +[](uintptr_t /*object*/) { deleted++; });
        ground::put(someItem, 5);
        test::frames(30);
        CHECK(world.isThere);
        test::game.loading = 1;
        test::frames(5);
        CHECK_EQUAL(deleted, 0);
        if (isOtherSave) {
            test::put(addresses::entityObject, fake::entityObject);
        }
        test::game.loading = 0;
        test::frames(70);
        CHECK_EQUAL(deleted, isOtherSave ? 0 : 1);
        ground::put(someItem, 5); /* and the next one is like any other */
        test::frames(30);
        CHECK_EQUAL(deleted, isOtherSave ? 0 : 1);
    }
}

TEST(clearingWhileAnItemLoadsCancelsThePickup) {
    startWithItems();
    ground::put(someItem, 5);
    ground::clear();
    test::frames(30);
    world.player = world.object;
    test::frames(20);
    CHECK_EQUAL(world.gives, 0);
}

TEST(loadingCancelsADropBeforeTheWeaponChangesHands) {
    start();
    Has::result = 1;
    dropWeapon(Weapon::Duke1922, 0);
    test::game.loading = 1;
    test::frame();
    held = Weapon::Duke1922;
    test::game.loading = 0;
    test::frames(90);
    CHECK_EQUAL(Drop::count, 0);
}
