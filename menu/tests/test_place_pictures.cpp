#include "check.hpp"
#include "fake_natives.hpp"
#include "game.hpp"
#include "teleport/place_list.hpp"
#include "teleport/place_weapons.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <string>

using namespace ol;

/* The pictures of weapons in the lists of places. */

namespace {

const CatalogGroup *listNamed(const std::string &name) {
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            if (group.name == name) {
                return &group;
            }
        }
    }
    CHECK(false);
    return nullptr;
}

std::string small(std::string text) {
    for (char &letter : text) {
        letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    }
    return text;
}

/* How the names of the places call each weapon. */
const std::multimap<Weapon, std::string> words = {
    {Weapon::AdBFRA, "fra"},
    {Weapon::AdBM350, "m350"},
    {Weapon::AluminumBat, "aluminum bat"},
    {Weapon::ArrasFlasher, "flare gun"},
    {Weapon::BZIVatra, "vatra"},
    {Weapon::BaseballBat, "baseball bat"},
    {Weapon::ClawHammer, "hammer"},
    {Weapon::Cleaver, "cleaver"},
    {Weapon::ClubHammer, "club hammer"},
    {Weapon::DeeverTechDSG, "dsg"},
    {Weapon::DeeverTechGLR40, "glr40"},
    {Weapon::DeeverTechGLR40, "grenade launcher"},
    {Weapon::Duke1922, "1922"},
    {Weapon::Duke556, "556"},
    {Weapon::DukeMustang357, "mustang"},
    {Weapon::FairviewFF50, "ff-50"},
    {Weapon::FairviewFFSR, "ff-sr"},
    {Weapon::FairviewKalinga50, ".50 pistol"},
    {Weapon::FairviewKalinga50, "kalinga"},
    {Weapon::FortuneAndSonGorse425, "gorse"},
    {Weapon::FortuneAndSonLaird350, "laird 350"},
    {Weapon::FortuneAndSonMoreland850, "moreland 850"},
    {Weapon::FragGrenade, "frag grenade"},
    {Weapon::GasCan, "jerry can"},
    {Weapon::GirardiAZ1200, "az1200"},
    {Weapon::GirardiES18, "es18"},
    {Weapon::GirardiES9, "es9"},
    {Weapon::GirardiSuper400, "super400"},
    {Weapon::GirardiVerro, "verro"},
    {Weapon::GolfIron, "golf club"},
    {Weapon::GoodwinComshot12, "comshot 12"},
    {Weapon::GoodwinLMG6, "lmg 6"},
    {Weapon::HaunersHAT, "h-at"},
    {Weapon::HaunersHAT, "rocket launcher"},
    {Weapon::HawkAndLittle38, "h&l .38"},
    {Weapon::HawkAndLittleMediator, "mediator"},
    {Weapon::HillingerBoomer, "boomer"},
    {Weapon::HillingerHeathen, "heathen"},
    {Weapon::HillingerM306TMR, "m306 tmr"},
    {Weapon::KloseK17, "k17"},
    {Weapon::KloseK17MCD, "k17 mcd"},
    {Weapon::KozlovHind, "hind"},
    {Weapon::KozlovKVGA12, "kvga-12"},
    {Weapon::KozlovKZ59, "kz-59"},
    {Weapon::Machete, "machete"},
    {Weapon::MasonAndKeenLongshot, "longshot"},
    {Weapon::MasonAndKeenShortstraw, "shortstraw"},
    {Weapon::Molotov, "molotov"},
    {Weapon::Pipe, "pipe"},
    {Weapon::PipeWrench, "pipe wrench"},
    {Weapon::PoolCue, "pool cue"},
    {Weapon::SchlammDRX, "drx"},
    {Weapon::SchlammDW9, "dw-9"},
    {Weapon::ScorpioAkulus, "akulus"},
    {Weapon::ScorpioNipper38, "nipper"},
    {Weapon::Shovel, "shovel"},
    {Weapon::ShrewsburyDrifter, "drifter"},
    {Weapon::ShrewsburyHobo, "hobo"},
    {Weapon::ShrewsburySM69, "sm-69"},
    {Weapon::ShrewsburySM69, "sm69"},
    {Weapon::ShrewsburySMS01, "sms-01"},
    {Weapon::Spade, "spade"},
    {Weapon::StickyBomb, "sticky bomb"},
    {Weapon::VegetableKnife, "vegetable knife"},
    {Weapon::VomFeuerVF5, "vf5"},
    {Weapon::VomFeuerVF5C, "vf5c"},
    {Weapon::VomFeuerVFG1, "vf-g1"},
    {Weapon::WorthamW10, "w-10"},
    {Weapon::WorthamW14, "w-14"},
    {Weapon::WorthamW22, "small hunting rifle"},
    {Weapon::WorthamW22, "w-22"},
    {Weapon::WorthamWCR1, "wcr-1"},
    {Weapon::WorthamWCR1, "wcr1"},
    {Weapon::Wrench, "wrench"},
    {Weapon::ZhangWuType9, "type 9"},
};

