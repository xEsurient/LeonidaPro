#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_keyboard.hpp"
#include "game.hpp"
#include "recorded.hpp"
#include "core/search.hpp"
#include "teleport/place_list.hpp"
#include "teleport/finds.hpp"
#include "teleport/scan_list.hpp"
#include "teleport/spot.hpp"
#include "teleport/teleport.hpp"
#include "people/model_list.hpp"
#include "ol_build.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

using namespace ol;

namespace {

using Invincible = test::Recorded<natives::entityInvincible>;
using Velocity = test::Recorded<natives::entitySetVelocity>;
using Explosion = test::Recorded<natives::pedExplosion>;
using RayStart = test::Recorded<natives::rayStart>;
using Move = test::Recorded<natives::entityMove>;
using Freeze = test::Recorded<natives::entityFreeze>;
using Health = test::Recorded<natives::entityHealth>;
using Height = test::Recorded<natives::entityHeight>;
using InVehicle = test::Recorded<natives::pedVehicle>;
using Stars = test::Recorded<natives::wantedLevel>;
using SetStars = test::Recorded<natives::wantedSet>;
using Ammo = test::Recorded<menu::natives::pedInfiniteAmmo>;
using Fuel = test::Recorded<natives::vehicleSetFuel>;
using SetWeather = test::Recorded<natives::weatherSet>;

uint64_t bitsOf(float number) {
    return __builtin_bit_cast(uint32_t, number);
}

/* Settings are read by start(), so natives are put in place after it. */
void startWith(const char *settings) {
    test::start(settings);
    Invincible::use();
    Velocity::use();
    Move::use();
    Freeze::use();
    Health::use();
    Health::result = 200;
    Height::use();
    Height::result = bitsOf(1.0F);
    InVehicle::use();
}

} // namespace

TEST(everyPageOpensInBothKindsOfGame) {
    /* Without any of the extra natives, as when the search fails, and then with all. */
    for (const bool isComplete : {false, true}) {
        for (const char *page : {"Player", "Weapons", "Vehicles", "Teleport", "Collectibles", "Missions", "Money", "Items", "Clothes and looks", "People",
                                 "World", "Chaos", "Camera", "Display", "Radio", "Settings", "About"}) {
            test::start();
            test::putRest(needs<menu::natives::pedInfiniteAmmo, menu::natives::vehicleTracker>);
            if (!isComplete) {
                test::remove(menu::natives::pedInfiniteAmmo);
                test::remove(menu::natives::vehicleTracker);
            }
            test::openMenu();
            CHECK(test::choose(page));
            CHECK(!test::shows(">Main Menu<"));
            for (int32_t i = 0; i < 45; i++) {
                test::press(buttons::padDown);
            }
        }
    }
}

TEST(godModeStaysOnAndGoesOff) {
    startWith("player_god=1\n");
    test::frames(40);
    CHECK(Invincible::count >= 2); /* again and again, as the game forgets it */
    CHECK_EQUAL(Invincible::args[2].i, 1);
    test::openMenu();
    CHECK(test::choose("Turn everything off"));
    test::frames(2);
    CHECK_EQUAL(Invincible::args[2].i, 0);
}

TEST(turningEverythingOffStopsExplosiveShots) {
    startWith("weapon_explosion=1\n");
    test::putRest(needs<natives::pedExplosion, cameraRayNeeds>);
    test::openMenu();
    CHECK(test::choose("Weapons"));
    CHECK(test::select("Explosive shots"));
    CHECK(test::shows("Grenade"));
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
    CHECK(test::choose("Weapons"));
    CHECK(test::select("Explosive shots"));
    CHECK(!test::shows("Grenade"));
}

TEST(superJumpLandsSafely) {
    static bool isJumping;
    using CanFall = test::Recorded<menu::natives::pedCanRagdoll>;
    isJumping = false;
    startWith("player_super_jump=1\n");
    CanFall::use();
    test::put(menu::natives::pedJumping, +[](NativeContext *context) { context->result[0].u = isJumping; });
    test::putRest(needs<Entity::moveNeeds>);
    test::frames(40);
    CHECK_EQUAL(Invincible::count, 0);
    isJumping = true;
    test::frame(buttons::square);
    CHECK_EQUAL(Invincible::args[2].i, 1);
    CHECK_EQUAL(CanFall::args[2].i, 0);
    Height::result = bitsOf(12.0F);
    test::frames(50);
    isJumping = false; /* they fall now */
    test::frames(50);
    CHECK_EQUAL(Invincible::args[2].i, 1);
    CHECK_EQUAL(CanFall::args[2].i, 0);
    Height::result = bitsOf(1.0F);
    test::frames(5);
    CHECK_EQUAL(Invincible::args[2].i, 1);
    test::frames(60);
    CHECK_EQUAL(Invincible::args[2].i, 0);
    CHECK_EQUAL(CanFall::args[2].i, 1);
}

TEST(explosiveShotsComeOnceForEachPressWhileAiming) {
    startWith("weapon_explosion=1\n");
    Explosion::use();
    RayStart::use();
    RayStart::result = 1;
    Vec3 cameraForward = {.y = 1.0F};
    test::put(addresses::cameraForward, &cameraForward);
    test::put(natives::cameraPosition, +[](NativeContext *context) {
        std::memcpy(context->result, &fake::playerPosition, sizeof(Vec3));
    });
    test::put(natives::rayResult, +[](NativeContext *context) {
        constexpr int32_t hit = 1;
        const Vec3 end = fake::playerPosition + Vec3{.y = 20.0F};
        std::memcpy(context->args[1].p, &hit, sizeof hit);
        std::memcpy(context->args[2].p, &end, sizeof end);
        context->result[0].u = 2;
    });
    test::putRest(needs<natives::pedExplosion, cameraRayNeeds>);
    test::openMenu();
    CHECK(test::choose("Weapons"));
    CHECK(test::select("Explosive shots"));
    test::press(buttons::padRight);
    test::press(test::openCombo);

    test::press(buttons::r2);
    CHECK_EQUAL(Explosion::count, 0); /* not aiming */
    for (int32_t i = 0; i < 12; i++) {
        test::frame(buttons::l2 | buttons::r2);
    }
    CHECK_EQUAL(Explosion::count, 1); /* held down: a burst cannot flood the game */
    for (int32_t i = 0; i < 3; i++) {
        test::frame(buttons::l2);
        test::frame(buttons::l2 | buttons::r2);
    }
    CHECK_EQUAL(Explosion::count, 4);
}

TEST(glideProtectsTheLandingAndThenLetsGo) {
    startWith("");
    Invincible::use();
    test::put(natives::entityVelocity, +[](NativeContext *context) {
        const Vec3 falling = {.z = -8.0F};
        std::memcpy(context->result, &falling, sizeof falling);
    });
    test::putRest(needs<Entity::velocityNeeds, Entity::invincibleNeeds, natives::entityHeight>);
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Moves"));
    CHECK(test::choose("Glide"));
    Height::result = bitsOf(10.0F);
    test::frames(2);
    CHECK_EQUAL(Invincible::args[2].i, 1);
    Height::result = bitsOf(1.0F);
    test::frames(40);
    CHECK_EQUAL(Invincible::args[2].i, 0);
}

TEST(neverWantedClearsTheStars) {
    startWith("player_never_wanted=1\n");
    Stars::use();
    SetStars::use();
    test::frames(12);
    CHECK_EQUAL(SetStars::count, 0);
    Stars::result = 3;
    test::frames(12);
    CHECK(SetStars::count > 0);
    CHECK_EQUAL(SetStars::args[2].i, 0);
}

TEST(ammoIsLeftAloneUntilItIsOn) {
    startWith("");
    Ammo::use();
    test::frames(40);
    CHECK_EQUAL(Ammo::count, 0);
    startWith("weapon_ammo=1\n");
    Ammo::use();
    test::frames(20);
    CHECK(Ammo::count > 0);
    CHECK_EQUAL(Ammo::args[2].i, 1);
}

TEST(nothingIsDoneToAVehicleOnFoot) {
    startWith("vehicle_fuel=1\n"
              "vehicle_unbreakable=1\nvehicle_boosts=1\nvehicle_jumps=1\nvehicle_repairs=1\n");
    Fuel::use();
    test::frames(100);
    test::frame(buttons::l3 | buttons::r3);
    CHECK_EQUAL(Fuel::count, 0);
    CHECK_EQUAL(Velocity::count, 0);
    CHECK_EQUAL(Invincible::count, 0);
}

TEST(weatherIsSetWithCross) {
    startWith("world_weather=8\n");
    test::putRest(needs<World::weatherNeeds>);
    SetWeather::use();
    test::openMenu();
    CHECK(test::choose("World"));
    CHECK(test::choose("Weather"));
    CHECK_EQUAL(SetWeather::count, 1);
    CHECK_EQUAL(static_cast<uint32_t>(SetWeather::args[0].u), static_cast<uint32_t>(ol::Weather::Shower));
}

namespace {

using ClearWeather = test::Recorded<natives::weatherClear>;

void useWeatherNatives() {
    SetWeather::use();
    ClearWeather::use();
}

bool isWeather(Weather weather, bool stays) {
    return static_cast<uint32_t>(SetWeather::args[0].u) == static_cast<uint32_t>(weather) &&
           (SetWeather::args[2].u != 0) == stays;
}

} // namespace

TEST(keepingTheWeatherWorksAtOnce) {
    startWith("world_weather=8\n");
    useWeatherNatives();
    test::openMenu();
    CHECK(test::choose("World"));
    CHECK(test::choose("Keep this weather"));
    CHECK(test::choose("Keep this weather"));
    CHECK_EQUAL(SetWeather::count, 0); /* the player has set none yet */

    CHECK(test::choose("Weather"));
    CHECK(isWeather(Weather::Shower, true));
    test::press(buttons::padRight); /* only looked at */
    CHECK(test::choose("Keep this weather"));
    CHECK_EQUAL(SetWeather::count, 2);
    CHECK(isWeather(Weather::Shower, false));
    test::press(buttons::cross);
    CHECK_EQUAL(SetWeather::count, 3);
    CHECK(isWeather(Weather::Shower, true));

    CHECK(test::choose("Natural weather"));
    CHECK_EQUAL(ClearWeather::count, 1);
    CHECK(test::choose("Keep this weather"));
    CHECK_EQUAL(SetWeather::count, 3);
}

TEST(turningEverythingOffGivesTheWeatherBack) {
    startWith("");
    useWeatherNatives();
    test::openMenu();
    CHECK(test::choose("Turn everything off"));
    CHECK_EQUAL(ClearWeather::count, 0); /* it is the game's own */
    CHECK(test::choose("World"));
    CHECK(test::choose("Weather"));
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
    CHECK_EQUAL(ClearWeather::count, 1);
    CHECK(test::choose("Turn everything off"));
    CHECK_EQUAL(ClearWeather::count, 1);
}

