#pragma once

#include "fake_natives.hpp"
#include "game.hpp"
#include "ol/ol.hpp"

#include <algorithm>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace ol::test {

/* Everything about the weapons of the player that a loadout needs, in the game's own form: each has one or more looks inside
 * it, and the ordinary one has parts. Changes arrive one call of `settle` later, like in the game. */
class FakeArmoury {
  public:
    static constexpr uint32_t ordinary = 0x700; /* the ordinary look of a gun is this and its number */
    static constexpr uint32_t me = 0xc0000002;

    struct Part {
        uint32_t id;
        WeaponSlot slot;
        bool isUsed = true;
    };

    struct Look {
        uint32_t id;
        bool isUsed;
        std::vector<Part> parts;
    };

    struct Gun {
        Weapon weapon;
        uint32_t carrier = me;
        uint32_t owner = 0;
        std::vector<Look> looks;
    };

    FakeArmoury() {
        current = this;
        connect();
    }
    FakeArmoury(const FakeArmoury &) = delete;
    FakeArmoury &operator=(const FakeArmoury &) = delete;

    /* A weapon that the game can give, with the parts that it comes with. */
    void sell(Weapon weapon, uint32_t look, const std::vector<Part> &standard) {
        stock[weapon] = {.id = look, .isUsed = true, .parts = standard};
        for (const Part &part : standard) {
            sellPart(part.id, part.slot);
        }
        addItem(static_cast<uint32_t>(weapon));
        addItem(look).isHolder = true;
        connect();
    }

    void sellPart(uint32_t id, WeaponSlot slot) {
        addItem(id).place = {slot, 0};
        connect();
    }

    void sellLook(uint32_t id) {
        addItem(id);
        connect();
    }

    /* A special one of a weapon, by the number that FakeVariants has it under. */
    void sellSpecial(uint32_t variant, Weapon weapon, uint32_t look) {
        addItem(look).place = {WeaponSlot{0x10}, 0};
        addItem(static_cast<uint32_t>(weapon)).isHolder = true;
        specials[variant] = {weapon, look};
        connect();
    }

    /* All of them. */
    void lose() {
        guns.clear();
        connect();
    }

    void carry(const Gun &gun) {
        guns.push_back(gun);
        connect();
    }

    [[nodiscard]] const Gun *find(Weapon weapon) const {
        const auto gun =
            std::ranges::find_if(guns, [=](const Gun &one) { return one.weapon == weapon && one.carrier == me; });
        return gun == guns.end() ? nullptr : &*gun;
    }

    /* The parts of its ordinary look. */
    [[nodiscard]] std::vector<uint32_t> partsOn(Weapon weapon) const {
        std::vector<uint32_t> ids;
        for (const Look &look : find(weapon)->looks) {
            for (const Part &part : look.parts) {
                ids.push_back(part.isUsed ? part.id : 0);
            }
        }
        std::ranges::sort(ids);
        return ids;
    }

    std::deque<Gun> guns;
    std::map<Weapon, Look> stock;
    std::map<uint32_t, int32_t> ammo; /* by kind, which is the id of the weapon and 1 */
    std::vector<Weapon> refused;
    std::map<uint32_t, std::pair<Weapon, uint32_t>> specials;
    std::vector<Weapon> sharing; /* these share places */
    int32_t places = 2;
    bool isSpecialSoldOut = false;
    int32_t given = 0;
    int32_t stored = 0;
    int32_t removed = 0;
    bool isStuck = false; /* whether nothing can be taken away */

    static inline FakeArmoury *current = nullptr;

  private:
    struct TypePlace {
        WeaponSlot slot = WeaponSlot::None;
        uint32_t unknown = 0;
    };
    struct TypeSlot {
        WeaponSlot slot = WeaponSlot::None;
        uint32_t unknown[2] = {};
    };
    struct Type {
        uint8_t unknown[0x18];
        const TypeSlot *slots;
        uint64_t slotCount;
        const TypePlace *places;
        uint64_t placeCount;
    };
    struct Tag {
        uint32_t id = 0x1e05e71f; /* works without it */
        uint32_t unknown = 0;
    };
    struct Entry {
        uint32_t id;
        uint32_t unknown1;
        const Type *type;
        uint64_t unknown2;
        uint32_t group;
        uint8_t unknown3[0x1c];
        const Tag *tags;
        uint16_t tagCount;
        uint8_t unknown4[0x26];
    };
    static_assert(sizeof(Entry) == 0x68);

    struct Item {
        uint32_t id = 0;
        bool isHolder = false;
        TypePlace place;
        Type type = {};
    };

    struct Owned {
        uint64_t unknown1;
        Owned **children;
        uint64_t childCount;
        uint64_t unknown2;
        uint64_t id[2];
        uint64_t parent;
        const uint32_t *info;
        WeaponSlot slot;
        uint32_t state;
        uint64_t unknown3[2];
        uint32_t carrier;
        uint32_t owner;
    };
    static_assert(offsetof(Owned, carrier) == 0x58);

