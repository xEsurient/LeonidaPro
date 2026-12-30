#include "ol/inventory.hpp"

#include "core/inventory_change.hpp"
#include "core/item_catalog.hpp"
#include "ol/nearby.hpp"
#include "core/owned_item.hpp"
#include "core/request.hpp"
#include "ol/memory.hpp"
#include "ol/weapon_list.hpp"

namespace ol {

namespace {

constexpr uint32_t itemAdded = 0xbc9403c8; /* the reason for a change */
constexpr uint32_t nothing = 0xa1212100;

/* What the game answers for somebody without a weapon. */
constexpr uint32_t bareHands = 0xa2719263;
constexpr uint32_t emptyHands = 0x5595784f;

struct NewItem {
    uint8_t unknown1[0x60];
    uint32_t variant; /* or else the weapon */
    Weapon weapon;
    uint8_t unknown2[0x8];
    uint32_t reason;
    int32_t amount;
    uint32_t unknown3;
    uint8_t unknown4[0xc];
};

static_assert(offsetof(NewItem, weapon) == 0x64, "items must match the game");
static_assert(offsetof(NewItem, reason) == 0x70, "items must match the game");
static_assert(sizeof(NewItem) == 0x88, "items must match the game");

using AddItem = void(uint32_t *request, void *contents, const NewItem *item, const void *options);
using GiveItem = void(uint32_t *request, InventoryData *to, ItemId item, int64_t amount, uint32_t reason,
                      const void *options);

/* Keeps the game from changing inventories in the meantime. */
class InventoryLock {
  public:
    InventoryLock() { addresses::lockEnter.function<Use>()(addresses::inventoryLock.get()); }
    ~InventoryLock() { addresses::lockLeave.function<Use>()(addresses::inventoryLock.get()); }

    InventoryLock(const InventoryLock &) = delete;
    InventoryLock &operator=(const InventoryLock &) = delete;