TEST(chaosIsNeverSavedAndGoesOff) {
    using Explosion = test::Recorded<natives::explosion>;
    using Cars = test::FakeEntities<1>;
    startWith("chaos_fire=1\nchaos_hole=1\n"); /* from an older version */
    Cars::use(EntityKind::Vehicle);
    Cars::set(0, 0x100, 1);
    test::putRest(needs<Entity::velocityNeeds>);
    Explosion::use();
    test::put(natives::surfaceHeight, +[](NativeContext *context) { context->result[0].u = 1; });
    test::frames(600);
    CHECK_EQUAL(Explosion::count, 0);
    CHECK_EQUAL(Velocity::count, 0);

    test::openMenu();
    CHECK(test::choose("Chaos"));
    CHECK(test::choose("Meteor shower"));
    CHECK(test::choose("Black hole for vehicles"));
    test::frames(600);
    CHECK(Explosion::count > 0);
    CHECK(Velocity::count > 0);

    static uint8_t mission;
    mission = 1;
    test::put(menu::addresses::missionFlag, &mission);
    Explosion::count = Velocity::count = 0;
    test::frames(600);
    CHECK_EQUAL(Explosion::count, 0);
    CHECK_EQUAL(Velocity::count, 0);
    CHECK(test::shows("Paused for the mission."));
    mission = 0;
    test::frames(600);
    CHECK(Explosion::count > 0);
    CHECK(Velocity::count > 0);
    CHECK(!test::shows("Paused for the mission."));
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
    Explosion::count = Velocity::count = 0;
    test::frames(600);
    CHECK_EQUAL(Explosion::count, 0);
    CHECK_EQUAL(Velocity::count, 0);
    test::press(test::openCombo);
    CHECK(!test::game.saved.empty());
    CHECK(test::game.saved.find("chaos_") == std::string::npos);
}

TEST(flyingFreezesAndLetsGo) {
    using Collision = test::Recorded<menu::natives::entityCollision>;
    startWith("");
    test::putRest(needs<natives::entityMove, natives::entityFreeze, addresses::cameraForward>);
    Collision::use();
    Move::use();
    Freeze::use();
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Moves"));
    CHECK(test::choose("Fly through walls"));
    test::frames(20);
    CHECK(Freeze::count > 0);
    CHECK_EQUAL(Freeze::args[2].i, 1);
    CHECK(Move::count > 10);
    CHECK_EQUAL(Collision::args[2].u, 0);
    CHECK_EQUAL(Collision::args[4].u, 1);
    const Vec3 place = Move::argument<Vec3>(2); /* no stick is held, so it stays */
    CHECK(place.distance({.x = 1.5F, .y = -2.25F, .z = 30.0F}) < 0.01F);
    CHECK(test::choose("Fly through walls"));
    test::frames(2);
    CHECK_EQUAL(Freeze::args[2].i, 0);
    CHECK_EQUAL(Collision::args[2].u, 1);
}

TEST(aTeleportHoldsWhoeverFlies) {
    startWith("");
    test::putRest(needs<menu::natives::entityCollision, addresses::cameraForward>);
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Moves"));
    CHECK(test::choose("Fly through walls"));
    test::frames(20);
    CHECK(Player::teleport({.x = 100.0F, .y = 100.0F, .z = 900.0F}));
    test::frames(5);
    CHECK(Player::isTeleporting());
    CHECK_EQUAL(Freeze::args[2].i, 1);
    test::frames(40);
    CHECK(!Player::isTeleporting());
    CHECK(test::choose("Fly through walls"));
    test::frames(2);
    CHECK_EQUAL(Freeze::args[2].i, 0);
}

TEST(bookmarksAreKept) {
    startWith("");
    test::openMenu();
    CHECK(test::choose("Teleport"));
    CHECK(test::choose("My places"));
    CHECK(test::shows(">Empty<") || test::select("Saved"));
    CHECK(test::choose("Save where I am"));
    test::press(test::openCombo);
    const std::string saved = test::game.saved;
    CHECK(saved.find("teleport_bookmarks=") != std::string::npos);

    test::start(saved.c_str());
    Move::use();
    test::putRest(needs<Player::teleportNeeds>);
    Move::use();
    test::openMenu();
    CHECK(test::choose("Teleport"));
    CHECK(test::choose("My places"));
    CHECK(test::choose("Go there"));
    test::frames(400);
    CHECK(Move::count >= 1);
    CHECK(Move::argument<Vec3>(2).distance({.x = 1.5F, .y = -2.25F, .z = 30.0F}) < 0.01F);
}

TEST(placesAreInTheWorld) {
    int32_t total = 0;
    std::set<uint64_t> places;
    for (const PlaceSection &section : placeSections) {
        CHECK(section.groups.size() > 0 && section.groups.size() <= Catalog::mostGroups);
        for (const CatalogGroup &group : section.groups) {
            CHECK(group.entries.size() > 0 && group.entries.size() <= Catalog::mostEntries);
            for (const CatalogEntry &entry : group.entries) {
                const Vec3 spot = spotOf(entry);
                CHECK(entry.name[0] != '\0');
                CHECK(std::fabs(spot.x) < 12000.0F && std::fabs(spot.y) < 12000.0F && spot.z < 1000.0F);
                places.insert(entry.id);
                total++;
            }
        }
    }
    CHECK_EQUAL(total, 1550 + 566 + 68 + 7206 + 2 + 69 + 886 - 2 + 3 - 30 + 4 - 46 + 136 - 15 - 4 - 4 - 12 - 94 - 33); /* one was there twice, one is only a leftover of the game; a wreck has four spots with coins; repeats at one spot are one pin; entrances of bunkers and a lift; labs and stations that were there twice; easter eggs of another map, those told twice; magazines that were there twice; cards with two pins, places to eat in two lists, safes with a number and a name */
    CHECK_EQUAL(static_cast<int32_t>(places.size()), total);
}

/* They take 8 bytes each, and give back exactly what the list says. */
TEST(spotsKeepEveryCentimetre) {
    constexpr Spot spots[] = {
        {-10728.00F, 9414.10F, 411.94F}, {20971.51F, -10485.76F, -9999.99F}, {-5702.04F, 0.01F, -0.01F},
        {1.10F, -2.20F, -100000.00F},    {1.10F, -2.20F, -101000.00F},       {1.10F, -2.20F, -107000.00F},
    };
    constexpr Vec3 expected[] = {
        {-10728.00F, 9414.10F, 411.94F}, {20971.51F, -10485.76F, -9999.99F}, {-5702.04F, 0.01F, -0.01F},
        {1.10F, -2.20F, -100000.00F},    {1.10F, -2.20F, -101000.00F},       {1.10F, -2.20F, -107000.00F},
    };
    for (size_t i = 0; i < std::size(spots); i++) {
        const Vec3 spot = spots[i].position();
        CHECK(spot.x == expected[i].x && spot.y == expected[i].y && spot.z == expected[i].z);
    }
}

/* "Car Showroom" of the game is 80 m below a street, with nothing there. */
TEST(carDealershipsAreAboveTheGround) {
    int32_t seen = 0;
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            if (std::string(group.name) == "Car Dealerships") {
                for (const CatalogEntry &entry : group.entries) {
                    CHECK(spotOf(entry).z > 0.0F);
                    seen++;
                }
            }
        }
    }
    CHECK_EQUAL(seen, 5);
}

TEST(theFirstWreckHasFourSpotsWithCoins) {
    int32_t seen = 0;
    std::set<uint32_t> records;
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            for (const CatalogEntry &entry : group.entries) {
                if (std::string(entry.name).find("Nuestra Señora del Ocio: ") == 0) {
                    const Vec3 spot = spotOf(entry);
                    CHECK(spot.distance({.x = -483.0F, .y = -5265.0F, .z = -30.0F}) < 20.0F);
                    CHECK_EQUAL(std::string(group.name), std::string("Gold Doubloons"));
                    CHECK(hasFind(entry)); /* one record for each spot, also when it has three coins */
                    records.insert(recordOf(entry));
                    seen++;
                }
            }
        }
    }
    CHECK_EQUAL(seen, 4);
    CHECK_EQUAL(records.size(), size_t{4});
}

/* The source named a thing after the nearest shop, "Fumigation House (book swap, 142 m)", which is somewhere else. */
TEST(placesAreNamedByWhereTheyAre) {
    int32_t withoutHeight = 0;
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            std::set<std::string> names;
            for (const CatalogEntry &entry : group.entries) {
                const std::string name = entry.name;
                CHECK(name.find(" m)") == std::string::npos);
                CHECK(name.size() < 80);
                names.insert(name);
                withoutHeight += spotOf(entry).z < -1000.0F ? 1 : 0;
            }
            CHECK(names.size() + 3 > static_cast<size_t>(group.entries.size()));
        }
    }
    CHECK(withoutHeight < 2670);
}

/* Without a height the menu looks for the floor from above, and an ATM in a shop is below a roof. */
TEST(everyAtmHasAHeight) {
    int32_t seen = 0;
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            for (const CatalogEntry &entry : group.entries) {
                if (std::string(entry.name).find("ATM: ") == 0) {
                    CHECK(spotOf(entry).z > -10.0F);
                    seen++;
                }
            }
        }
    }
    CHECK(seen > 200);
}

std::string savedAs(const std::vector<uint32_t> &numbers) {
    constexpr char digits[] = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_";
    std::string text;
    for (const uint32_t number : numbers) {
        for (int32_t shift = 30; shift >= 0; shift -= 6) {
            text += digits[(number >> static_cast<uint32_t>(shift)) & 63U];
        }
    }
    return text + "\n";
}

/* How many places of a list are in its parts. */
int32_t partsOf(const CatalogGroup &group) {
    int32_t places = 0;
    for (const CatalogGroup &part : placeParts) {
        if (part.entries.begin() >= group.entries.begin() && part.entries.begin() < group.entries.end()) {
            CHECK(part.entries.begin() == group.entries.begin() + places); /* right after the one before */
            places += part.entries.size();
        }
    }
    return places;
}

TEST(partsHoldTheirWholeList) {
    int32_t split = 0;
    int32_t places = 0;
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            const int32_t inParts = partsOf(group);
            CHECK(inParts == 0 || inParts == group.entries.size());
            CHECK(inParts != 0 || group.entries.size() < 250);
            split += inParts != 0 ? 1 : 0;
            places += inParts;
        }
    }
    CHECK_EQUAL(split, 19);
    int32_t all = 0;
    for (const CatalogGroup &part : placeParts) {
        all += part.entries.size();
    }
    CHECK_EQUAL(all, places); /* none is outside of the lists */
}

TEST(everyPartOpensAndTeleports) {
    startWith("");
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            for (const CatalogGroup &part : placeParts) {
                if (part.entries.begin() < group.entries.begin() || part.entries.begin() >= group.entries.end()) {
                    continue;
                }
                test::start("");
                test::putRest(needs<Player::teleportNeeds>);
                test::openMenu();
                CHECK(test::choose("Teleport"));
                CHECK(test::choose("Places and collectibles"));
                CHECK(test::choose(section.name));
                CHECK(test::choose((std::string(group.name) + " (" + std::to_string(group.entries.size()) + ")").c_str()));
                CHECK(test::choose((std::string(part.name) + " (" + std::to_string(part.entries.size()) + ")").c_str()));
                const CatalogEntry &last = part.entries[part.entries.size() - 1];
                CHECK_EQUAL(std::string(test::choose(last.name) ? "" : std::string(part.name) + ": " + last.name), "");
                CHECK(Player::isTeleporting());
                test::press(test::openCombo);
                test::frames(400);
                CHECK(std::string(test::game.saved).find("teleport_last_id=" + savedAs({static_cast<uint32_t>(last.id) + 1})) != std::string::npos);
            }
        }
    }
}

