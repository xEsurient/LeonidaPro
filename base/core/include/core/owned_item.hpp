#pragma once

#include "ol/inventory.hpp"
#include "ol/memory.hpp"
#include "ol/weapon_list.hpp"
#include "ol/weapon_part.hpp"

/* The items that somebody has, as the game keeps them. */

namespace ol {

inline constexpr uint32_t mostItems = 1024;  /* of one person */
inline constexpr uint32_t mostChildren = 64; /* of one item */

/* An item in an inventory. A gun has one inside it that stands for all of its parts, and that has the parts inside. */
struct OwnedItem {
    uint8_t unknown1[0x8];
    uintptr_t children;
    uint16_t childCount;
    uint8_t unknown2[0xe];
    uint64_t id[2];
    uintptr_t parent; /* what it is in, 0 for the root of all */
    uintptr_t info;
    WeaponSlot slot;
    uint32_t state;
};

static_assert(offsetof(OwnedItem, id) == 0x20, "items must match the game");
static_assert(offsetof(OwnedItem, info) == 0x38, "items must match the game");

/* A weapon has more. */
struct OwnedWeapon {
    OwnedItem item;
    uint8_t unknown[0x10];
    uint32_t carrier; /* the inventory that it is with now, 0 while it is stored */
    uint32_t owner;   /* the inventory that it belongs to, 0 when it was only added for now */
};

static_assert(offsetof(OwnedWeapon, carrier) == 0x58, "items must match the game");

inline constexpr uint32_t inUse = 1; /* in the state of an item */

/* The item that it is one of, 0 when there is none. */
inline uint32_t itemOf(const OwnedItem &owned) {
    return memory::read<uint32_t>(owned.info + 0x8);
}

/* Calls `visit` for each item in a list until it returns true. Returns whether it did. */
template <typename Visit> bool visitItems(uintptr_t items, uint32_t count, uint32_t most, Visit visit) {
    for (uint32_t i = 0; items != 0 && i < count && i < most; i++) {
        const uintptr_t address = memory::readPointer(items + (i * sizeof(uintptr_t)));
        if (address != 0 && visit(memory::read<OwnedItem>(address))) {
            return true;
        }
    }
    return false;
}

template <typename Visit> bool visitChildren(const OwnedItem &of, Visit visit) {
    return visitItems(of.children, of.childCount, mostChildren, visit);
}

/* Calls `visit` for each weapon in an inventory until it returns true. The list also has some that are stored, or that
 * somebody else has. */
template <typename Visit> void visitWeapons(const InventoryData &all, Visit visit) {
    for (uint32_t i = 0; all.items != 0 && i < all.count && i < mostItems; i++) {
        const uintptr_t address = memory::readPointer(all.items + (i * sizeof(uintptr_t)));
        if (address != 0 && infoOf(static_cast<Weapon>(itemOf(memory::read<OwnedItem>(address)))) != nullptr &&
            visit(memory::read<OwnedWeapon>(address))) {
            return;
        }
    }
}

inline constexpr uint32_t customised = 0x644afcbe; /* the reason for a change, which the game does not announce */

/* An id as scripts have it, with the halves of each number swapped. */
struct ScriptId {
    uint32_t parts[4] = {};
};

inline ScriptId scriptIdOf(const OwnedItem &item) {
    return {
        .parts =
            {
                static_cast<uint32_t>(item.id[0] >> 32U),
                static_cast<uint32_t>(item.id[0]),
                static_cast<uint32_t>(item.id[1] >> 32U),
                static_cast<uint32_t>(item.id[1]),
            },
    };
}

} // namespace ol