  private:
    using Use = void(uintptr_t lock);
};

bool addTo(InventoryData *all, const NewItem &added) {
    alignas(16) static NewItem item;
    alignas(16) static uint8_t options[0x70];
    static uint32_t request;
    if (!all || !areKnown(needs<Inventory::weaponNeeds>)) {
        return false;
    }
    __builtin_memset(options, 0, sizeof options);
    item = added;
    request = 0;
    {
        const InventoryLock lock;
        addresses::inventoryAdd.function<AddItem>()(&request, all->contents, &item, options);
    }
    return isAccepted(request);
}

} // namespace

InventoryData *Inventory::data() const {
    auto *const find = addresses::inventoryOf.function<uintptr_t(uint32_t number)>();
    const uintptr_t object = owner_.object();
    if (!find || !object) {
        return nullptr;
    }
    const uintptr_t component = find(numberOf(object));
    return component ? reinterpret_cast<InventoryData *>(memory::readPointer(component + 0x18)) : nullptr;
}

bool Inventory::hasWeapon(Weapon weapon) const {
    return natives::pedHasWeapon.call<bool>(owner_, weapon, 0, 0);
}

Weapon Inventory::currentWeapon() const {
    static uint32_t weapon;
    weapon = bareHands;
    natives::pedCurrentWeapon.call(owner_, &weapon, 0, 0);
    return weapon == bareHands || weapon == emptyHands ? Weapon::None : static_cast<Weapon>(weapon);
}

bool Inventory::giveWeapon(Weapon weapon, int32_t amount) const {
    if (const WeaponVariant variant = shopVariantOfBare(weapon)) {
        return giveWeapon(variant);
    }
    return addTo(data(), {.weapon = weapon, .reason = itemAdded, .amount = amount, .unknown3 = nothing});
}

bool Inventory::giveWeapon(const WeaponVariant &variant) const {
    return addTo(data(), {.variant = variant.id, .reason = itemAdded, .unknown3 = nothing});
}

void Inventory::equip(Weapon weapon) const {
    natives::pedCanSwitchWeapon.call(owner_, true);
    natives::pedEquipWeapon.call(owner_, weapon, true, 0, 0, true, 0);
}

List<CarriedWeapon> Inventory::carriedWeapons(List<CarriedWeapon> room) const {
    int32_t used = 0;
    const InventoryData *all = data();
    if (!all) {
        return {};
    }
    const ItemCatalog catalog;
    visitWeapons(*all, [&](const OwnedWeapon &owned) {
        const OwnedItem &item = owned.item;
        const auto weapon = static_cast<Weapon>(itemOf(item));
        if (owned.carrier != all->owner) {
            return false;
        }
        CarriedWeapon &carried = room[used++];
        carried = {.weapon = weapon, .isOwned = owned.owner != 0, .id = __builtin_bit_cast(Handle, scriptIdOf(item))};
        visitChildren(item, [&](const OwnedItem &look) {
            if ((look.state & inUse) == 0) {
                return false;
            }
            carried.look = itemOf(look);
            carried.hasParts = memory::read<ItemType>(catalog.find(carried.look).type).slotCount > 0;
            return true;
        });
        return used == room.size();
    });
    return {room.begin(), used};
}

/* The game may leave the old look in use for some frames, or until it is told: so this asks for both. */
bool Inventory::useLook(Weapon weapon, uint32_t look, bool &isThere) const {
    static ScriptId id;
    const InventoryData *all = data();
    OwnedItem carried = {};
    isThere = false;
    if (!all) {
        return false;
    }
    visitWeapons(*all, [&](const OwnedWeapon &owned) {
        const bool isIt = owned.carrier == all->owner && itemOf(owned.item) == static_cast<uint32_t>(weapon);
        carried = isIt ? owned.item : carried;
        return isIt;
    });
    bool isInUse = false;
    WeaponSlot place = WeaponSlot::None;
    visitChildren(carried, [&](const OwnedItem &child) {
        if (itemOf(child) != look) {
            return false;
        }
        isThere = true;
        place = child.slot;
        isInUse = (child.state & inUse) != 0;
        if (!isInUse) {
            id = scriptIdOf(child);
            natives::inventoryUseItem.call(all->owner, &id, true, customised);
        }
        return true;
    });
    if (!isInUse) {
        return false;
    }
    bool isAlone = true;
    visitChildren(carried, [&](const OwnedItem &child) {
        if (child.slot == place && itemOf(child) != look && (child.state & inUse) != 0) {
            id = scriptIdOf(child);
            natives::inventoryUseItem.call(all->owner, &id, false, customised);
            isAlone = false;
        }
        return false;
    });
    return isAlone;
}

Gun Inventory::gun(Weapon weapon) const {
    return Gun(owner_, weapon);
}

uint64_t modelOf(ItemId item) {
    return ItemCatalog().find(static_cast<uint32_t>(item)).model;
}

bool goesInBag(ItemId item) {
    return addresses::itemCatalog.isKnown() && ItemCatalog().find(static_cast<uint32_t>(item)).group == ItemGroup::Loot;
}

namespace {

/* Of every look. */
constexpr uint32_t bags[] = {static_cast<uint32_t>(ItemId::StashBag), 0x0f8b3aa4, 0x1d37d4e9, 0x352a05e1, 0x48af2ceb,
                                 0x5e735873, 0x7b719277, 0x8f43b903, 0x970d49ae, 0xae2777e2, 0xbd1414a3, 0xcaf9b06e,
                                 0xdffcda74, 0xeac6f008, 0xfae51158};

bool isBag(uint32_t item) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const uint32_t bag : bags) {
        if (bag == item) {
            return true;
        }
    }
    return false;
}

/* Everything of Lucia and Jason is in one tree. Its root has a place for a bag that is NOT the one on their back: version
 * 1.28 put bags there, which nobody sees and the game does not count. */
constexpr uint32_t rootItem = 0x48c58e62;
constexpr uint32_t characterItem = 0x4f31c2d3; /* in the root, one for each of them */
constexpr uint32_t bagHolderItem = 0xadd53a2d; /* in a character. It has places for two bags */
constexpr auto backSlot = static_cast<WeaponSlot>(0x2a0de6f6); /* in the holder */
constexpr auto secondSlot = static_cast<WeaponSlot>(0x42ed18b0);
constexpr auto stuckSlot = static_cast<WeaponSlot>(0x018917f9);