TEST(everyPlaceListOpensAndTeleports) {
    startWith("");
    Move::use();
    test::putRest(needs<Player::teleportNeeds>);
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            test::start("");
            test::putRest(needs<Player::teleportNeeds>);
            Move::use();
            test::openMenu();
            CHECK(test::choose("Teleport"));
            CHECK(test::choose("Places and collectibles"));
            CHECK(test::choose(section.name));
            const std::string label = std::string(group.name) + " (" + std::to_string(group.entries.size()) + ")";
            CHECK(test::choose(label.c_str()));
            if (partsOf(group) > 0) {
                CHECK(test::choose(("All of them (" + std::to_string(group.entries.size()) + ")").c_str()));
            }
            CHECK(test::choose(group.entries[0].name));
            test::frames(3);
            const Vec3 spot = spotOf(group.entries[0]);
            if (spot.z < -1000.0F) { /* waits for the ground, and goes back as this world has none */
                CHECK_EQUAL(Move::count, 1);
                const Vec3 loaded = Move::argument<Vec3>(2);
                CHECK(loaded.z > -100.0F && loaded.z < 400.0F); /* the world only loads near its surface */
                CHECK((loaded - spot).horizontalLength() < 8.1F); /* a thing to look at is not stood on */
                test::frames(700);
                if (floorOf(group.entries[0]) == PlaceFloor::Water) { /* at sea, where no ground is needed */
                    CHECK_EQUAL(Move::count, 2);
                    CHECK_EQUAL(Move::argument<Vec3>(2).z, 1.0F);
                    continue;
                }
                CHECK_EQUAL(Move::count, 5);
                continue;
            }
            CHECK(Move::count > 0);
            const Vec3 sent = Move::argument<Vec3>(2);
            CHECK((sent - spot).horizontalLength() < 8.1F); /* a scan is looked at */
        }
    }
}

/* A tower at the first landmark, and a street around it. */
TEST(landmarksAreSeenFromTheStreet) {
    static Vec3 middle;
    const CatalogEntry &landmark = placeSections[0].groups[0].entries[0];
    middle = spotOf(landmark);
    for (const bool isOnTop : {false, true}) {
        startWith(isOnTop ? "teleport_arrival=2\n" : "");
        test::putRest(needs<Player::teleportNeeds>);
        Move::use();
        test::put(
            natives::surfaceHeight, +[](NativeContext *context) {
                Vec3 from;
                std::memcpy(&from, context->args, sizeof from);
                const float height = (from - middle).horizontalLength() < 25.0F ? 40.0F : 4.0F;
                std::memcpy(context->args[3].p, &height, sizeof height);
                context->result[0].u = 1;
            });
        test::openMenu();
        CHECK(test::choose("Teleport"));
        CHECK(test::choose("Places and collectibles"));
        CHECK(test::choose(placeSections[0].name));
        const std::string label = "Landmarks (" + std::to_string(placeSections[0].groups[0].entries.size()) + ")";
        CHECK(test::choose(label.c_str()));
        CHECK(test::choose(landmark.name));
        test::frames(200);
        CHECK(!Player::isTeleporting());
        const Vec3 landed = Move::argument<Vec3>(2);
        CHECK_EQUAL(landed.z, isOnTop ? 41.0F : 5.0F);
        CHECK((landed - middle).horizontalLength() < (isOnTop ? 0.1F : 60.0F));
    }
}

/* A tower with a floor inside stands at the waypoint. */
TEST(theWaypointFollowsWhereToLand) {
    static constexpr Vec3 middle = {.x = 300.0F, .y = -200.0F};
    struct Case {
        const char *setting;
        bool isAtMiddle;
        float height;
    };
    constexpr Case cases[] = {
        {"", false, 5.0F},
        {"teleport_arrival=1\n", false, 5.0F},
        {"teleport_arrival=2\n", true, 41.0F},
        {"teleport_arrival=3\n", true, 7.0F},
    };
    for (const Case &one : cases) {
        startWith(one.setting);
        test::putRest(needs<Player::teleportNeeds, menu::natives::waypointIsSet>);
        test::put(menu::natives::waypointIsSet, +[](NativeContext *context) { context->result[0].u = 1; });
        test::put(menu::natives::waypointPlace, +[](NativeContext *context) { std::memcpy(context->result, &middle, sizeof middle); });
        Move::use();
        test::put(
            natives::surfaceHeight, +[](NativeContext *context) {
                Vec3 from;
                std::memcpy(&from, context->args, sizeof from);
                const bool isTower = (from - middle).horizontalLength() < 25.0F;
                const float height = isTower && from.z > 40.0F ? 40.0F : isTower ? 6.0F : 4.0F;
                std::memcpy(context->args[3].p, &height, sizeof height);
                context->result[0].u = from.z > height ? 1 : 0;
            });
        test::openMenu();
        CHECK(test::choose("Teleport"));
        CHECK(test::choose("To the waypoint"));
        test::frames(600);
        CHECK(!Player::isTeleporting());
        const Vec3 landed = Move::argument<Vec3>(2);
        CHECK_EQUAL(landed.z, one.height);
        CHECK_EQUAL((landed - middle).horizontalLength() < 0.1F, one.isAtMiddle);
        CHECK((landed - middle).horizontalLength() < 60.0F);
    }
}

TEST(scansComeOneAfterTheOther) {
    CHECK_EQUAL(scanLists.size(), 6);
    CHECK_EQUAL(scanLists[0].size() + scanLists[1].size() + scanLists[2].size(), 31 + 35 + 23);
    for (const List<const ScanTarget> &list : scanLists) { /* each is in the lists of places too, for its mark */
        for (const ScanTarget &target : list) {
            int32_t found = 0;
            for (const PlaceSection &section : placeSections) {
                for (const CatalogGroup &group : section.groups) {
                    for (const CatalogEntry &entry : group.entries) {
                        const Vec3 spot = spotOf(entry);
                        found += std::fabs(spot.x - target.x) < 0.1F && std::fabs(spot.y - target.y) < 0.1F ? 1 : 0;
                    }
                }
            }
            if (found == 0) {
                std::printf("no place for %s\n", target.name);
            }
            CHECK(found > 0);
        }
    }
    startWith("teleport_scan_kind=1\n");
    test::putRest(needs<Player::teleportNeeds>);
    Move::use();
    test::put(
        natives::surfaceHeight, +[](NativeContext *context) {
            constexpr float height = 4.0F;
            std::memcpy(context->args[3].p, &height, sizeof height);
            context->result[0].u = 1;
        });
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Phone scans (WAiNK)"));
    for (int32_t i = 0; i < 2; i++) {
        const ScanTarget &target = scanLists[1][i];
        CHECK(test::choose("Next one"));
        test::frames(100);
        const Vec3 way = Move::argument<Vec3>(2) - Vec3{.x = target.x, .y = target.y};
        CHECK(way.horizontalLength() > 5.0F && way.horizontalLength() < 10.0F); /* not on it */
        test::frames(130);
        CHECK(test::game.help.find(target.name) != std::string::npos);
        CHECK(test::game.help.find(target.what) != std::string::npos);
    }
    test::press(test::openCombo);
    const std::string saved = test::game.saved;
    CHECK(saved.find("teleport_scans=") != std::string::npos);
    test::start(saved.c_str());
    test::putRest(needs<Player::teleportNeeds>);
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Phone scans (WAiNK)"));
    CHECK(test::select("Now"));
    CHECK(test::shows(scanLists[1][1].name));
}

TEST(anyListGoesOnFromTheLastPlace) {
    const CatalogGroup *chosen = nullptr;
    const PlaceSection *section = nullptr;
    int32_t lists = 0;
    for (const PlaceSection &one : placeSections) {
        for (const CatalogGroup &group : one.groups) {
            lists++;
            if (chosen == nullptr && spotOf(group.entries[group.entries.size() - 1]).z > -1000.0F &&
                group.entries.size() > 3 && spotOf(group.entries[1]).z > -1000.0F && lists > 5) {
                chosen = &group;
                section = &one;
            }
        }
    }
    CHECK(lists <= 200); /* what the menu has room for */
    CHECK(chosen != nullptr);
    startWith("");
    test::putRest(needs<Player::teleportNeeds>);
    Move::use();
    test::put(
        natives::surfaceHeight, +[](NativeContext *context) {
            constexpr float height = 4.0F;
            std::memcpy(context->args[3].p, &height, sizeof height);
            context->result[0].u = 1;
        });
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Go through a list"));
    CHECK(test::choose("Next place")); /* nothing to go on from */
    CHECK_EQUAL(Move::count, 0);
    test::press(buttons::circle);
    CHECK(test::choose("Places and collectibles"));
    CHECK(test::choose(section->name));
    CHECK(test::choose((std::string(chosen->name) + " (" + std::to_string(chosen->entries.size()) + ")").c_str()));
    CHECK(test::choose(chosen->entries[0].name));
    test::frames(300);
    CHECK(!Player::isTeleporting());
    test::press(test::openCombo);
    const std::string saved = test::game.saved;
    CHECK(saved.find("teleport_list_ids=") != std::string::npos);

    test::start(saved.c_str());
    test::putRest(needs<Player::teleportNeeds>);
    Move::use();
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Go through a list"));
    CHECK(test::select("Reached"));
    CHECK(test::shows(chosen->name));
    CHECK(test::choose("Next place"));
    test::frames(3);
    const Vec3 spot = spotOf(chosen->entries[1]);
    CHECK((Move::argument<Vec3>(2) - spot).horizontalLength() < 0.1F);
    CHECK(test::select("Reached"));
    CHECK(test::shows(("2 of " + std::to_string(chosen->entries.size())).c_str()) ||
          test::shows(("2 of " + std::to_string(chosen->entries.size()) + ": " + chosen->entries[1].name).c_str()));
}

namespace {

/* The same characters as in the settings file. */

/* What Reached says after a start with these settings: list and place, both as text. */
bool reaches(const std::string &settings, const CatalogGroup &group, int32_t row) {
    test::start(settings.c_str());
    test::putRest(needs<Player::teleportNeeds>);
    test::openMenu();
    const bool isThere = test::choose("Collectibles") && test::choose("Go through a list") && test::select("Reached");
    const std::string count = std::to_string(row) + " of " + std::to_string(group.entries.size());
    return isThere && test::shows(group.name) &&
           (test::shows(count.c_str()) || test::shows((count + ": " + group.entries[row - 1].name).c_str()));
}

} // namespace

