#include "teleport/look_at_weapon.hpp"

#include "common/double.hpp"
#include "teleport/place_list.hpp"
#include "teleport/place_weapons.hpp"

using namespace ol;

/* The game has no picture of a unique weapon (its data gives 99 of them the same one, which is not there, and 31 none) and no model of a whole one: it puts one together, with its paint and its parts, when
 * somebody holds it. So somebody comes and holds it, and the player gets nothing. */

namespace {

/* The items that give the weapons their look, by the names that the lists of places have. */
// clang-format off
constexpr CatalogEntry looks[] = {
    {.name = "Assassin Nipper .38", .id = 0xb1ac303b},
    {.name = "Backdoor Hobo", .id = 0x8be3aa44},
    {.name = "Bae-Luxe's Bat", .id = 0x65761b58},
    {.name = "Bae-Luxe's W-10", .id = 0x9b775a81},
    {.name = "Basher Gorse 425", .id = 0x6dbbea37},
    {.name = "Black Eagle Import Kalinga .50", .id = 0x9d09b5d0},
    {.name = "Black Eagle Import M306 TMR", .id = 0xd6856f41},
    {.name = "Brainwasher 1922", .id = 0x5a297b68},
    {.name = "Brian's 1922", .id = 0xda248785},
    {.name = "Bruiser Super400", .id = 0x4024a027},
    {.name = "Buntosaurus Bat", .id = 0xdb02c2bc},
    {.name = "Candy Suxxx Bat", .id = 0x6267136c},
    {.name = "Cargo H&L .38", .id = 0x24708d4a},
    {.name = "Chromium W-10", .id = 0x38065d83},
    {.name = "Chronic Vatra", .id = 0x7ac01354},
    {.name = "Clunker 556", .id = 0x2f1c94e7},
    {.name = "Cockroach Xtreme 556", .id = 0xd127a8df},
    {.name = "Cold War 556", .id = 0x62dd0d81},
    {.name = "Conspiracist Type 9", .id = 0xf7d3f9b2},
    {.name = "Convict Kalinga .50", .id = 0x51d3a2e9},
    {.name = "Copperheads W-14", .id = 0x5e50e4e2},
    {.name = "Couch Potato Mustang .357", .id = 0x56d31b70},
    {.name = "CPD Moreland 850", .id = 0xa9d4522f},
    {.name = "Crabshack VF5", .id = 0x9da186b7},
    {.name = "Cruel Huntsman's SM-69", .id = 0xd1f59b29},
    {.name = "Cursed Knife", .id = 0xb8c92e0f},
    {.name = "Darknite Drifter", .id = 0x80cdcb78},
    {.name = "Dazzler DW-9", .id = 0x53371ed1},
    {.name = "Deadringer 1922", .id = 0xa8151ff9},
    {.name = "Dirty Drifter", .id = 0x11a1b24a},
    {.name = "Donnie's H&L .38", .id = 0xd6587a06},
    {.name = "Donnie's Knife", .id = 0x50f88a6e},
    {.name = "Double Cross Vatra", .id = 0xc40f3ec4},
    {.name = "Drug Mule KZ-59", .id = 0xec0bdc6a},
    {.name = "Dumpster K17 MCD", .id = 0x9e7557a0},
    {.name = "DWNPLY's K17", .id = 0x520e3438},
    {.name = "EJ's K17", .id = 0x4e1ccd51},
    {.name = "Eris Fresh DSG", .id = 0x0bfab262},
    {.name = "Explorer's Knife", .id = 0x02679e44},
    {.name = "FIB SM-69", .id = 0x73196453},
    {.name = "Final Chapter KVGA-12", .id = 0x79e5735b},
    {.name = "Final Chapter Shortstraw", .id = 0xe6e3a4e2},
    {.name = "Fincredible Laird 350", .id = 0x0369e5c7},
    {.name = "Firebreak SM-69", .id = 0x1d0118bb},
    {.name = "Furry DW-9", .id = 0x879291fc},
    {.name = "Gil's Kalinga .50", .id = 0x64572c77},
    {.name = "GRX 556", .id = 0x00e292b5},
    {.name = "Guardia Brothers FRA", .id = 0xe2d331af},
    {.name = "Guardia Brothers VF5", .id = 0x6856d78e},
    {.name = "Gun Nut SMS-01", .id = 0x9ba43839},
    {.name = "Gutterball Moreland 850", .id = 0xa0bb0fa6},
    {.name = "Hellspawn Comshot 12", .id = 0xec552a26},
    {.name = "Honky Tonk Mustang .357", .id = 0x1fff4d15},
    {.name = "Hostile Super400", .id = 0x0d6f81ae},
    {.name = "Hunter's Laird 350", .id = 0x50b817d4},
    {.name = "IAA SMS-01", .id = 0xf80bfc1e},
    {.name = "Internal Affairs FF-SR", .id = 0xe96513dc},
    {.name = "Iron & Oak WCR1", .id = 0x3761eb13},
    {.name = "Island Poacher FF-50", .id = 0x811509a3},
    {.name = "Jack Sheepe H&L .38", .id = 0xe7a27cdf},
    {.name = "Killtelligence SM-69", .id = 0xf2abae5d},
    {.name = "Kingfishers Akulus", .id = 0xcfe4614a},
    {.name = "Kingfishers Laird 350", .id = 0x639ca278},
    {.name = "Kingfishers W-22", .id = 0x0cb1ac53},
    {.name = "Kingpin Heathen", .id = 0x4cd636ac},
    {.name = "Kolt & Associates 556", .id = 0x60daf863},
    {.name = "Kolt & Associates Vatra", .id = 0x2734929a},
    {.name = "La Polilla Negra KZ-59", .id = 0xc487db86},
    {.name = "La Polilla Negra VF-G1", .id = 0x9f65abb0},
    {.name = "Little Cuba Hind", .id = 0xdae3171d},
    {.name = "Little Friend W-10", .id = 0x555e2464},
    {.name = "Low Point Nipper .38", .id = 0xf71dd6de},
    {.name = "Lyle's H&L .38", .id = 0xb45b016e},
    {.name = "Mahi Nipper .38", .id = 0x3a6bbcfc},
    {.name = "Marabunta Grande Hobo", .id = 0xd7979f08},
    {.name = "Marabunta Grande KZ-59", .id = 0x6ff3db61},
    {.name = "Marabunta Grande Type 9", .id = 0xffb3151d},
    {.name = "Martha's 1922", .id = 0x017f9fed},
    {.name = "Mercenary LMG 6", .id = 0x0dcc553c},
    {.name = "Midlife Crisis VF5", .id = 0xe0fb4976},
    {.name = "Mister Mangrove Laird 350", .id = 0x9d587f85},
    {.name = "Money Bag 1922", .id = 0x95ce7b6c},
    {.name = "Moneymaker W-10", .id = 0x7334a196},
    {.name = "Monty's 1922", .id = 0x95587c52},
    {.name = "Mossy Mediator", .id = 0x0616263a},
    {.name = "Neon Sunset Type 9", .id = 0x4c727943},
    {.name = "Nightmare KZ-59", .id = 0x619a96e0},
    {.name = "Nite Raptor K17", .id = 0x64c5a615},
    {.name = "Nitepower AZ1200", .id = 0xfe7650ac},
    {.name = "Pete's KZ-59", .id = 0x2c65966e},
    {.name = "Pocketblast DSG", .id = 0x21c5830f},
    {.name = "PTT Youngin$ K17", .id = 0x97e22c2f},
    {.name = "Quarter Mile ES9", .id = 0xf823d5f4},
    {.name = "Raul's 1922", .id = 0x70c4d65d},
    {.name = "Raul's CQB 556", .id = 0x2d4b3165},
    {.name = "Raul's Heist 556", .id = 0x8af6ecb7},
    {.name = "Redneck W-22", .id = 0xdbcadd80},
    {.name = "Ride Free H&L .38", .id = 0xdd6a1fb3},
    {.name = "Rogue Alpha DRX", .id = 0x20f85842},
    {.name = "Roxy's W-10", .id = 0x71500633},
    {.name = "Russo's 1922", .id = 0xe60b1c1f},
    {.name = "San4San Gorse 425", .id = 0x1eac0ce3},
    {.name = "San4San K17", .id = 0xc8db537a},
    {.name = "San4San KZ-59", .id = 0xe4e24e72},
    {.name = "Sand Storm ES9", .id = 0x026f10c5},
    {.name = "Scrapper VF5C", .id = 0xe2e00556},
    {.name = "Shack Attack W-14", .id = 0x6980d289},
    {.name = "Shark Knife", .id = 0x8d73e454},
    {.name = "Smuggler Gorse 425", .id = 0xf1652289},
    {.name = "Soldier's Combat Knife", .id = 0x6e8770ba},
    {.name = "Spangled Vatra", .id = 0x0a9f3c6b},
    {.name = "Star Spangled 556", .id = 0x5f754aa1},
    {.name = "Stoner K17 MCD", .id = 0x0eb9aede},
    {.name = "Swamp Bait Akulus", .id = 0x4b9fc780},
    {.name = "Tallaloko Knife", .id = 0x83c4ecc5},
    {.name = "The Guardian ES18", .id = 0xab657cd9},
    {.name = "The Patriarch DRX", .id = 0xfa45f3cf},
    {.name = "The Silver 1922", .id = 0x0094be96},
    {.name = "Throttler Verro", .id = 0x92ac39dc},
    {.name = "Turnt Nipper .38", .id = 0xe467d276},
    {.name = "Twin's Laird 350", .id = 0xb042ca80},
    {.name = "Tyrone's W-10", .id = 0x71ce2f14},
    {.name = "Unpacked Comshot 12", .id = 0xa634a68b},
    {.name = "Vice City Heathen", .id = 0x1cdb2cbb},
    {.name = "Watcher Pro Moreland 850", .id = 0xfc3c459d},
    {.name = "Woodhatch Longshot", .id = 0xd93f5080},
    {.name = "Zodiac Nipper .38", .id = 0x4b76ed28},
};
// clang-format on

constexpr CatalogGroup groups[] = {{.name = "Unique weapons", .icon = icons::gun, .entries = looks}};

WeaponVariant room[mostWeaponVariants];
List<const WeaponVariant> variants;

const WeaponVariant *variantOf(const CatalogEntry &entry) {
    for (const WeaponVariant &variant : variants) {
        if (variant.item == entry.id) {
            return &variant;
        }
    }
    return nullptr;
}

const char *gameNameOf(const CatalogEntry &entry) {
    const WeaponVariant *const variant = variantOf(entry);
    return variant != nullptr ? nameOf(*variant) : nullptr;
}

Texture pictureOf(const Item &item) {
    const WeaponVariant *const variant = variantOf(item.context<CatalogEntry>());
    const WeaponInfo *const info = variant != nullptr ? infoOf(variant->weapon) : nullptr;
    Texture picture = info != nullptr ? info->picture : Texture{};
    picture.isOfUsual = info != nullptr;
    return picture;
}

void choose(const CatalogEntry &entry) {
    if (const WeaponVariant *const variant = variantOf(entry)) {
        showing::weapon(*variant);
    } else {
        showHelp("This version of the game does not have it.");
    }
}

void open(const Page & /*page*/) {
    static Catalog catalog;
    variants = weaponVariants(room);
    catalog = {.groups = groups,
               .choose = choose,
               .needs = needs<weaponVariantNeeds, Inventory::weaponNeeds, showing::needs>,
               .gameNameOf = gameNameOf,
               .pictureOf = pictureOf};
    catalog.openGroup(lookAtWeaponPage, 0);
}

bool isIn(List<const CatalogEntry> entries, const CatalogEntry *entry) {
    return entry >= entries.begin() && entry < entries.end();
}

/* In one of the two lists with weapons, of which the parts have the same entries. */
bool isPlace(const CatalogEntry *entry) {
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            if (isIn(group.entries, entry)) {
                return true;
            }
        }
    }
    return false;
}