    Item &addItem(uint32_t id) {
        Item &item = items_[id];
        item.id = id;
        return item;
    }

    Owned *make(uint32_t item, bool isUsed, uint64_t id) {
        const uint32_t *const info = infos_.emplace_back(std::vector<uint32_t>{0, 0, item, 0}).data();
        return &owned_.emplace_back(Owned{.id = {id << 32U | 1U, 0xabcd}, .info = info, .state = isUsed ? 1U : 0U});
    }

    /* Writes all of it again. An id is the places of the gun, the look and the part, from 1. */
    void connect() {
        owned_.clear();
        infos_.clear();
        lists_.clear();
        roots_.clear();
        slots_.clear();
        for (auto &[id, item] : items_) {
            if (item.place.slot != WeaponSlot::None) {
                slots_.push_back({.slot = item.place.slot});
            }
        }
        entries_.clear();
        for (auto &[id, item] : items_) {
            item.type.places = &item.place;
            item.type.placeCount = item.place.slot != WeaponSlot::None ? 1 : 0;
            item.type.slots = slots_.data();
            item.type.slotCount = item.isHolder ? std::max<size_t>(slots_.size(), 1) : 0;
            if (item.isHolder && slots_.empty()) {
                slots_.push_back({});
                item.type.slots = slots_.data();
            }
            entries_.push_back({.id = id, .type = &item.type, .group = 0xc38fd3ef, .tags = &tag_, .tagCount = 1});
        }
        for (size_t g = 0; g < guns.size(); g++) {
            Owned *const gun = make(static_cast<uint32_t>(guns[g].weapon), true, (g + 1) << 16U);
            gun->carrier = guns[g].carrier;
            gun->owner = guns[g].owner;
            std::vector<Owned *> &looks = lists_.emplace_back();
            for (size_t l = 0; l < guns[g].looks.size(); l++) {
                const Look &from = guns[g].looks[l];
                Owned *const look = make(from.id, from.isUsed, ((g + 1) << 16U) | ((l + 1) << 8U));
                look->slot = WeaponSlot{0x10};
                std::vector<Owned *> &parts = lists_.emplace_back();
                for (size_t p = 0; p < from.parts.size(); p++) {
                    parts.push_back(make(from.parts[p].id, from.parts[p].isUsed,
                                         ((g + 1) << 16U) | ((l + 1) << 8U) | (p + 1)));
                    parts.back()->slot = from.parts[p].slot;
                }
                look->children = parts.data();
                look->childCount = parts.size();
                looks.push_back(look);
            }
            gun->children = looks.data();
            gun->childCount = looks.size();
            roots_.push_back(gun);
        }
        bag_.owner = me;
        bag_.items = reinterpret_cast<uintptr_t>(roots_.data());
        bag_.count = static_cast<uint32_t>(roots_.size());

        const void *entries = entries_.data();
        const auto count = static_cast<uint16_t>(entries_.size());
        const InventoryData *bag = &bag_;
        const uint32_t number = 5;
        std::memcpy(catalog_ + 0x58, &entries, sizeof entries);
        std::memcpy(catalog_ + 0x60, &count, sizeof count);
        std::memcpy(component_ + 0x18, &bag, sizeof bag);
        std::memcpy(fake::playerObject + 0x9c, &number, sizeof number);
        put(values::entityId, 0x9c);
        put(addresses::itemCatalog, &catalogPointer_);
        put(addresses::noRequest, &noRequest_);
        put(addresses::inventoryLock, &noRequest_);
        put(addresses::lockEnter, +[](uintptr_t) {});
        put(addresses::lockLeave, +[](uintptr_t) {});
        put(addresses::inventoryOf, +[](uint32_t) { return static_cast<const uint8_t *>(current->component_); });
        put(addresses::inventoryAdd, addWeapon);
        put(addresses::inventoryAmount, +[](const void *, ItemId item) { return current->ammo[static_cast<uint32_t>(item)]; });
        put(natives::pedHasWeapon, +[](NativeContext *context) {
            context->result[0].u = current->find(static_cast<Weapon>(context->args[2].u)) != nullptr;
        });
        put(natives::pedCurrentWeapon, +[](NativeContext *) {});
        put(natives::pedEquipWeapon, +[](NativeContext *) {});
        put(natives::inventoryUseItem, use);
        put(natives::inventoryChangeBegin, +[](NativeContext *context) { context->result[0].i = 3; });
        put(natives::inventoryChangeAdd, change);
        put(natives::inventoryChangeCommit, +[](NativeContext *context) {
            context->result[0].i = 1;
            current->connect();
        });
        put(menu::natives::pedAmmoType, +[](NativeContext *context) { context->result[0].u = context->args[2].u + 1; });
        put(menu::natives::pedSetAmmo, +[](NativeContext *context) {
            current->ammo[static_cast<uint32_t>(context->args[2].u)] = context->args[3].i;
        });
        put(menu::natives::inventoryPutAway, +[](NativeContext *context) {
            Gun *const gun = current->gunAt(context->args[1].p);
            if (gun && context->args[0].u == me && !current->isStuck) {
                gun->carrier = 0;
                current->stored++;
                current->connect();
            }
        });
        put(menu::natives::pedRemoveItem, +[](NativeContext *context) {
            const Gun *const gun = current->gunAt(context->args[2].p);
            if (gun && !current->isStuck) {
                std::erase_if(current->guns, [=](const Gun &one) { return &one == gun; });
                current->removed++;
                current->connect();
            }
        });
    }