/* A new version may add places to a list, move them or take them away. */
TEST(aSavedPlaceIsFoundAgainInAnotherOrder) {
    const CatalogGroup &group = placeSections[0].groups[1]; /* the second list */
    const uint32_t id = group.entries[4].id + 1U;
    const std::string rows = "teleport_list=" + savedAs({2}) + "teleport_list_places=" + savedAs({0, 9});
    CHECK(reaches(rows, group, 9)); /* a file of 1.39.0 or older has only rows */
    CHECK(reaches(rows + "teleport_last_id=" + savedAs({id}) + "teleport_list_ids=" + savedAs({0, id}), group, 5));
    const std::string moved = "teleport_list=" + savedAs({1}) + "teleport_list_places=" + savedAs({9});
    CHECK(reaches(moved + "teleport_last_id=" + savedAs({id}) + "teleport_list_ids=" + savedAs({id}), group, 5)); /* also in another list */
    CHECK(reaches(rows + "teleport_list_ids=" + savedAs({0, 60'000}), group, 8)); /* the place is gone */
    const auto size = static_cast<int32_t>(group.entries.size());
    CHECK(reaches("teleport_list=" + savedAs({2}) + "teleport_list_places=" + savedAs({0, 4'000'000'000U}), group, size));
}

TEST(aMagazineInAPenthouseIsNotLookedForOnTheStreet) {
    startWith("");
    test::putRest(needs<Player::teleportNeeds>);
    Move::use();
    test::put(
        natives::surfaceHeight, +[](NativeContext *context) { /* a tower with a floor at 108 m, and its street */
            Vec3 from;
            std::memcpy(&from, context->args, sizeof from);
            const float height = from.z > 112.0F ? 112.0F : from.z > 108.0F ? 108.0F : 2.0F;
            std::memcpy(context->args[3].p, &height, sizeof height);
            context->result[0].u = 1;
        });
    test::openMenu();
    CHECK(test::choose("Teleport"));
    CHECK(test::choose("Places and collectibles"));
    CHECK(test::choose("Collecting"));
    const std::string label = "Curiosities (" + std::to_string(placeSections[0].groups[1].entries.size()) + ")";
    CHECK(test::choose(label.c_str()));
    CHECK(test::choose("Pout Magazine: Orange-Purple Neon Cat Eye"));
    test::frames(200);
    CHECK(!Player::isTeleporting());
    const Vec3 end = Move::argument<Vec3>(2);
    CHECK(end.z > 108.0F && end.z < 112.0F);
    CHECK((end - Vec3{.x = 1486.9F, .y = 77.4F}).horizontalLength() < 1.0F);
}

TEST(whatIsDoneIsMarkedAndSkipped) {
    startWith("");
    test::putRest(needs<Player::teleportNeeds>);
    Move::use();
    test::put(
        natives::surfaceHeight, +[](NativeContext *context) {
            constexpr float height = 4.0F;
            std::memcpy(context->args[3].p, &height, sizeof height);
            context->result[0].u = 1;
        });
    const CatalogGroup *bottles = nullptr;
    for (const CatalogGroup &group : placeSections[0].groups) {
        bottles = std::string(group.name) == "Messages in Bottles" ? &group : bottles;
    }
    CHECK(bottles != nullptr);
    const auto openList = [&](const char *label) {
        CHECK(test::choose("Places and collectibles"));
        CHECK(test::choose("Collecting"));
        CHECK(test::choose(label));
    };
    const auto goBack = [] {
        test::frames(400);
        for (int32_t i = 0; i < 3; i++) {
            test::press(buttons::circle);
        }
    };
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    openList("Messages in Bottles (6)");
    CHECK(test::choose(bottles->entries[1].name));
    goBack();
    CHECK(test::choose("Go through a list"));
    CHECK(test::choose("Mark this place"));
    test::press(buttons::circle);
    openList("Messages in Bottles (1 of 6)");
    CHECK(test::choose(bottles->entries[0].name));
    goBack();
    CHECK(test::choose("Go through a list"));
    CHECK(test::choose("Next place"));
    test::frames(100);
    CHECK((Move::argument<Vec3>(2) - spotOf(bottles->entries[2])).horizontalLength() < 5.0F);
    test::press(test::openCombo);
    CHECK(std::string(test::game.saved).find("teleport_done=") != std::string::npos);
}

TEST(aListCollectsItself) {
    static Vec3 player;
    static int32_t arrivals;
    for (const bool isStopped : {false, true}) {
        startWith("teleport_pick_up_button=1\n");
        test::putRest(needs<Player::teleportNeeds>);
        player = {};
        arrivals = 0;
        test::put(
            natives::entityMove, +[](NativeContext *context) {
                Vec3 to;
                std::memcpy(&to, &context->args[2], sizeof to);
                arrivals += (to - player).horizontalLength() > 20.0F ? 1 : 0;
                player = to;
            });
        test::put(
            natives::entityPosition, +[](NativeContext *context) { std::memcpy(context->result, &player, sizeof player); });
        test::put(
            natives::surfaceHeight, +[](NativeContext *context) {
                constexpr float height = 4.0F;
                std::memcpy(context->args[3].p, &height, sizeof height);
                context->result[0].u = 1;
            });
        test::openMenu();
        CHECK(test::choose("Collectibles"));
        CHECK(test::choose("Places and collectibles"));
        CHECK(test::choose("Collecting"));
        const CatalogGroup *flamingos = nullptr;
        for (const CatalogGroup &group : placeSections[0].groups) {
            flamingos = std::string(group.name) == "Cocaine Flamingos" ? &group : flamingos;
        }
        CHECK(flamingos != nullptr);
        CHECK(test::choose((std::string(flamingos->name) + " (" + std::to_string(flamingos->entries.size()) + ")").c_str()));
        CHECK(test::choose(("All of them (" + std::to_string(flamingos->entries.size()) + ")").c_str()));
        CHECK(test::choose(flamingos->entries[0].name));
        test::frames(300);
        CHECK(!Player::isTeleporting());
        for (int32_t i = 0; i < 4; i++) {
            test::press(buttons::circle);
        }
        CHECK(test::choose("Go through a list"));
        CHECK(test::choose("Collect by itself"));
        CHECK(test::choose("Start or stop"));
        test::frames(100);
        const int32_t before = arrivals;
        CHECK_EQUAL(test::frame() & buttons::triangle, 0U); /* waits for the menu */
        test::press(test::openCombo);
        int32_t presses = 0;
        bool wasPressed = false;
        for (int32_t i = 0; i < 3000; i++) {
            const bool isPressed = (test::frame() & buttons::triangle) != 0;
            presses += isPressed && !wasPressed ? 1 : 0;
            wasPressed = isPressed;
            if (isStopped && presses == 1 && !isPressed) {
                test::press(buttons::cross);
                break;
            }
        }
        if (isStopped) {
            CHECK(test::game.help.find("Stopped.") != std::string::npos);
            test::frames(500);
            CHECK_EQUAL(arrivals - before, 1);
            continue;
        }
        CHECK_EQUAL(arrivals - before, 3);
        CHECK_EQUAL(presses, 9);
        CHECK(test::game.help.find("Went to 3, could not reach 0") != std::string::npos);
        const Vec3 last = spotOf(flamingos->entries[3]);
        CHECK((player - last).horizontalLength() < 1.6F);
    }
}

namespace {

const PlaceSection *sectionNamed(const std::string &name) {
    for (const PlaceSection &section : placeSections) {
        if (section.name == name) {
            return &section;
        }
    }
    return nullptr;
}

const CatalogGroup *listWith(uint64_t id) {
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            for (const CatalogEntry &entry : group.entries) {
                if (entry.id == id) {
                    return &group;
                }
            }
        }
    }
    return nullptr;
}

} // namespace

/* Crates lie around, but an easter egg is something to see. A tour goes through both. */
TEST(cratesAreCollectedAndEasterEggsAreNot) {
    for (const char *const name : {"Crates and Containers", "Easter Eggs"}) {
        const PlaceSection *const section = sectionNamed(name);
        CHECK(section != nullptr && section->groups.size() == (std::string(name) == "Easter Eggs" ? 24 : 12));
        if (section == nullptr) {
            continue;
        }
        const bool isCollected = std::string(name) == "Crates and Containers";
        for (const CatalogGroup &group : section->groups) {
            startWith("");
            test::putRest(needs<Player::teleportNeeds>);
            goToPlace(group.entries[0].id);
            test::frames(1500);
            CHECK(!Player::isTeleporting());
            test::openMenu();
            CHECK(test::choose("Collectibles"));
            CHECK(test::choose("Go through a list"));
            CHECK(test::shows(group.name));
            CHECK(test::choose("Collect by itself"));
            CHECK(test::choose("Start or stop"));
            CHECK_EQUAL(test::game.help.find("Close the menu to start") != std::string::npos, isCollected);
            CHECK_EQUAL(test::game.help.find("nothing to pick up in this list") != std::string::npos, !isCollected);
        }
    }
}

/* What the game marks as found is looked for in the first five sections. */
TEST(theSectionsWithFindsAreTheFirstOnes) {
    constexpr const char *names[] = {"Collecting", "Collectible Cards", "Easter Eggs", "Loot and Weapons", "Crates and Containers"};
    for (int32_t i = 0; i < 5; i++) {
        CHECK_EQUAL(std::string(placeSections[i].name), std::string(names[i]));
    }
}

/* Told in steps, so they stay in the order of the guides. */
TEST(easterEggStepsAreInOrder) {
    const PlaceSection *const eggs = sectionNamed("Easter Eggs");
    CHECK(eggs != nullptr);
    int32_t stories = 0;
    for (const CatalogGroup &group : eggs != nullptr ? eggs->groups : List<const CatalogGroup>{}) {
        if (!std::string(group.name).ends_with(", in Order")) {
            continue;
        }
        stories++;
        int32_t last = 0; /* the portal starts at 0, the others at 1 */
        for (const CatalogEntry &entry : group.entries) {
            const std::string name = entry.name;
            const size_t digit = name.find_first_of("0123456789");
            CHECK(digit != std::string::npos);
            const int32_t step = digit != std::string::npos ? std::stoi(name.substr(digit)) : -1;
            CHECK(step >= last && step <= last + 1);
            last = step;
        }
    }
    CHECK_EQUAL(stories, 11);
}

/* Two pins of one thing are one place, and what only looks alike stays apart. */
TEST(doublePlacesAreOne) {
    constexpr struct {
        uint64_t stays;
        uint64_t isGone;
        const char *list;
    } pairs[] = {{616, 4055, "Fast Food"},     {461, 4451, "Street Food"}, {720, 5426, "Cafes and Takeout"}, {751, 4433, "Bars"},
                 {5061, 10206, "Safes"},       {10233, 10207, "Safes"},    {5073, 10257, "Safes"},           {5082, 10258, "Safes"},
                 {1599, 2334, "ED Comics Universe"}};
    for (const auto &pair : pairs) {
        const CatalogGroup *const list = listWith(pair.stays);
        CHECK(list != nullptr && std::string(list->name) == pair.list);
        CHECK(listWith(pair.isGone) == nullptr);
    }
    /* A bar and its rooftop, a shop and its deli, two tents, two Taco Bombs, and safes above each other. */
    for (const uint64_t id : {96, 100, 214, 215, 726, 235, 391, 667, 406, 739, 701, 705, 10256, 5073, 10259, 5082}) {
        CHECK(listWith(id) != nullptr);
    }
}

TEST(cardsAreNamedWithoutTheirSet) {
    const PlaceSection *const cards = sectionNamed("Collectible Cards");
    CHECK(cards != nullptr && cards->groups.size() == 18);
    for (const CatalogGroup &group : cards != nullptr ? cards->groups : List<const CatalogGroup>{}) {
        CHECK(std::string(group.name) != "More Cards");
        for (const CatalogEntry &entry : group.entries) {
            CHECK(std::string(entry.name).find(": ") == std::string::npos);
            CHECK(!std::string(entry.name).starts_with("Collectible Card"));
        }
    }
}

namespace {

/* A camera that the right stick turns. */
struct Camera {
    Vec3 position;
    float heading = 2.5F;
    float tilt = -0.4F;
    float speed = 0.05F; /* radians per frame with the stick all the way */
    float up = 1.0F;     /* -1 when it is inverted */
    alignas(16) Vec3 forward;

    void follow() {
        const auto part = [](int8_t way) { return std::abs(way) < 20 ? 0.0F : static_cast<float>(way) / 127.0F; };
        heading -= part(test::game.seenStick.x) * speed;
        tilt = std::fmin(1.4F, std::fmax(-1.4F, tilt - (part(test::game.seenStick.y) * speed * up)));
        forward = {.x = -std::sin(heading) * std::cos(tilt), .y = std::cos(heading) * std::cos(tilt), .z = std::sin(tilt)};
    }

    [[nodiscard]] float off(const Vec3 &place) const {
        const Vec3 way = (place - position).normalized();
        return std::acos(std::fmin(1.0F, way.dot(forward)));
    }
};
Camera camera;
Vec3 walker;

/* A phone that opens the app while `button` is held for long, and scans what is in the middle while R1 is. */
struct Phone {
    static constexpr float each = 1.0F / 30.0F;
    static constexpr uint32_t button = buttons::padUp;
    bool isUp = false;
    float opening = 0.0F;
    float scanning = 0.0F;
    int32_t scans = 0;
    int32_t openings = 0;

    void follow(uint32_t seen, bool isAimed) {
        const float before = opening;
        opening = (seen & button) != 0 ? opening + each : 0.0F;
        if (before < 0.5F && opening >= 0.5F) {
            isUp = !isUp;
            openings++;
        }
        isUp = isUp && (seen & buttons::circle) == 0;
        const float scannedBefore = scanning;
        scanning = isUp && isAimed && (seen & buttons::r1) != 0 ? scanning + each : 0.0F;
        scans += scannedBefore < 1.5F && scanning >= 1.5F ? 1 : 0;
    }
};
Phone phone;

Vec3 middleOfScan(int32_t i) {
    return {.x = scanLists[1][i].x, .y = scanLists[1][i].y, .z = 5.2F};
}

void startScanning(const char *settings, bool isInverted) {
    startWith(settings);
    test::putRest(needs<Player::teleportNeeds>);
    phone = {};
    camera = {};
    camera.up = isInverted ? -1.0F : 1.0F;
    camera.speed = isInverted ? 0.03F : 0.09F;
    camera.follow();
    walker = {};
    test::put(addresses::cameraForward, &camera.forward);
    test::put(
        natives::cameraPosition, +[](NativeContext *context) {
            camera.position = walker + Vec3{.x = phone.isUp ? 0.0F : 3.0F, .z = 0.7F};
            std::memcpy(context->result, &camera.position, sizeof camera.position);
        });
    test::put(
        natives::entityMove, +[](NativeContext *context) {
            std::memcpy(&walker, &context->args[2], sizeof walker);
        });
    test::put(
        natives::entityPosition, +[](NativeContext *context) { std::memcpy(context->result, &walker, sizeof walker); });
    test::put(
        natives::surfaceHeight, +[](NativeContext *context) {
            constexpr float height = 4.0F;
            std::memcpy(context->args[3].p, &height, sizeof height);
            context->result[0].u = 1;
        });
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Phone scans (WAiNK)"));
    CHECK(test::choose("Scan with my phone"));
    test::press(test::openCombo);
}

/* Returns in how many frames the game saw R1. The player holds `held`, and the menu may flip buttons. */
int32_t runScan(int32_t frames, uint32_t held = 0) {
    int32_t count = 0;
    for (int32_t i = 0; i < frames; i++) {
        test::game.clock += 33'333;
        const uint32_t seen = held ^ test::frame(held);
        count += (seen & buttons::r1) != 0 ? 1 : 0;
        camera.follow();
        bool isAimed = false;
        for (int32_t target = 0; target < 3; target++) {
            isAimed = isAimed || ((walker - middleOfScan(target)).horizontalLength() < 25.0F && camera.off(middleOfScan(target)) < 0.12F);
        }
        phone.follow(seen, isAimed);
    }
    return count;
}

} // namespace

TEST(tellsAboutANewVersion) {
    const auto shown = [](int32_t newestOne, const char *text) {
        startWith("");
        test::game.newestVersion = newestOne;
        test::openMenu();
        return test::choose("About") && test::select("Newest version") && test::shows(text);
    };
    const int32_t own = versionNumber(version::menu);
    CHECK(own > 0);
    CHECK(shown(newest::notKnownYet, "Looking..."));
    CHECK(shown(newest::notReached, "GitHub did not answer"));
    CHECK(shown(newest::notAsked, version::updateUrl[0] == '\0' ? "Not in this build" : "Not looked for"));
    const bool canGetRelease = !isReleaseBuild(version::build) && version::releaseUrl[0] != '\0';
    CHECK(shown(own, (std::string(version::menu) + (canGetRelease ? ", see above" : ", you have it")).c_str()));
    CHECK(shown(999'000'001, version::releaseUrl[0] == '\0' ? "999.0.1, get it on GitHub" : "999.0.1, see above"));
    CHECK(shown(1, "0.0.1, yours is newer"));
    CHECK(test::select("Author") && test::shows("xEsurient"));
    CHECK(test::choose("Look for a new version"));
    test::press(test::openCombo);
    CHECK(test::game.saved.find("update_check=0\n") != std::string::npos); /* as the loader reads it */
}

TEST(newerVersionIsToldOnceInTheHelpBox) {
    const auto isTold = [] { return test::game.help.find("is out.") != std::string::npos; };
    const int32_t own = versionNumber(version::menu);
    for (const int32_t none : {newest::notKnownYet, newest::notReached, newest::notAsked, own, 1}) {
        startWith("");
        test::game.newestVersion = none;
        test::frames(5);
        CHECK(!isTold());
    }

    /* The answer comes later, while the game cannot show a text. */
    startWith("");
    test::frames(5);
    const int32_t before = test::game.helpCalls;
    CHECK(before > 0); /* which buttons open the menu */
    test::game.newestVersion = 999'000'001;
    test::game.helpEnabled = 0;
    test::frames(5);
    CHECK_EQUAL(test::game.helpCalls, before);
    test::game.helpEnabled = 1;
    test::frame();
    CHECK(isTold());
    CHECK(test::game.help.find("999.0.1 is out.~n~You have " + std::string(version::menu) + ".") != std::string::npos);
    for (int32_t i = 0; i < 100; i++) {
        test::game.clock += 1'000'000; /* so the help box would take the same text again */
        test::frame();
    }
    CHECK_EQUAL(test::game.helpCalls, before + 1);

    /* Known from the start: the buttons that open the menu are told too. */
    startWith("");
    test::game.newestVersion = 999'000'001;
    test::frames(5);
    CHECK_EQUAL(test::game.helpCalls, 2);
}

TEST(installsANewerVersionOnlyWhenAskedTwice) {
    const InstallBox &box = test::game.host.shared->install;
    InstallBox::Answer &answer = test::game.host.shared->install.answer;
    const auto openAbout = [](int32_t newestOne) {
        startWith("");
        test::game.newestVersion = newestOne;
        test::openMenu();
        CHECK(test::choose("About"));
        return test::select("Install version 999.0.1 now");
    };
    for (const int32_t none : {newest::notKnownYet, newest::notReached, newest::notAsked, versionNumber(version::menu), 1}) {
        CHECK(!openAbout(none));
        CHECK(!test::select("Install the newest version"));
    }
    if (version::releaseUrl[0] == '\0') {
        CHECK(!openAbout(999'000'001));
        return;
    }
    /* A test build can become the release with its version, but nothing asks for that by itself. */
    openAbout(versionNumber(version::menu));
    const std::string released = std::string("Install the released ") + version::menu;
    CHECK_EQUAL(test::select(released.c_str()), !isReleaseBuild(version::build));
    CHECK(test::game.help.find("is out") == std::string::npos);
    if (!isReleaseBuild(version::build)) {
        CHECK(std::string(selectedItem()->explanation()).starts_with("You have a test build of it."));
        test::press(buttons::cross);
        test::press(buttons::cross);
        CHECK_EQUAL(box.wanted.number, 1U);
        CHECK_EQUAL(box.wanted.version, versionNumber(version::menu));
    }

    CHECK(openAbout(999'000'001));
    test::press(buttons::cross);
    CHECK_EQUAL(box.wanted.number, 0U);
    test::frame();
    CHECK(test::shows("Press again to install 999.0.1"));
    CHECK(test::game.help.find("Press again") == std::string::npos); /* the game would show it for too long */
    test::frames(200); /* too late for the second press */
    CHECK(test::shows("Install version 999.0.1 now"));
    CHECK(!test::shows("Press again to install 999.0.1"));
    test::press(buttons::cross);
    CHECK_EQUAL(box.wanted.number, 0U);
    test::press(buttons::cross);
    CHECK_EQUAL(box.wanted.number, 1U);
    CHECK_EQUAL(box.wanted.version, 999'000'001);
    CHECK_EQUAL(box.wanted.isKept, 0U);
    test::frame();
    CHECK(test::shows("Install version 999.0.1 now"));
    CHECK(test::game.help.find("Downloading") != std::string::npos);
    CHECK(test::shows("Starting the download..."));

    /* Not twice at the same time. */
    answer = {.number = 1, .stage = InstallStage::Downloading, .percent = 45};
    test::press(buttons::cross);
    test::press(buttons::cross);
    CHECK_EQUAL(box.wanted.number, 1U);
    CHECK(test::shows("Downloading, 45 %"));
    CHECK(test::game.help.find("on its way") != std::string::npos);

    /* Everything that can go wrong is told, and it can be tried again. */
    for (auto i = static_cast<int32_t>(InstallStage::NoAnswer); i <= static_cast<int32_t>(InstallStage::NotStarted); i++) {
        CHECK(openAbout(999'000'001));
        test::press(buttons::cross);
        test::press(buttons::cross);
        CHECK_EQUAL(box.wanted.number, 1U);
        test::frame();
        test::game.help.clear();
        answer = {.number = 1, .stage = static_cast<InstallStage>(i)};
        test::frames(2);
        CHECK(!test::shows("999.0.1, see above"));
        CHECK(!test::game.help.empty());
        test::press(buttons::cross);
        test::press(buttons::cross);
        CHECK_EQUAL(box.wanted.number, 2U);
    }

    /* A file of its own only for who had turned that on. */
    startWith("update_keep_file=1\n");
    test::game.newestVersion = 999'000'001;
    test::openMenu();
    CHECK(test::choose("About"));
    CHECK(test::select("Install version 999.0.1 now"));
    test::press(buttons::cross);
    test::press(buttons::cross);
    CHECK_EQUAL(box.wanted.number, 1U);
    CHECK_EQUAL(box.wanted.isKept, 1U);

    /* The loader was closed. */
    CHECK(openAbout(999'000'001));
    test::press(buttons::cross);
    test::press(buttons::cross);
    test::game.clock += 11'000'000;
    test::frames(2);
    CHECK(test::shows("The loader does not answer"));
}

TEST(updatesTheStoredCopyOnlyWhenAskedTwice) {
    StoreBox &box = test::game.host.shared->store;
    const auto answer = [&box](const char *row, const char *text, const char *places, bool canUpdate = false) {
        TextWriter(box.texts.row).append(row);
        TextWriter(box.texts.text).append(text);
        TextWriter(box.texts.places).append(places);
        TextWriter(box.texts.followers).append(std::string(row) == "None found" ? "" : "/data/menu.elf"); /* the loader names it for all but a new one */
        box.texts.canUpdate = canUpdate ? 1 : 0;
        box.answer = {.number = box.wanted.number, .stage = StoreBox::Stage::Known};
        test::frame();
    };
    const auto explained = [] { return std::string(selectedItem()->explanation()); };
    startWith("");
    test::openMenu();
    CHECK_EQUAL(box.wanted.number, 0U); /* only for who looks at the page */
    CHECK(test::choose("About"));
    CHECK_EQUAL(box.wanted.number, 1U);
    CHECK(box.wanted.what == StoreBox::What::Look);
    CHECK(test::select("Stored copy"));
    CHECK(test::shows("Looking..."));
    CHECK(test::choose("Stored copy"));
    CHECK(test::game.help.find("Still looking") != std::string::npos);
    CHECK_EQUAL(box.wanted.number, 1U);

    /* Nothing to update: it says why. */
    answer("Payload Manager, by hand", "Payload Manager: added by hand.", "");
    CHECK(test::select("Stored copy"));
    CHECK(test::shows("Payload Manager, by hand"));
    CHECK_EQUAL(explained(), "The copy of the menu that starts next time. Payload Manager: added by hand.");
    CHECK(test::choose("Stored copy"));
    CHECK_EQUAL(test::game.help, "Payload Manager: added by hand.");
    test::press(buttons::cross);
    CHECK_EQUAL(box.wanted.number, 1U);

    /* The first press names what it changes, and only the second one soon after it counts. */
    answer("1.51.5, menu.elf", "/data/menu.elf: 1.51.5.", "/data/menu.elf", true);
    CHECK_EQUAL(explained(), "The copy of the menu that starts next time. /data/menu.elf: 1.51.5. Press to update it.");
    test::press(buttons::cross);
    test::frame();
    CHECK(test::shows("Press again"));
    CHECK_EQUAL(explained(), "Puts " + std::string(version::menu) + " here: /data/menu.elf.");
    test::frames(200);
    CHECK(test::shows("Stored copy"));
    CHECK(!test::shows("Press again"));
    test::press(buttons::cross);
    CHECK_EQUAL(box.wanted.number, 1U);
    test::press(buttons::cross);
    CHECK_EQUAL(box.wanted.number, 2U);
    CHECK(box.wanted.what == StoreBox::What::Update);
    CHECK_EQUAL(box.wanted.keepsFile, 0U);
    box.answer = {.number = 2, .stage = StoreBox::Stage::Updating};
    test::frame();
    CHECK(test::shows("Updating, keep playing"));
    test::press(buttons::cross);
    test::press(buttons::cross);
    CHECK_EQUAL(box.wanted.number, 2U);
    answer("999.0.0, menu.elf", "/data/menu.elf: done.", "");
    test::frame();
    CHECK_EQUAL(test::game.help, "/data/menu.elf: done.");

    /* Nothing there yet: the same two presses make the first one. */
    answer("None found", "There is no copy on this console. Press to save one for an autoloader: /data/leonidapro/LeonidaPro.elf.", "/data/leonidapro/LeonidaPro.elf");
    CHECK_EQUAL(explained(), "There is no copy on this console. Press to save one for an autoloader: /data/leonidapro/LeonidaPro.elf.");
    test::press(buttons::cross);
    CHECK_EQUAL(box.wanted.number, 2U);
    test::press(buttons::cross);
    CHECK_EQUAL(box.wanted.number, 3U);
    CHECK(box.wanted.what == StoreBox::What::Update);

    /* No loader. */
    test::game.clock += 11'000'000;
    test::frames(2);
    CHECK(test::shows("The loader does not answer"));
}

TEST(installingSaysWhatElseItReplaces) {
    if (version::releaseUrl[0] == '\0') {
        return;
    }
    StoreBox &box = test::game.host.shared->store;
    startWith("");
    test::game.newestVersion = 999'000'001;
    test::openMenu();
    CHECK(test::choose("About"));
    CHECK(test::select("Install version 999.0.1 now"));
    const auto explained = [] { return std::string(selectedItem()->explanation()); };
    test::frame();
    CHECK(explained().find("Still looking") != std::string::npos);
    box.answer = {.number = 1, .stage = StoreBox::Stage::Known};
    test::frame();
    CHECK(explained().find("lasts until you close the game") != std::string::npos);
    TextWriter(box.texts.followers).append("Payload Manager, /data/menu.elf");
    test::frame();
    CHECK(explained().ends_with("replaces the copy that starts next time: Payload Manager, /data/menu.elf"));
    box.answer.stage = StoreBox::Stage::Updating;
    test::press(buttons::cross);
    test::press(buttons::cross);
    CHECK_EQUAL(test::game.host.shared->install.wanted.number, 0U);
}

/* What the player turned on is off, saved, and leads nowhere into the menu. */
TEST(everythingIsOffWhenAnotherVersionTakesOver) {
    startWith("god_mode=1\nfield_of_view=150\n");
    LeaveBox &box = test::game.host.shared->leave;
    box.isAsked = 1;
    test::frames(200);
    CHECK(box.stage == LeaveBox::Stage::Gone);
    CHECK_EQUAL(box.pointersLeft, 0U);
    CHECK(test::game.saved.empty() || test::game.saved.find("field_of_view=150") != std::string::npos);
}

/* At 60 frames a second, where the paced count stays the same for two frames. */
TEST(whatToScanIsToldSomeSecondsAfterTheArrival) {
    startWith("teleport_scan_kind=1\n");
    test::putRest(needs<Player::teleportNeeds>);
    Move::use();
    test::put(
        natives::surfaceHeight, +[](NativeContext *context) {
            constexpr float height = 4.0F;
            std::memcpy(context->args[3].p, &height, sizeof height);
            context->result[0].u = 1;
        });
    const auto framesUntil = [](auto isDone) {
        int32_t count = 0;
        while (!isDone() && count < 2000) {
            test::game.clock += 16'667;
            test::frame();
            count++;
        }
        return count;
    };
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Phone scans (WAiNK)"));
    for (int32_t i = 0; i < 4; i++) { /* starting at even and odd counts */
        const ScanTarget &target = scanLists[1][i];
        CHECK(test::choose("Next one"));
        framesUntil([] { return !Player::isTeleporting(); });
        test::game.help.clear();
        const int32_t frames = framesUntil([&target] { return test::game.help.find(target.what) != std::string::npos; });
        CHECK(frames > 230 && frames < 250);
        test::game.clock += 16'667;
        test::frame();
    }
}

/* Some things are behind a door that the player has to open. The menu goes to the door, and tells the rest. */
TEST(aThingBehindADoorIsReachedFromTheDoor) {
    startWith("");
    test::putRest(needs<Player::teleportNeeds>);
    Move::use();
    static Vec3 marked;
    marked = {};
    test::put(menu::natives::mapMarkAdd, +[](NativeContext *context) {
        std::memcpy(&marked, &context->args[1], sizeof marked);
        context->result[0].u = 77;
    });
    test::put(menu::natives::mapMarkMove, +[](NativeContext *context) {
        std::memcpy(&marked, &context->args[1], sizeof marked);
        context->result[0].u = 1;
    });
    constexpr struct {
        uint64_t id;
        Vec3 door;
        Vec3 thing;
        const char *text;
    } things[] = {
        {5120, {.x = -5646.2F, .y = -1604.5F, .z = 15.4F}, {.x = -5716.38F, .y = -1559.57F, .z = -16.64F}, "085355"},
        {3167, {.x = -4528.39F, .y = 2691.1F, .z = 4.32F}, {.x = -4556.3F, .y = 2717.7F, .z = -12.2F}, "yellow rope"},
    };
    for (const auto &thing : things) {
        goToPlace(thing.id);
        test::frames(3);
        const Vec3 there = Move::argument<Vec3>(2);
        CHECK(there.distance(thing.door + Vec3{.z = 1.0F}) < 0.1F);
        test::frames(1500); /* no floor loads here, so it goes on to the ground next to it */
        CHECK(!Player::isTeleporting());
        CHECK(marked.distance(thing.thing) < 0.1F);
        CHECK(test::game.help.find(thing.text) != std::string::npos);
    }
    test::game.help.clear();
    goToPlace(things[0].id);
    test::frames(3);
    goToPlace(things[0].id); /* while on the way: nothing new */
    test::frames(1500);
    CHECK(test::game.help.find("085355") != std::string::npos);
    test::game.help.clear();
    goToPlace(3168); /* another place has no such text */
    test::frames(1500);
    CHECK(test::game.help.find("085355") == std::string::npos);
}

TEST(thePhoneScansWithTheMenusHelp) {
    for (const bool isInverted : {false, true}) {
        startScanning("teleport_scan_kind=1\n", isInverted);
        CHECK_EQUAL(runScan(400), 0); /* waits for the player and their phone */
        CHECK_EQUAL(phone.openings, 0);
        CHECK(test::game.help.find("hold the phone button") != std::string::npos);
        runScan(20, Phone::button);
        CHECK(phone.isUp);
        runScan(10);
        runScan(2, buttons::r1);
        runScan(90);
        runScan(2, buttons::circle); /* the player wants something else */
        CHECK(test::game.help.find("Press R1 to go on") != std::string::npos);
        CHECK_EQUAL(runScan(300), 0);
        runScan(20, Phone::button);
        runScan(10);
        runScan(2, buttons::r1);
        for (int32_t i = 0; i < 700 && test::game.help.find("Next one in") == std::string::npos; i++) {
            runScan(1);
        }
        CHECK(phone.scans > 0);
        const int32_t before = phone.scans;
        runScan(400); /* the next one: the menu does not close the app, and waits for R1 */
        CHECK((walker - middleOfScan(1)).horizontalLength() < 20.0F);
        CHECK_EQUAL(phone.openings, 2); /* both by the player: it is still open */
        CHECK(phone.isUp);
        CHECK_EQUAL(phone.scans, before);
        runScan(2, buttons::r1);
        runScan(300);
        CHECK(phone.scans > before);
    }
}

/* The mark goes to the one that the player chose while the menu was scanning, not to the one before it. */
TEST(aScanGoesOnWithTheOneThatThePlayerChose) {
    startScanning("teleport_scan_kind=1\n", false);
    runScan(400); /* waits at the first one */
    test::openMenu();
    CHECK(test::choose("Next one"));
    test::press(test::openCombo);
    runScan(400);
    CHECK((walker - middleOfScan(1)).horizontalLength() < 20.0F);
    runScan(20, Phone::button);
    runScan(10);
    runScan(2, buttons::r1);
    for (int32_t i = 0; i < 700 && test::game.help.find("Next one in") == std::string::npos; i++) {
        runScan(1);
    }
    CHECK(test::game.help.find("Next one in") != std::string::npos);
    test::openMenu();
    test::press(test::openCombo); /* saves */
    const auto isMarked = [](const ScanTarget &target) {
        constexpr size_t letters = 6; /* for each number */
        const std::string key = "teleport_done=";
        const size_t start = test::game.saved.find(key);
        for (const PlaceSection &section : placeSections) {
            for (const CatalogGroup &group : section.groups) {
                for (const CatalogEntry &entry : group.entries) {
                    const Vec3 way = spotOf(entry) - Vec3{.x = target.x, .y = target.y};
                    if (start == std::string::npos || way.horizontalLength() > 0.1F) {
                        continue;
                    }
                    const std::string wanted = savedAs({1U << (entry.id % 32)}).substr(0, letters);
                    const size_t at = start + key.size() + (entry.id / 32 * letters);
                    return at < test::game.saved.size() && test::game.saved.compare(at, letters, wanted) == 0; /* no other mark */
                }
            }
        }
        return false;
    };
    CHECK(isMarked(scanLists[1][1]));
    CHECK(!isMarked(scanLists[1][0]));
}

TEST(theScanningStopsWithAnotherList) {
    startScanning("teleport_scan_kind=1\n", false);
    runScan(400);
    test::openMenu();
    CHECK(test::select("List"));
    test::press(buttons::padRight);
    test::press(test::openCombo);
    runScan(2);
    CHECK(test::game.help.find("another list") != std::string::npos);
}

TEST(thePhoneScansAWholeListByItself) {
    startScanning("teleport_scan_kind=1\nteleport_scan_wait=1\nteleport_phone_button=1\n", false);
    for (int32_t i = 0; i < 1900 && phone.scans < 7; i++) {
        runScan(1);
    }
    CHECK((walker - middleOfScan(2)).horizontalLength() < 20.0F);
    CHECK_EQUAL(phone.openings, 1);
    runScan(2, buttons::circle); /* closes the app too */
    CHECK(test::game.help.find("leave the buttons alone") != std::string::npos);
    const int32_t before = phone.scans;
    runScan(500);
    CHECK(phone.scans > before); /* goes on without R1 */
}

namespace {

/* Another save: the features stand still meanwhile. */
void loadSave() {
    test::game.loading = 1;
    test::frames(3);
    test::game.loading = 0;
    test::frames(40);
}

} // namespace

TEST(anotherSaveIsNotScanned) {
    startScanning("teleport_scan_kind=1\nteleport_scan_wait=1\nteleport_phone_button=1\n", false);
    for (int32_t i = 0; i < 1900 && phone.scans < 1; i++) {
        runScan(1);
    }
    CHECK(phone.scans > 0);
    loadSave();
    walker = {};
    const int32_t before = phone.openings;
    CHECK_EQUAL(runScan(1500), 0);
    CHECK_EQUAL(phone.openings, before);
    CHECK_EQUAL(walker.horizontalLength(), 0.0F);
}

TEST(anotherSaveIsNotCollected) {
    const CatalogGroup *const list = listWith(sectionNamed("Crates and Containers")->groups[0].entries[0].id);
    startWith("");
    test::putRest(needs<Player::teleportNeeds>);
    test::frame();
    goToPlace(list->entries[0].id);
    test::frames(1500);
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Go through a list"));
    CHECK(test::choose("Collect by itself"));
    CHECK(test::choose("Start or stop"));
    test::press(test::openCombo);
    test::frames(60); /* it is on its way */
    CHECK(Player::isTeleporting());
    loadSave();
    test::frames(1500); /* the base ends its own teleport */
    const int32_t before = Move::count;
    test::frames(1500);
    CHECK_EQUAL(Move::count, before);
    CHECK(test::game.help.find("Went to") == std::string::npos);
}

TEST(anotherSaveIsNotToldWhatToScan) {
    startWith("teleport_scan_kind=1\n");
    test::putRest(needs<Player::teleportNeeds>);
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Phone scans (WAiNK)"));
    CHECK(test::choose("Next one"));
    test::press(test::openCombo);
    for (int32_t i = 0; i < 1500 && Player::isTeleporting(); i++) {
        test::frame();
    }
    test::game.help.clear();
    loadSave();
    test::frames(600);
    CHECK(test::game.help.find("scan ") == std::string::npos);
}

TEST(anotherSaveHasNotVisitedThePlace) {
    for (const bool isLoaded : {false, true}) {
        startWith("");
        test::putRest(needs<Player::teleportNeeds>);
        const CatalogEntry &entry = placeSections[0].groups[0].entries[0];
        static Vec3 there;
        there = spotOf(entry);
        test::put(
            natives::entityPosition, +[](NativeContext *context) { std::memcpy(context->result, &there, sizeof there); });
        test::frame();
        goToPlace(entry.id);
        test::frames(1500);
        CHECK(!Player::isTeleporting());
        if (isLoaded) {
            loadSave();
        }
        for (int32_t i = 0; i < 600; i++) {
            test::game.clock += 16'667;
            test::frame();
        }
        test::openMenu();
        test::press(test::openCombo); /* saves */
        const std::string key = "teleport_visited=";
        const size_t at = test::game.saved.find(key);
        const size_t mark = test::game.saved.find_first_not_of('0', at + key.size());
        CHECK(at != std::string::npos && mark != std::string::npos);
        CHECK_EQUAL(test::game.saved[mark] == '\n', isLoaded);
    }
}

/* The game may use that number for a mark of its own now. */
TEST(anotherSaveHasNoMarkOfOurs) {
    static int32_t added;
    static int32_t moved;
    added = moved = 0;
    startWith("");
    test::putRest(needs<Player::teleportNeeds>);
    test::put(menu::natives::mapMarkAdd, +[](NativeContext *context) { context->result[0].u = 70 + ++added; });
    test::put(menu::natives::mapMarkMove, +[](NativeContext *context) {
        moved++;
        context->result[0].u = 1;
    });
    test::put(menu::natives::markRemove, +[](NativeContext * /*context*/) { CHECK(false); });
    test::frame();
    markSpot({.x = 1.0F});
    markSpot({.x = 2.0F});
    CHECK_EQUAL(added, 1);
    CHECK_EQUAL(moved, 1);
    loadSave();
    unmarkSpot();
    markSpot({.x = 3.0F});
    CHECK_EQUAL(added, 2);
    CHECK_EQUAL(moved, 1);
}

/* The game keeps a record of the first curiosity. */
TEST(aScanCountsWhenTheGameSaysSo) {
    for (const bool wasOpen : {false, true}) { /* before the menu came, so the button closes it at first */
        constexpr uint32_t bucketCount = 1;
        struct {
            uint32_t record;
            uint32_t unknown;
            void *state;
            void *next;
        } node = {};
        uint8_t state[0x30] = {};
        const void *bucket = &node;
        const void *buckets = &bucket;
        uint8_t manager[0x60] = {};
        const void *managerAt = manager;
        startScanning("teleport_scan_kind=1\nteleport_scan_wait=1\nteleport_phone_button=1\n", false);
        for (const PlaceSection &section : placeSections) {
            for (const CatalogGroup &group : section.groups) {
                for (const CatalogEntry &entry : group.entries) {
                    const Vec3 way = spotOf(entry) - Vec3{.x = scanLists[1][0].x, .y = scanLists[1][0].y};
                    for (const Find &find : allFinds) {
                        node.record = way.horizontalLength() < 0.1F && find.entry == entry.id ? find.record : node.record;
                    }
                }
            }
        }
        CHECK(node.record != 0);
        node.state = state;
        std::memcpy(manager + 0x48, &buckets, sizeof buckets);
        std::memcpy(manager + 0x50, &bucketCount, sizeof bucketCount);
        test::put(menu::addresses::discoverables, &managerAt);
        phone.isUp = wasOpen;
        for (int32_t i = 0; i < 1000 && phone.scans == 0; i++) {
            runScan(1);
        }
        CHECK(phone.scans > 0);
        CHECK_EQUAL(phone.openings, wasOpen ? 2 : 1);
        state[0x20] = 5;
        runScan(3);
        CHECK(test::game.help.find("Scanned.") != std::string::npos);
        test::put(menu::addresses::discoverables, static_cast<void **>(nullptr));
    }
}

/* The game's record of the first curiosity says that it is found, also when the player wants nothing skipped. */
TEST(aScanNeverGoesToWhatIsDone) {
    static struct {
        uint32_t record;
        uint32_t unknown;
        void *state;
        void *next;
    } node;
    static uint8_t state[0x30];
    static const void *bucket = &node;
    static const void *buckets = &bucket;
    static uint8_t manager[0x60];
    static const void *managerAt = manager;
    constexpr uint32_t bucketCount = 1;
    startWith("");
    node = {};
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            for (const CatalogEntry &entry : group.entries) {
                const Vec3 way = spotOf(entry) - Vec3{.x = scanLists[1][0].x, .y = scanLists[1][0].y};
                for (const Find &find : allFinds) {
                    node.record = way.horizontalLength() < 0.1F && find.entry == entry.id ? find.record : node.record;
                }
            }
        }
    }
    CHECK(node.record != 0);
    node.state = state;
    state[0x20] = 5;
    std::memcpy(manager + 0x48, &buckets, sizeof buckets);
    std::memcpy(manager + 0x50, &bucketCount, sizeof bucketCount);
    startScanning("teleport_scan_kind=1\nteleport_scan_wait=1\nteleport_phone_button=1\nteleport_skips=0\n", false);
    test::put(menu::addresses::discoverables, &managerAt);
    runScan(200);
    CHECK((walker - middleOfScan(1)).horizontalLength() < 20.0F);
    test::put(menu::addresses::discoverables, static_cast<void **>(nullptr));
}

TEST(artIsLookedAtAtItsOwnHeight) {
    startScanning("teleport_scan_kind=5\nteleport_scan_wait=1\nteleport_phone_button=1\n", false);
    const Vec3 art = {.x = scanLists[5][0].x, .y = scanLists[5][0].y, .z = 9.0F};
    for (int32_t i = 0; i < 400 && test::game.help.find("Opening WAiNK") == std::string::npos; i++) {
        runScan(1);
    }
    CHECK(test::game.help.find("Opening WAiNK") != std::string::npos);
    CHECK((walker - art).horizontalLength() < 12.1F);
    runScan(230);
    CHECK(camera.off({.x = art.x, .y = art.y, .z = scanLists[5][0].z > 4.6F ? scanLists[5][0].z : 4.6F}) < 0.15F);
}

TEST(aTriedSpotIsUsedAndFacesTheThing) {
    using Heading = test::Recorded<natives::entitySetHeading>;
    startWith("");
    test::putRest(needs<Player::teleportNeeds>);
    Move::use();
    Heading::use();
    test::put(
        natives::surfaceHeight, +[](NativeContext *context) {
            constexpr float height = 9.4F;
            std::memcpy(context->args[3].p, &height, sizeof height);
            context->result[0].u = 1;
        });
    test::openMenu();
    CHECK(test::choose("Teleport"));
    CHECK(test::choose("Places and collectibles"));
    CHECK(test::choose(placeSections[0].name));
    const std::string label = "Curiosities (" + std::to_string(placeSections[0].groups[1].entries.size()) + ")";
    CHECK(test::choose(label.c_str()));
    CHECK(test::choose("Halloween House"));
    test::frames(40);
    CHECK(Move::argument<Vec3>(2).distance({.x = -6658.11F, .y = 56.94F, .z = 10.47F}) < 0.01F);
    CHECK_EQUAL(Heading::count, 1);
}

TEST(aDescribedFloorIsKept) {
    int32_t roofs = 0;
    int32_t floors = 0;
    int32_t water = 0;
    int32_t beside = 0;
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            for (const CatalogEntry &entry : group.entries) {
                const PlaceFloor floor = floorOf(entry);
                CHECK(floor <= PlaceFloor::Beside);
                CHECK(floor == PlaceFloor::Street || spotOf(entry).z < -1000.0F);
                roofs += floor == PlaceFloor::Roof ? 1 : 0;
                water += floor == PlaceFloor::Water ? 1 : 0;
                beside += floor == PlaceFloor::Beside ? 1 : 0;
                floors += floor != PlaceFloor::Street && floor != PlaceFloor::Roof && floor < PlaceFloor::Water ? 1 : 0;
            }
        }
    }
    CHECK_EQUAL(roofs, 2); /* the other six have the height of the roof itself */
    CHECK_EQUAL(floors, 2); /* the third was a second pin of a card, whose other pin has its height */
    CHECK_EQUAL(water, 12);
    CHECK(beside > 200);
}

/* What is only roughly known gets a mark on the map, one in all. */
TEST(aRoughPlaceIsMarkedOnTheMap) {
    static int32_t added;
    static bool isThere;
    static Vec3 marked;
    added = 0;
    isThere = false;
    startWith("");
    test::putRest(needs<Player::teleportNeeds>);
    test::put(menu::natives::mapMarkAdd, +[](NativeContext *context) {
        added++;
        isThere = true;
        std::memcpy(&marked, &context->args[1], sizeof marked);
        context->result[0].u = 77;
    });
    test::put(menu::natives::mapMarkMove, +[](NativeContext *context) {
        if (isThere) {
            std::memcpy(&marked, &context->args[1], sizeof marked);
        }
        context->result[0].u = context->args[0].u == 77 && isThere ? 1 : 0;
    });
    test::put(menu::natives::markRemove, +[](NativeContext *context) {
        CHECK_EQUAL(*static_cast<const uint32_t *>(context->args[0].p), 77U);
        isThere = false;
    });
    const auto find = [](const char *name) -> uint64_t {
        for (const PlaceSection &section : placeSections) {
            for (const CatalogGroup &group : section.groups) {
                for (const CatalogEntry &entry : group.entries) {
                    if (std::string(entry.name) == name) {
                        return entry.id;
                    }
                }
            }
        }
        CHECK(false);
        return 0;
    };
    const auto visit = [&](const char *name) {
        goToPlace(find(name));
        CHECK(Player::isTeleporting());
        test::frames(1500);
        CHECK(!Player::isTeleporting());
    };
    visit("Police Cat");
    CHECK_EQUAL(added, 1);
    CHECK(__builtin_fabsf(marked.x + 5837.0F) < 2.0F);
    visit("Bud's Home");
    CHECK_EQUAL(added, 1); /* the same one, moved */
    CHECK(isThere);
    CHECK(__builtin_fabsf(marked.x + 6763.8F) < 0.1F);
    visit("Vice City Portal 02. Balsero (iF), Button D"); /* exactly known */
    CHECK(!isThere);
    visit("Police Cat");
    CHECK_EQUAL(added, 2);

    CHECK(isThere);
    test::openMenu();
    CHECK(test::choose("Turn everything off"));
    CHECK(!isThere);
    test::press(test::openCombo);

    /* The game crashes when a mark is made or moved while no script runs. */
    isThere = false;
    test::put(addresses::objectNumber, +[](uint32_t *number) { *number = 0; });
    visit("Bud's Home");
    visit("Vice City Portal 02. Balsero (iF), Button D");
    visit("Police Cat");
    CHECK_EQUAL(added, 2);
}

/* The bottom of the sea is not where a raft is. */
TEST(aPlaceAtSeaIsOnTheWater) {
    startWith("");
    test::putRest(needs<Player::teleportNeeds>);
    Move::use();
    test::put(
        natives::surfaceHeight, +[](NativeContext *context) {
            constexpr float bottom = -141.0F;
            std::memcpy(context->args[3].p, &bottom, sizeof bottom);
            context->result[0].u = 1;
        });
    const auto count = [](const CatalogGroup &group) { return std::string(group.name) + " (" + std::to_string(group.entries.size()) + ")"; };
    bool isFound = false;
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            const bool hasRaft = std::string(section.name) == "Easter Eggs" &&
                                 std::ranges::any_of(group.entries, [](const CatalogEntry &entry) { return std::string(entry.name) == "The Freedom Raft"; });
            if (!hasRaft) {
                continue;
            }
            CHECK(!isFound);
            isFound = true;
            test::openMenu();
            CHECK(test::choose("Teleport"));
            CHECK(test::choose("Places and collectibles"));
            CHECK(test::choose(section.name));
            CHECK(test::choose(count(group).c_str()));
            CHECK(test::choose("The Freedom Raft"));
            test::frames(40);
            CHECK(Move::argument<Vec3>(2).distance({.x = -10728.0F, .y = -6009.0F, .z = 1.0F}) < 0.01F);
            CHECK(!Player::isTeleporting());
        }
    }
    CHECK(isFound);
}

