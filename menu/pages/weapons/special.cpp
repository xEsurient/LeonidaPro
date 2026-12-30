#include "weapons/special.hpp"

#include "common/double.hpp"

using namespace ol;

namespace {

WeaponVariant room[mostWeaponVariants];
List<const WeaponVariant> variants;
CatalogEntry entries[mostWeaponVariants];
CatalogGroup groups[weaponKinds];
char labels[mostWeaponVariants][48]; /* for the second one of a weapon and the ones after it */

const WeaponVariant *variantOf(const CatalogEntry &entry) {
    for (const WeaponVariant &variant : variants) {
        if (variant.id == entry.id) {
            return &variant;
        }
    }
    return nullptr;
}

const char *gameNameOf(const CatalogEntry &entry) {
    const WeaponVariant *const variant = variantOf(entry);
    return variant != nullptr ? nameOf(*variant) : nullptr;
}

void choose(const CatalogEntry &entry) {
    const WeaponVariant *const variant = variantOf(entry);
    if (variant == nullptr) {
        return;
    }
    const Inventory inventory = Player::current().inventory();
    if (inventory.hasWeapon(variant->weapon)) {
        showHelp("You carry a weapon of this type already, and the game keeps only one. Drop that one first.");
        return;
    }
    if (!inventory.giveWeapon(*variant)) {
        showHelp("The game refused it. There may be no room for it.");
        return;
    }
    Scheduler::later({.seconds = 0.5F, .cancelOnLoad = true}, [weapon = variant->weapon] {
        const Inventory now = Player::current().inventory();
        if (now.hasWeapon(weapon)) {
            now.equip(weapon);
        } else {
            showHelp("The game did not add it.");
        }
    });
}

/* A favourite finds a row by the weapon and a number, which count in the order of the game's table: "Klose K17", "Klose
 * K17 2". So the numbers stay whatever order the page has. */
const char *numberedName(const WeaponInfo &info, int32_t row, int32_t number) {
    if (number == 1) {
        return info.englishName;
    }
    TextWriter(labels[row]).append(info.englishName, ' ', number);
    return labels[row];
}

Texture pictureOf(const Item &item) {
    const WeaponVariant *const variant = variantOf(item.context<CatalogEntry>());
    const WeaponInfo *const info = variant != nullptr ? infoOf(variant->weapon) : nullptr;
    Texture picture = info != nullptr ? info->picture : Texture{};
    picture.isOfUsual = info != nullptr; /* the game has no other, see teleport/look_at_weapon.cpp */
    return picture;
}

const char *aboutOf(const CatalogEntry & /*entry*/) {
    return showing::isRowShown ? "Stay on it, on foot, and somebody shows you the real one. The picture is of the usual weapon."
                               : "The picture is of the usual weapon of this kind.";
}

bool isBefore(const char *name, const char *other) {
    char letter = '\0';
    char otherLetter = '\0';
    do {
        letter = *name != '\0' ? nextPlainLetter(name) : '\0';
        otherLetter = *other != '\0' ? nextPlainLetter(other) : '\0';
    } while (letter == otherLetter && letter != '\0');
    return static_cast<uint8_t>(letter) < static_cast<uint8_t>(otherLetter);
}

/* From A to Z by the names that the player sees. */
void sortByName(int32_t first, int32_t end) {
    static const char *names[mostWeaponVariants]; /* only for now, as the game may move its texts */
    for (int32_t i = first; i < end; i++) {
        const CatalogEntry entry = entries[i];
        const char *const known = gameNameOf(entry);
        const char *const name = known != nullptr ? known : entry.name;
        int32_t to = i;
        for (; to > first && isBefore(name, names[to - 1]); to--) {
            entries[to] = entries[to - 1];
            names[to] = names[to - 1];
        }
        entries[to] = entry;
        names[to] = name;
    }
}

} // namespace

void openSpecialWeapons(Page &page) {
    static Catalog catalog;
    variants = weaponVariants(room);
    int32_t used = 0;
    int32_t groupCount = 0;
    for (int32_t kind = 0; kind < weaponKinds; kind++) {
        const int32_t first = used;
        for (const WeaponVariant &variant : variants) {
            const WeaponInfo *const info = infoOf(variant.weapon);
            if (info != nullptr && info->kind == static_cast<WeaponKind>(kind)) {
                int32_t number = 1;
                for (int32_t i = first; i < used; i++) {
                    number += infoOf(variantOf(entries[i])->weapon) == info ? 1 : 0;
                }
                entries[used] = {.name = numberedName(*info, used, number), .id = variant.id};
                used++;
            }
        }
        sortByName(first, used);
        if (used > first) {
            groups[groupCount++] = {.name = nameOf(static_cast<WeaponKind>(kind)),
                                    .icon = icons::gun,
                                    .entries = {&entries[first], used - first}};
        }
    }
    catalog = {.groups = {groups, groupCount},
               .choose = choose,
               .needs = needs<weaponVariantNeeds, Inventory::weaponNeeds>,
               .gameNameOf = gameNameOf,
               .pictureOf = pictureOf,
               .aboutOf = aboutOf};
    catalog.open(page);
}

WeaponVariant specialWeaponOf(const CatalogEntry *entry) {
    const bool isHere = entry >= &entries[0] && entry < &entries[mostWeaponVariants];
    const WeaponVariant *const variant = isHere ? variantOf(*entry) : nullptr;
    return variant != nullptr ? *variant : WeaponVariant();
}