/* Goes up from what they carry to an item of this kind. Without info when they are not in that tree. */
OwnedItem ownerOf(const InventoryData *all, uint32_t kind) {
    constexpr int32_t mostSteps = 8;
    if (!all || all->count == 0) {
        return {};
    }
    auto item = memory::read<OwnedItem>(memory::readPointer(all->items));
    for (int32_t i = 0; i < mostSteps && item.parent != 0 && itemOf(item) != kind; i++) {
        item = memory::read<OwnedItem>(item.parent);
    }
    return item.info != 0 && itemOf(item) == kind ? item : OwnedItem{};
}

OwnedItem rootOf(const InventoryData *all) {
    return ownerOf(all, rootItem);
}

/* What holds the bags on their back, without info when it is not known. A character has more than 64 items. */
OwnedItem bagHolderOf(const InventoryData *all) {
    const OwnedItem character = ownerOf(all, characterItem);
    OwnedItem found = {};
    visitItems(character.children, character.childCount, mostItems, [&](const OwnedItem &item) {
        if (itemOf(item) != bagHolderItem) {
            return false;
        }
        found = item;
        return true;
    });
    return found;
}

/* The bag in the second place when the first is free, else without info. */
OwnedItem secondBag(const OwnedItem &holder) {
    OwnedItem found = {};
    const bool isFirstTaken = visitChildren(holder, [&](const OwnedItem &item) {
        if (item.slot == secondSlot && isBag(itemOf(item))) {
            found = item;
        }
        return item.slot == backSlot;
    });
    return isFirstTaken ? OwnedItem{} : found;
}

int32_t bagsIn(const OwnedItem &holder) {
    int32_t bags = 0;
    visitChildren(holder, [&](const OwnedItem &item) {
        bags += isBag(itemOf(item)) ? 1 : 0;
        return false;
    });
    return bags;
}

/* Without info when there is none. */
OwnedItem stuckBag(const OwnedItem &root) {
    OwnedItem found = {};
    visitChildren(root, [&](const OwnedItem &item) {
        if (item.slot != stuckSlot || !isBag(itemOf(item))) {
            return false;
        }
        found = item;
        return true;
    });
    return found;
}

constexpr uint32_t wardrobeItem = 0x350bcc77; /* in a character, with a few hundred pieces */
constexpr auto jasonSlot = static_cast<WeaponSlot>(0xd07c7f8d); /* in the root */
constexpr auto luciaSlot = static_cast<WeaponSlot>(0xdea71bfa);

WeaponSlot placeOf(Wearer whose) {
    return whose == Wearer::Lucia ? luciaSlot : jasonSlot;
}

/* Without info when it is not known. */
OwnedItem wardrobeOf(const InventoryData *all, Wearer whose) {
    const WeaponSlot wanted = placeOf(whose);
    const OwnedItem root = rootOf(all);
    OwnedItem character = {};
    OwnedItem found = {};
    visitItems(root.children, root.childCount, mostItems, [&](const OwnedItem &item) {
        const bool isWanted = item.slot == wanted && itemOf(item) == characterItem;
        character = isWanted ? item : character;
        return isWanted;
    });
    visitItems(character.children, character.childCount, mostItems, [&](const OwnedItem &item) {
        const bool isWanted = itemOf(item) == wardrobeItem;
        found = isWanted ? item : found;
        return isWanted;
    });
    return found;
}

bool contains(const OwnedItem &wardrobe, ItemId piece) {
    return visitItems(wardrobe.children, wardrobe.childCount, mostItems,
                      [&](const OwnedItem &item) { return itemOf(item) == static_cast<uint32_t>(piece); });
}

struct BagSearch {
    StashBags found;
    int32_t left = 4000; /* items to look at */
};