TEST(teleportsToTheWaypoint) {
    using IsSet = test::Recorded<menu::natives::waypointIsSet>;
    using Mark = test::Recorded<menu::natives::waypointPlace>;
    startWith("");
    test::putRest(needs<Player::teleportNeeds>);
    Move::use();
    IsSet::use();
    Mark::use();
    test::openMenu();
    CHECK(test::choose("Teleport"));
    CHECK(test::choose("To the waypoint"));
    test::frames(3);
    CHECK_EQUAL(IsSet::count, 1);
    CHECK_EQUAL(Mark::count, 0); /* not asked for when there is none */
    CHECK_EQUAL(Move::count, 0);

    IsSet::result = 1;
    test::frames(3);
    CHECK(test::choose("To the waypoint")); /* the game says 0, 0 */
    Mark::result = bitsOf(-1234.0F) | (0x7fc00000ULL << 32); /* not a number */
    CHECK(test::choose("To the waypoint"));
    test::frames(3);
    CHECK_EQUAL(Move::count, 0);

    Mark::result = bitsOf(-1234.0F) | (bitsOf(567.0F) << 32);
    CHECK(test::choose("To the waypoint"));
    test::frames(3);
    CHECK_EQUAL(Move::count, 1);
    const Vec3 sent = Move::argument<Vec3>(2);
    CHECK(std::fabs(sent.x + 1234.0F) < 0.1F && std::fabs(sent.y - 567.0F) < 0.1F);
    CHECK(sent.z > -100.0F && sent.z < 400.0F);
}