/* A place is called like its weapon, with a number when there are several. nullptr for a name that says nothing. */
const CatalogEntry *lookAt(const char *place) {
    struct Other {
        const char *place;
        const char *look;
    };
    constexpr Other others[] = {{"Black Eagle Import Kalinga", "Black Eagle Import Kalinga .50"},
                                {"Weapon pickup: San4San KZ-59 Assault Rifle", "San4San KZ-59"}};
    for (const Other &other : others) {
        place = sameText(place, other.place) ? other.look : place;
    }
    for (const CatalogEntry &look : looks) {
        const char *name = look.name;
        const char *at = place;
        while (*name != '\0' && *name == *at) {
            name++;
            at++;
        }
        if (*name == '\0' && (*at == '\0' || (at[0] == ' ' && at[1] == '#'))) {
            return &look;
        }
    }
    return nullptr;
}

} // namespace

uint32_t uniqueItemOf(const CatalogEntry *entry) {
    const CatalogEntry *look = isIn(looks, entry) ? entry : nullptr;
    if (look == nullptr && isPlace(entry)) {
        const PlaceWeapon *const found = weaponAt(*entry);
        look = found != nullptr && found->isSpecial ? lookAt(entry->name) : nullptr;
    }
    return look != nullptr ? static_cast<uint32_t>(look->id) : 0;
}

WeaponVariant uniqueWeaponOf(const CatalogEntry *entry) {
    const uint32_t item = uniqueItemOf(entry);
    if (item == 0) {
        return {};
    }
    if (variants.size() == 0) {
        variants = weaponVariants(room);
    }
    const WeaponVariant *const variant = variantOf({.id = item});
    return variant != nullptr ? *variant : WeaponVariant();
}

Page lookAtWeaponPage = {.title = "Look at a unique weapon (test)", .opened = open};