bool isNamed(const std::string &place, Weapon weapon) {
    const std::string name = small(place);
    const auto [first, end] = words.equal_range(weapon);
    const bool isLonger = (weapon == Weapon::VomFeuerVF5 && name.find("vf5c") != std::string::npos) ||
                          (weapon == Weapon::KloseK17 && name.find("mcd") != std::string::npos) ||
                          (weapon == Weapon::Wrench && name.find("pipe") != std::string::npos);
    return !isLonger && std::any_of(first, end, [&](const auto &word) { return name.find(word.second) != std::string::npos; });
}

} // namespace

TEST(everyWeaponPlaceNamesItsWeapon) {
    /* Their names say it in other words. The knives and bats are from the game's own data. */
    const std::map<uint64_t, Weapon> others = {
        {5123, Weapon::BaseballBat},
        {9494, Weapon::AluminumBat},
        {9495, Weapon::AluminumBat},
        {5129, Weapon::BushcraftKnife},
        {7962, Weapon::BushcraftKnife},
        {8005, Weapon::BushcraftKnife},
        {3168, Weapon::BushcraftKnife},
        {3167, Weapon::DivingKnife},
        {5184, Weapon::DivingKnife},
        {3169, Weapon::CombatKnife},
    };
    /* "Sniper rifle", "Knife" or only the area. */
    const std::set<uint64_t> unknown = {6849, 6865, 6888, 6889, 6912, 6913, 6914, 9029};
    int32_t rows = 0;
    for (const char *const list : {"Unique Weapons", "Weapon Pickups"}) {
        for (const CatalogEntry &entry : listNamed(list)->entries) {
            const PlaceWeapon *const found = weaponAt(entry);
            CHECK_EQUAL(found == nullptr, unknown.contains(entry.id));
            if (found == nullptr) {
                continue;
            }
            rows++;
            CHECK(infoOf(found->weapon) != nullptr && infoOf(found->weapon)->picture.name != 0);
            const auto other = others.find(entry.id);
            const bool isRight = other != others.end() ? other->second == found->weapon : isNamed(entry.name, found->weapon);
            CHECK_EQUAL(std::string(isRight ? "" : entry.name), "");
            /* The only grenade launcher has no look of its own, and one KZ-59 that lies around has. */
            CHECK_EQUAL(found->isSpecial, (std::string(list) == "Unique Weapons" && entry.id != 3158) || entry.id == 6911);
        }
    }
    CHECK_EQUAL(rows, placeWeapons.size()); /* no place of another list */
}

TEST(aWeaponPlaceShowsItsWeapon) {
    struct {
        const char *section;
        const char *list;
        const char *part; /* or nullptr */
        const char *row;
        Weapon weapon;
        bool isSpecial;
    } const rows[] = {
        {"Loot and Weapons", "Unique Weapons", nullptr, "Brainwasher 1922", Weapon::Duke1922, true},
        {"Loot and Weapons", "Weapon Pickups", "Ambrosia (11)", "Weapon pickup: Machete #3", Weapon::Machete, false},
        {"Loot and Weapons", "Weapon Pickups", "Grassrivers (17)", "Weapon pickup: Grassrivers", Weapon::None, false},
        {"Collecting", "Messages in Bottles", nullptr, "", Weapon::None, false},
    };
    for (const auto &row : rows) {
        test::start("");
        for (const WeaponInfo &info : allWeapons()) {
            fake::loadedTextures.insert(info.picture.name);
        }
        test::openMenu();
        CHECK(test::choose("Teleport"));
        CHECK(test::choose("Places and collectibles"));
        CHECK(test::choose(row.section));
        const CatalogGroup &list = *listNamed(row.list);
        CHECK(test::choose((std::string(list.name) + " (" + std::to_string(list.entries.size()) + ")").c_str()));
        CHECK(row.part == nullptr || test::choose(row.part));
        CHECK(row.row[0] == '\0' || test::select(row.row));
        fake::drawTextureCalls.clear();
        test::frames(2);
        CHECK_EQUAL(fake::drawTextureCalls.empty(), row.weapon == Weapon::None);
        if (!fake::drawTextureCalls.empty()) {
            CHECK_EQUAL(fake::drawTextureCalls.back().args[0].u, infoOf(row.weapon)->picture.name);
        }
        CHECK_EQUAL(test::shows("Has a special look"), row.isSpecial);                 /* on the card */
        CHECK_EQUAL(test::shows("The picture shows the usual weapon"), row.isSpecial); /* under the menu */
    }
}