TEST(doorsOpenWithoutKnowingWhichThereAre) {
    using Door = test::Recorded<menu::natives::vehicleOpenDoor>;
    using LastVehicle = test::Recorded<natives::lastVehicle>;
    startWith("");
    using Cars = test::FakeEntities<1>;
    Cars::use(EntityKind::Vehicle);
    Cars::set(0, 0x100, 1);
    LastVehicle::use();
    LastVehicle::result = Cars::firstHandle;
    Door::use();
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Doors, lights and windows"));
    CHECK(test::choose("Open all doors"));
    test::frames(2);
    CHECK_EQUAL(Door::count, 6);
    CHECK_EQUAL(Door::args[2].i, 5);
    CHECK_EQUAL(Door::args[0].u, Cars::firstHandle);
}

TEST(placesAreFoundFromTheTop) {
    test::start("");
    const auto finds = [](const char *text, const char *label) {
        for (const Item &item : search(teleportPage, text).items) {
            if (std::string(item.label()) == label) {
                return true;
            }
        }
        return false;
    };
    CHECK(finds("watson safehouse", "Watson Bay Safehouse"));
    CHECK(finds("ship crate vice", "Nothing found"));
    CHECK(finds("crate vice city 163", "Yellow loot crate: Vice City #163"));
    CHECK(finds("jump thundergolf", "Stunt Jump Thundergolf"));
    CHECK(finds("fountain youth", "Hatch of the Fountain of Youth, Capri"));
    CHECK(finds("raceway refreshments", "Gellhorn International Raceway Refreshments"));
}