    static uint32_t numberAt(const void *data, size_t place) {
        uint32_t value = 0;
        std::memcpy(&value, static_cast<const uint8_t *>(data) + place, sizeof value);
        return value;
    }

    Gun *gunAt(const void *id) {
        const uint32_t place = numberAt(id, 0) >> 16U;
        return place > 0 && place <= guns.size() ? &guns[place - 1] : nullptr;
    }

    static void addWeapon(uint32_t *request, void * /*contents*/, const void *what, const void * /*options*/) {
        const auto special = current->specials.find(numberAt(what, 0x60));
        const bool isSpecial = special != current->specials.end();
        const auto weapon = isSpecial ? special->second.first : static_cast<Weapon>(numberAt(what, 0x64));
        const auto shares = [](Weapon one) { return std::ranges::find(current->sharing, one) != current->sharing.end(); };
        const bool isFull = shares(weapon) && std::ranges::count_if(current->guns, [&](const Gun &gun) {
                                                  return gun.carrier == me && shares(gun.weapon);
                                              }) >= current->places;
        const bool isRefused = isFull || (isSpecial && current->isSpecialSoldOut) ||
                               std::ranges::find(current->refused, weapon) != current->refused.end();
        const auto kind = current->stock.find(weapon);
        if (isRefused || kind == current->stock.end()) {
            return;
        }
        *request = 1;
        current->given++;
        current->ammo[static_cast<uint32_t>(weapon) + 1] += static_cast<int32_t>(numberAt(what, 0x74));
        const Look ofSpecial = {.id = isSpecial ? special->second.second : 0, .isUsed = true, .parts = {}};
        current->guns.push_back({.weapon = weapon, .looks = {isSpecial ? ofSpecial : kind->second}});
        current->connect();
    }

    static void use(NativeContext *context) {
        const uint32_t id = numberAt(context->args[1].p, 0);
        Gun *const gun = current->gunAt(context->args[1].p);
        Look &look = gun->looks[((id >> 8U) & 0xffU) - 1];
        ((id & 0xffU) != 0 ? look.parts[(id & 0xffU) - 1].isUsed : look.isUsed) = context->args[2].u != 0;
        for (Owned &owned : current->owned_) { /* the menu goes through the list now, so it has to stay */
            if (owned.id[0] >> 32U == id) {
                owned.state = context->args[2].u != 0 ? 1 : 0;
            }
        }
    }

    /* The places of the parts must stay the same until the commit, so a part that goes is only marked. */
    static void change(NativeContext *context) {
        const void *const what = context->args[1].p;
        const uint64_t *type = nullptr;
        std::memcpy(&type, what, sizeof type);
        const bool isNew = type[2] == 0xd21b3990df027728;
        const uint32_t id = numberAt(what, isNew ? 0x2c : 0x18);
        Look &look = current->guns[(id >> 16U) - 1].looks[((id >> 8U) & 0xffU) - 1];
        if (isNew) {
            look.parts.push_back({.id = numberAt(what, 0x24), .slot = WeaponSlot{numberAt(what, 0x3c)}, .isUsed = false});
        } else {
            const uint32_t part = numberAt(what, 0x14);
            std::erase_if(look.parts, [=](const Part &one) { return one.id == part; });
        }
    }

    std::map<uint32_t, Item> items_; /* sorted by id */
    std::vector<TypeSlot> slots_;
    std::vector<Entry> entries_;
    std::deque<Owned> owned_;
    std::deque<std::vector<uint32_t>> infos_;
    std::deque<std::vector<Owned *>> lists_;
    std::vector<Owned *> roots_;
    Tag tag_;
    InventoryData bag_ = {};
    uint32_t noRequest_ = 9;
    alignas(8) uint8_t component_[0x20] = {};
    alignas(8) uint8_t catalog_[0x120] = {};
    const void *catalogPointer_ = catalog_;
};

} // namespace ol::test