void searchBags(const OwnedItem &in, int32_t depth, BagSearch &search) {
    visitItems(in.children, in.childCount, mostItems, [&](const OwnedItem &item) {
        if (isBag(itemOf(item))) {
            search.found.all++;
            search.found.slot = static_cast<uint32_t>(item.slot);
        } else if (depth > 0 && item.childCount > 0) {
            searchBags(item, depth - 1, search);
        }
        return --search.left <= 0;
    });
}

} // namespace

StashBags Inventory::stashBags() const {
    constexpr int32_t depth = 6; /* a bag in a trunk is at 5 */
    const InventoryData *all = data();
    const OwnedItem root = rootOf(all);
    BagSearch search;
    searchBags(root, depth, search);
    search.found.isStuck = stuckBag(root).info != 0;
    const OwnedItem holder = bagHolderOf(all);
    search.found.worn = bagsIn(holder);
    search.found.isSecond = secondBag(holder).info != 0;
    return search.found;
}

bool Inventory::moveBagFirst() const {
    static ScriptId bagId;
    static ScriptId holderId;
    static uint32_t request[4];
    const InventoryData *all = data();
    const OwnedItem holder = bagHolderOf(all);
    const OwnedItem bag = secondBag(holder);
    if (bag.info == 0) {
        return false;
    }
    bagId = scriptIdOf(bag);
    holderId = scriptIdOf(holder);
    return natives::inventoryMove.call<bool>(all->owner, all->owner, &bagId, 1, &holderId, backSlot, &request);
}

Handle Inventory::wornBag() const {
    Handle found = {};
    visitChildren(bagHolderOf(data()), [&](const OwnedItem &item) {
        if (!isBag(itemOf(item))) {
            return false;
        }
        found = __builtin_bit_cast(Handle, scriptIdOf(item));
        return true;
    });
    return found;
}

bool Inventory::giveStashBag() const {
    const OwnedItem holder = bagHolderOf(data());
    if (holder.info == 0 || bagsIn(holder) > 0) {
        return false;
    }
    InventoryChange change(owner_);
    change.add(static_cast<uint32_t>(ItemId::StashBag), holder, backSlot);
    return change.commit();
}

bool Inventory::isInWardrobe(Wearer whose, ItemId piece) const {
    return contains(wardrobeOf(data(), whose), piece);
}

bool Inventory::isOf(Wearer whose) const {
    const OwnedItem character = ownerOf(data(), characterItem);
    return character.info != 0 && character.slot == placeOf(whose);
}

bool Inventory::addToWardrobe(Wearer whose, ItemId piece, uint32_t slot) const {
    const OwnedItem wardrobe = wardrobeOf(data(), whose);
    if (wardrobe.info == 0 || contains(wardrobe, piece)) {
        return false;
    }
    InventoryChange change(owner_);
    change.add(static_cast<uint32_t>(piece), wardrobe, static_cast<WeaponSlot>(slot));
    return change.commit();
}

bool Inventory::removeStuckBag() const {
    const OwnedItem bag = stuckBag(rootOf(data()));
    if (bag.info == 0 || bag.childCount > 0) {
        return false;
    }
    InventoryChange change(owner_);
    change.remove(bag);
    return change.commit();
}

bool Inventory::hasStashBag() const {
    for (const uint32_t bag : bags) {
        if (amountOf(static_cast<ItemId>(bag)) > 0) {
            return true;
        }
    }
    return false;
}

int32_t Inventory::amountOf(ItemId item) const {
    auto *const amount = addresses::inventoryAmount.function<int32_t(const void *contents, ItemId item)>();
    const InventoryData *all = data();
    return amount && all ? amount(all->contents, item) : 0;
}

bool Inventory::giveItem(ItemId item, int32_t amount) const {
    alignas(16) static uint32_t request[16];
    auto *const give = addresses::inventoryGive.function<GiveItem>();
    InventoryData *to = data();
    if (!give || !to) {
        return false;
    }
    __builtin_memset(request, 0, sizeof request);
    give(request, to, item, amount, itemAdded, nullptr);
    return isAccepted(request[0]);
}

} // namespace ol