/* All lists fill the same rows, so a place that was found went to the one in the same row of the last list. */
TEST(aFoundPlaceIsTheOneThatIsUsed) {
    constexpr const char *names[] = {"Presidential Bunker: Door (010317)", "Bunker, Hamlet: Building above it",
                                     "Vice Beach Hospital: Lobby", "Taco Fuel", "Yellow loot crate: Vice City #163"};
    for (const char *name : names) {
        uint32_t wanted = 0;
        for (const PlaceSection &section : placeSections) {
            for (const CatalogGroup &group : section.groups) {
                for (const CatalogEntry &entry : group.entries) {
                    wanted = std::string(entry.name) == name ? static_cast<uint32_t>(entry.id) + 1 : wanted;
                }
            }
        }
        CHECK(wanted != 0);
        startWith("");
        test::putRest(needs<Player::teleportNeeds>);
        fake::Keyboard::use();
        test::openMenu();
        test::press(buttons::r3);
        fake::Keyboard::confirm(name);
        CHECK(test::choose(name));
        test::press(test::openCombo);
        test::frames(400);
        CHECK(std::string(test::game.saved).find("teleport_last_id=" + savedAs({wanted})) != std::string::npos);
    }
}

TEST(modelsHaveTheirOwnHash) {
    std::set<uint64_t> models;
    int32_t total = 0;
    CHECK(modelGroups.size() <= Catalog::mostGroups);
    for (const CatalogGroup &group : modelGroups) {
        CHECK(group.entries.size() > 0 && group.entries.size() <= Catalog::mostEntries);
        for (const CatalogEntry &entry : group.entries) {
            CHECK(entry.id > UINT32_MAX);
            models.insert(entry.id);
            total++;
        }
    }
    CHECK_EQUAL(total, 1664);
    CHECK(models.size() > 1600);
}

