#pragma once

#include "ol/entity.hpp"
#include "ol/weapon.hpp"
#include "ol/weapon_part.hpp"
#include "ol/weapon_variant.hpp"

/* Weapons and items that somebody carries. */

namespace ol {

struct Texture; /* see menu.hpp */

/* The hash of something that is not a weapon. */
enum class ItemId : uint32_t { None = 0, Parachute = 0x2874ce7, StashBag = 0x8c703474 };

/* What it looks like as an object in the world, or 0 when it has no model. Needs addresses::itemCatalog. */
uint64_t modelOf(ItemId item);

/* Drugs and jewelry only have a place inside a stash bag. Needs addresses::itemCatalog. */
bool goesInBag(ItemId item);

/* What the game shows for it in a bag or a shop, or one without a name. */
Texture pictureOf(ItemId item);

/* The stash bags of Lucia and Jason, also those in trunks and homes. */
struct StashBags {
    int32_t all = 0;
    int32_t worn = 0;  /* on the back of this one */
    uint32_t slot = 0; /* where the last one of them is */
    bool isSecond = false; /* whether the one on the back is in the second place while the first is free: no loot goes in */
    bool isStuck = false; /* whether one is in the wrong place that version 1.28 used */
};

/* Whose wardrobe. */
enum class Wearer : uint8_t { Jason, Lucia };

/* A weapon that somebody has with them. */
struct CarriedWeapon {
    Weapon weapon = Weapon::None;
    bool isOwned = false; /* or else it was only added for now */
    Handle id;            /* as scripts have it */
    uint32_t look = 0;    /* the item inside it that shows now: WeaponVariant::item for a special one */
    bool hasParts = false; /* whether that look is the one with parts to change, see Gun */
};

/* What the game keeps about it. */
struct InventoryData;

/* Get one with person.inventory(). */
class Inventory {
  public:
    explicit constexpr Inventory(const Entity &owner) : owner_(owner) {}

    [[nodiscard]] bool hasWeapon(Weapon weapon) const;

    /* What is in their hands. */
    [[nodiscard]] Weapon currentWeapon() const;

    /* Adds a weapon, which arrives some frames later. `amount` is for what is thrown. Returns false when the game
     * refuses it, as when there is no room. */
    bool giveWeapon(Weapon weapon, int32_t amount = 0) const;

    /* The same for a special one. The game keeps only one of each weapon, so they must not have an ordinary one. */
    bool giveWeapon(const WeaponVariant &variant) const;

    /* Takes a weapon that they have in the hands. */
    void equip(Weapon weapon) const;

    /* All weapons and tools that they have with them, and not what is stored. They are written to `room`, and the result is
     * what was used of it. */
    [[nodiscard]] List<CarriedWeapon> carriedWeapons(List<CarriedWeapon> room) const;

    /* A weapon may have several looks inside it, of which one shows. This changes to another one, which takes some frames;
     * call it again until it returns true. `isThere` tells whether the weapon has that look at all. */
    bool useLook(Weapon weapon, uint32_t look, bool &isThere) const;

    /* One of their guns, to change its parts. */
    [[nodiscard]] Gun gun(Weapon weapon) const;

    [[nodiscard]] int32_t amountOf(ItemId item) const;

    /* Returns false when the game refuses it, as when there is no room. */
    bool giveItem(ItemId item, int32_t amount = 1) const;

    /* Of any look, also one that they do not wear. */
    [[nodiscard]] bool hasStashBag() const;

    /* An empty one, on the back; with giveItem it would land in a trunk. It arrives some frames later. Returns false when
     * there is one on the back, or the game refuses. */
    [[nodiscard]] bool giveStashBag() const;

    [[nodiscard]] StashBags stashBags() const;

    /* Whether a piece of clothing is in the wardrobe of Jason or Lucia, whoever of them this is. */
    [[nodiscard]] bool isInWardrobe(Wearer whose, ItemId piece) const;

    /* Whether this is Jason or Lucia, whoever is asked about. False for anybody else. */
    [[nodiscard]] bool isOf(Wearer whose) const;

    /* Puts one there, where it arrives some frames later. Seen on a console: only the wardrobe of whoever they play takes
     * something, for the other one the game accepts it and nothing arrives. `slot` is the place for its kind. Returns false when it is there
     * already, or the game refuses. */
    [[nodiscard]] bool addToWardrobe(Wearer whose, ItemId piece, uint32_t slot) const;

    /* From the second place to the first. It is there some frames later, with a new id. */
    [[nodiscard]] bool moveBagFirst() const;

    /* The id of the bag on their back as scripts have it, or nothing. */
    [[nodiscard]] Handle wornBag() const;

    /* Some frames later it is gone. Returns false when there is none, it has something in it, or the game refuses. */
    [[nodiscard]] bool removeStuckBag() const;

    /* nullptr when they have none. */
    [[nodiscard]] InventoryData *data() const;

    static constexpr auto weaponNeeds =
        listOf<natives::pedHasWeapon, natives::pedCurrentWeapon, natives::pedEquipWeapon, addresses::inventoryAdd,
               addresses::inventoryOf, addresses::inventoryLock, addresses::lockEnter, addresses::lockLeave,
               addresses::noRequest, addresses::entityObject>;
    static constexpr auto wardrobeNeeds = Gun::partNeeds;
    static constexpr auto itemNeeds = listOf<addresses::inventoryGive, addresses::inventoryAmount,
                                             addresses::inventoryOf, addresses::noRequest, addresses::entityObject>;

  private:
    Entity owner_;
};

struct InventoryData {
    uint64_t unknown1;
    uint32_t owner; /* scripts use it as the id of the inventory */
    uint8_t unknown2[0x184];
    uint8_t contents[0x224];
    uint32_t count;
    uintptr_t items;
};

static_assert(offsetof(InventoryData, contents) == 0x190, "inventories must match the game");
static_assert(offsetof(InventoryData, items) == 0x3b8, "inventories must match the game");

} // namespace ol