TEST(settingsKeysAreUnique) {
    std::set<std::string> keys;
    for (const Feature *feature : menuDefinition.features) {
        for (const Setting &setting : feature->settings) {
            CHECK(keys.insert(setting.key()).second);
        }
    }
}

/* A message in a bottle: its record is not known, so the place where the player is gets the mark. */
TEST(aFindWithoutALinkMarksWhereThePlayerIs) {
    struct {
        uint32_t record;
        uint32_t unknown;
        void *state;
        void *next;
    } node = {.record = 0x12345678, .unknown = 0, .state = nullptr, .next = nullptr};
    constexpr uint32_t bucketCount = 1;
    uint8_t state[0x30] = {};
    const void *bucket = &node;
    const void *buckets = &bucket;
    uint8_t manager[0x60] = {};
    const void *managerAt = manager;
    node.state = state;
    std::memcpy(manager + 0x48, &buckets, sizeof buckets);
    std::memcpy(manager + 0x50, &bucketCount, sizeof bucketCount);
    startWith("");
    test::putRest(needs<Player::teleportNeeds>);
    test::put(menu::addresses::discoverables, &managerAt);
    const CatalogGroup *bottles = nullptr;
    for (const CatalogGroup &group : placeSections[0].groups) {
        bottles = std::string(group.name) == "Messages in Bottles" ? &group : bottles;
    }
    CHECK(bottles != nullptr && !hasFind(bottles->entries[1]));
    walker = {};
    test::put(
        natives::entityMove, +[](NativeContext *context) { std::memcpy(&walker, &context->args[2], sizeof walker); });
    test::put(
        natives::entityPosition, +[](NativeContext *context) { std::memcpy(context->result, &walker, sizeof walker); });
    test::put(
        natives::surfaceHeight, +[](NativeContext *context) {
            constexpr float height = 4.0F;
            std::memcpy(context->args[3].p, &height, sizeof height);
            context->result[0].u = 1;
        });
    const auto openList = [&](const std::string &counts) {
        CHECK(test::choose("Places and collectibles"));
        CHECK(test::choose("Collecting"));
        CHECK(test::choose(("Messages in Bottles (" + counts + ")").c_str()));
    };
    const auto goBack = [] {
        for (int32_t i = 0; i < 3; i++) {
            test::press(buttons::circle);
        }
    };
    const std::string all = std::to_string(bottles->entries.size());
    test::openMenu();
    CHECK(test::choose("Teleport"));
    openList(all);
    CHECK(test::choose(bottles->entries[1].name));
    for (int32_t i = 0; i < 600; i++) {
        test::game.clock += 33'333;
        test::frame();
    }
    goBack();
    openList(all); /* visited is not found */
    goBack();
    test::press(test::openCombo);
    CHECK(test::game.saved.find("teleport_visited=") != std::string::npos);
    walker = spotOf(bottles->entries[1]) + Vec3{.x = 2.0F};
    state[0x20] = 5;
    test::frames(5);
    test::openMenu();
    openList("1 of " + all);
}

/* Loot stash 5508 had the record of a card up to 1.33.3. 5509 never had one, so its mark is the player's own. */
TEST(wrongMarksGoAwayOnce) {
    const auto savedWith = [](const char *version) {
        constexpr size_t digits = 6; /* for each number, 6 bits in each */
        const std::string marks = std::string(5508 / 32 * digits, '0') + "00000M"; /* 5508 and 5509 */
        const std::string text = std::string("teleport_mark_version=") + version + "\nteleport_done=" + marks + "\n";
        test::start(text.c_str());
        test::openMenu();
        test::press(test::openCombo);
        const std::string key = "teleport_done=";
        const size_t at = test::game.saved.find(key);
        return at == std::string::npos ? "" : test::game.saved.substr(at + key.size() + marks.size() - digits, digits);
    };
    CHECK_EQUAL(savedWith("000001"), "00000w");
    CHECK_EQUAL(savedWith("000002"), ""); /* only once: nothing changes, so nothing is saved */
}
