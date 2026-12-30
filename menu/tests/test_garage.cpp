#include "check.hpp"
#include "fake_car.hpp"
#include "fake_entities.hpp"
#include "fake_keyboard.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"

#include "vehicle/handling.hpp"
#include "vehicle/looks.hpp"

#include "core/store.hpp"
#include "ol/ol.hpp"

#include <cstring>
#include <set>
#include <string>
#include <vector>

/* Vehicles that the player keeps with their parts. */

using namespace ol;

namespace {

using ModelRequest = test::Recorded<natives::modelRequest>;
using ModelLoaded = test::Recorded<natives::modelLoaded>;
using ModelRelease = test::Recorded<natives::modelRelease>;
using IntoVehicle = test::Recorded<natives::pedIntoVehicle>;
using PedVehicle = test::Recorded<natives::pedVehicle>;
using KeepEngine = test::Recorded<natives::vehicleKeepEngine>;
using StartEngine = test::Recorded<natives::vehicleStartEngine>;
using OnGround = test::Recorded<natives::vehicleOnGround>;
using SetVelocity = test::Recorded<natives::entitySetVelocity>;
using LastVehicle = test::Recorded<natives::lastVehicle>;
using Vehicles = test::FakeEntities<2>;

constexpr int32_t queued = 5;
constexpr int32_t spawned = 1; /* the slot of the new vehicle */

constexpr size_t archetypeField = 0x20;
constexpr size_t kindField = 0x30;
constexpr size_t idField = 0x9c;
constexpr size_t modelField = 0x60;

alignas(8) uint8_t archetype[0x80];
int32_t requests;
uint64_t requested;
Vec3 requestedPlace;
bool isWhole;
bool isVariant;
uint32_t requestedDetail;
uint64_t realModel; /* what the game makes of a version, or 0 for what was asked for */

int32_t create(const void *options, const void * /*extras*/, int32_t *answer) {
    requests++;
    constexpr size_t placeField = 0x20;
    std::memcpy(&requested, options, sizeof requested);
    std::memcpy(&requestedPlace, static_cast<const uint8_t *>(options) + placeField, sizeof requestedPlace);
    const auto *const bytes = static_cast<const uint8_t *>(options);
    isWhole = bytes[0x46] != 0;
    isVariant = bytes[0x47] != 0;
    int32_t details = 0;
    std::memcpy(&details, bytes + 0x5c, sizeof details);
    const uint32_t *list = nullptr;
    std::memcpy(&list, bytes + 0x60, sizeof list);
    requestedDetail = details == 1 ? *list : 0;
    const uint64_t made = realModel != 0 ? realModel : requested;
    std::memcpy(archetype + modelField, &made, sizeof made);
    *answer = queued;
    return 9;
}

void putVehicle(int32_t slot, uint32_t id) {
    const void *const type = archetype;
    Vehicles::set(slot, archetypeField, type);
    Vehicles::set(slot, kindField, EntityKind::Vehicle);
    Vehicles::set(slot, idField, id);
}

void openVehicles(const char *settings = nullptr) {
    test::start(settings);
    ModelRequest::use();
    ModelLoaded::use();
    ModelRelease::use();
    IntoVehicle::use();
    PedVehicle::use();
    KeepEngine::use();
    StartEngine::use();
    OnGround::use();
    SetVelocity::use();
    LastVehicle::use();
    Vehicles::use(EntityKind::Vehicle);
    test::put(addresses::vehicleCreate, create);
    test::put(values::entityArchetype, archetypeField);
    test::put(values::entityKind, kindField);
    test::put(values::entityForward, 0x50);
    test::put(values::entityId, idField);
    test::put(values::archetypeModel, modelField);
    ModelLoaded::result = 1;
    requests = 0;
    realModel = 0;
    putVehicle(0, 100); /* another one is there already */
    test::openMenu();
    CHECK(test::choose("Vehicles"));
}

/* The game takes some frames to make it. */
void waitForVehicle(uint32_t id) {
    test::frames(5);
    putVehicle(spawned, id);
    test::frames(3);
}

} // namespace

TEST(savesTheCarWithItsParts) {
    test::start();
    FakeCar::use({{.id = 10, .slot = PartSlot::Engine}, {.id = 20, .slot = PartSlot::Spoiler}}, {10, 20});
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Garage"));
    CHECK(test::shows("Empty"));
    CHECK(test::choose("Save my vehicle in this slot"));
    CHECK_EQUAL(test::game.help, "Vehicle saved.");
    test::press(test::openCombo);
    CHECK(test::game.saved.find("garage0=000007000000" /* the model */ "00000a00000k\n") != std::string::npos);
    CHECK(test::game.saved.find("garage1=\n") != std::string::npos);
}

TEST(anUnreadableModelDoesNotEraseASavedCar) {
    test::start("garage0=000005000001\n");
    FakeCar::use({}, {});
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Save my vehicle in this slot"));
    test::FakeEntities<1>::set(0, archetypeField, uintptr_t{0});
    CHECK(test::choose("Save my vehicle in this slot"));
    CHECK(test::game.help != "Vehicle saved.");
    test::press(test::openCombo);
    CHECK(test::game.saved.find("garage0=000005000001") != std::string::npos);
}

TEST(savingInAFreeSlotWrapsAndSkipsOccupiedSlots) {
    test::start("garage_bank=10\ngarage_slot=10\ngarage99=000005000001\ngarage0=000005000001\n");
    FakeCar::use({}, {});
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Save in a free slot"));
    CHECK_EQUAL(test::game.help, "Vehicle saved in bank 1, slot 2.");
    test::press(test::openCombo);
    CHECK(test::game.saved.find("garage99=000005000001") != std::string::npos);
    CHECK(test::game.saved.find("garage0=000005000001") != std::string::npos);
    CHECK(test::game.saved.find("garage1=000007\n") != std::string::npos);
    CHECK(test::game.saved.find("garage_slot=2\n") != std::string::npos);
}

TEST(aFullGarageNeverOverwritesACarWhenLookingForSpace) {
    std::string settings;
    for (int32_t i = 0; i < 100; i++) {
        settings += "garage" + std::to_string(i) + "=000005000001\n";
    }
    test::start(settings.c_str());
    FakeCar::use({}, {});
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Save in a free slot"));
    CHECK_EQUAL(test::game.help, "All 100 slots are full. Nothing saved.");
    test::press(test::openCombo);
    for (int32_t i = 0; i < 100; i++) {
        CHECK(test::game.saved.find("garage" + std::to_string(i) + "=000005000001\n") != std::string::npos);
    }
}

TEST(spawnsASavedCar) {
    openVehicles("garage_bank=2\ngarage_slot=3\ngarage12=000005000001\n");
    test::putRest(needs<Vehicle::partNeeds>);
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Get the vehicle in this slot"));
    waitForVehicle(101);
    CHECK_EQUAL(requested, 0x100000005);

    CHECK(test::choose("Clear this slot"));
    CHECK_EQUAL(test::game.help, "Bank 2, slot 3 has A vehicle. Press again to delete it.");
    CHECK(test::choose("Clear this slot"));
    CHECK(test::choose("Get the vehicle in this slot"));
    CHECK_EQUAL(test::game.help, "This slot is empty.");
    CHECK_EQUAL(requests, 1);
}

TEST(aSavedCarKeepsItsPartsWhenAnotherIsAskedFor) {
    openVehicles("garage0=00000500000100000a\ngarage1=00000500000100000k\n");
    FakeCar::use({{.id = 10, .slot = PartSlot::Engine}, {.id = 20, .slot = PartSlot::Spoiler}}, {});
    Vehicles::use(EntityKind::Vehicle);
    putVehicle(0, 100);
    test::putRest(needs<Vehicle::partNeeds>);
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Get the vehicle in this slot"));
    CHECK(test::select("Garage slot"));
    test::press(buttons::padRight);
    CHECK(test::choose("Get the vehicle in this slot"));
    CHECK_EQUAL(test::game.help, "Wait for the last one to appear.");
    waitForVehicle(101);
    CHECK_EQUAL(requests, 1);
    CHECK(FakeCar::wears(10));
    CHECK(!FakeCar::wears(20));
}

TEST(everyVersionBelongsToAVehicle) {
    int32_t versions = 0;
    for (int32_t kind = 0; kind < vehicleKinds; kind++) {
        CHECK(vehiclesOf(static_cast<VehicleKind>(kind)).size() <= 80); /* the room on the page */
        for (const VehicleInfo &info : vehiclesOf(static_cast<VehicleKind>(kind))) {
            const List<const VehicleLook> looks = looksOf(static_cast<uint64_t>(info.model));
            CHECK(looks.size() > 0 && looks.size() <= 160);
            std::set<std::string> names;
            for (const VehicleLook &look : looks) {
                CHECK(look.variant().variant != 0);
                CHECK(names.insert(look.name()).second);
            }
            versions += looks.size();
        }
    }
    CHECK_EQUAL(versions, 6376);
    for (const NamedVersion &version : namedVersions()) {
        CHECK(infoOf(static_cast<VehicleModel>(version.model)));
    }
}

TEST(spawnsASpecialBoat) {
    openVehicles();
    realModel = hashOf("airgator");
    CHECK(test::choose("Get a vehicle"));
    CHECK(test::choose("Boats (48)"));
    CHECK(test::choose("Big Game Airboat"));
    waitForVehicle(101);
    CHECK_EQUAL(requests, 1);
    CHECK_EQUAL(requested, 0xa0d6e555);
    CHECK(isWhole && !isVariant);
    CHECK(ModelRequest::args[0].i == static_cast<int64_t>(hashOf("airgator"))); /* the model loads, not the version */
}

TEST(aPlainVehicleHasNoVersion) {
    openVehicles();
    CHECK(test::choose("Get a vehicle"));
    CHECK(test::choose("Boats (48)"));
    CHECK(test::choose("Dibnah"));
    waitForVehicle(101);
    CHECK_EQUAL(requested, hashOf("dibnah"));
    CHECK(!isWhole && !isVariant);
}

TEST(listsThePoliceBoatsWithTheEmergencyVehicles) {
    openVehicles();
    realModel = hashOf("lurepredator");
    CHECK(test::choose("Get a vehicle"));
    CHECK(test::choose("Emergency (45)"));
    CHECK(test::choose("L35P (police)"));
    waitForVehicle(101);
    CHECK_EQUAL(requested, textKeyOf("lurepredator_police_main"));
    CHECK(!isWhole && isVariant);
}

TEST(spawnsOneOfAllVersions) {
    openVehicles();
    realModel = hashOf("airgator");
    CHECK(test::choose("Get a vehicle"));
    CHECK(test::choose("Every version of a vehicle"));
    CHECK(test::choose("Boats (32)"));
    CHECK(test::choose("Airboat 09 (44)"));
    CHECK(test::choose("Police: Kelly County"));
    waitForVehicle(101);
    CHECK_EQUAL(requested, textKeyOf("airgator_police_main"));
    CHECK(!isWhole && isVariant);
    CHECK_EQUAL(requestedDetail, textKeyOf("airgator_police_kellycounty"));
}

TEST(aTrailerNeitherSeatsThePlayerNorTakesTheirTruck) {
    openVehicles();
    using Seat = test::Recorded<natives::pedSeat>;
    Seat::use();
    using Health = test::Recorded<natives::entityHealth>;
    Health::use();
    Health::result = 200;
    CHECK(test::choose("Get a vehicle"));
    CHECK(test::choose("Trailers (32)"));
    CHECK(test::choose("Boat Trailer"));
    waitForVehicle(101);
    CHECK_EQUAL(requested, hashOf("trailerboats1"));
    test::frames(60);
    CHECK_EQUAL(Seat::count, 0);
    test::press(buttons::circle);
    CHECK(test::choose("Boats (48)"));
    CHECK(test::choose("Dibnah"));
    waitForVehicle(102);
    test::frames(60);
    CHECK(Seat::count > 0); /* as with everything else */
}

TEST(asksBeforeItReplacesOrClearsAnotherSlot) {
    test::start("garage0=000005000001\ngarage1=000005000001\n");
    FakeCar::use({{.id = 10, .slot = PartSlot::Engine}}, {10});
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Garage"));

    for (const char *row : {"Save my vehicle in this slot", "Clear this slot"}) {
        const std::string what = std::string(row) == "Clear this slot" ? "delete" : "replace";
        CHECK(test::choose(row));
        CHECK_EQUAL(test::game.help, "Bank 1, slot 1 has A vehicle. Press again to " + what + " it.");
        CHECK(test::select("Garage slot"));
        test::press(buttons::padRight);
        CHECK(test::choose(row));
        CHECK_EQUAL(test::game.help, "Bank 1, slot 2 has A vehicle. Press again to " + what + " it.");
        CHECK(test::select("Garage slot"));
        test::press(buttons::padLeft);
    }
    test::press(test::openCombo);
    CHECK(test::game.saved.find("garage0=000005000001") != std::string::npos); /* still as it was */

    test::press(test::openCombo);
    CHECK(test::choose("Save my vehicle in this slot"));
    CHECK(test::choose("Save my vehicle in this slot"));
    CHECK_EQUAL(test::game.help, "Vehicle saved.");
    test::press(test::openCombo);
    CHECK(test::game.saved.find("garage0=000007000000") != std::string::npos);
    CHECK(test::game.saved.find("garage1=000005000001") != std::string::npos);
}

TEST(clearingAsksAgainAfterTheSlotWasReplaced) {
    test::start("garage0=000005000001\n");
    FakeCar::use({{.id = 10, .slot = PartSlot::Engine}}, {10});
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Clear this slot"));
    CHECK(test::choose("Save my vehicle in this slot"));
    CHECK(test::choose("Save my vehicle in this slot"));
    CHECK_EQUAL(test::game.help, "Vehicle saved.");
    CHECK(test::choose("Clear this slot"));
    CHECK_EQUAL(test::game.help, "Bank 1, slot 1 has A vehicle. Press again to delete it.");
}

TEST(picksASavedCarByName) {
    openVehicles("garage12=000005000001\ngarage99=000005000001\n");
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Saved vehicles"));
    CHECK(test::select("Bank 10, slot 10: A vehicle"));
    CHECK(test::choose("Bank 2, slot 3: A vehicle"));
    CHECK(test::select("Clear this slot")); /* back on the Garage page */
    CHECK_EQUAL(requests, 0);
    test::press(test::openCombo);
    CHECK(test::game.saved.find("garage_bank=2\n") != std::string::npos);
    CHECK(test::game.saved.find("garage_slot=3\n") != std::string::npos);
    CHECK(test::game.saved.find("garage12=000005000001\n") != std::string::npos);
}

TEST(saysThatNothingIsSaved) {
    test::start();
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Saved vehicles"));
    CHECK(test::shows("Nothing is saved yet"));
}

TEST(garageNamesAndFavouritesSurviveRestartAndClearWithTheSlot) {
    openVehicles("garage0=000007\n");
    fake::Keyboard::use();
    test::putRest(needs<Vehicle::partNeeds>);
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Give it a name"));
    fake::Keyboard::confirm("  Night Rider  ");
    CHECK(test::choose("Add or remove favourite"));
    test::press(test::openCombo);
    const std::string saved = test::game.saved;
    CHECK(saved.find("car_name0=Night Rider\n") != std::string::npos);
    openVehicles(saved.c_str());
    test::putRest(needs<Vehicle::partNeeds>);
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Favourites"));
    CHECK(test::choose("Bank 1, slot 1: Night Rider"));
    waitForVehicle(101);
    CHECK_EQUAL(requests, 1);
    CHECK_EQUAL(requested, 7U);
    test::press(buttons::circle);
    CHECK(test::choose("Clear this slot"));
    CHECK(test::choose("Clear this slot"));
    CHECK(test::choose("Favourites"));
    CHECK(test::shows("No favourites yet"));
    test::press(test::openCombo);
    CHECK(test::game.saved.find("car_name0=Night Rider") == std::string::npos);
}

TEST(aSpawnWithNoClearSpaceIsAhead) {
    openVehicles("garage0=000007\n");
    test::putRest(needs<Vehicle::partNeeds, rayNeeds>);
    test::put(
        natives::rayResult, +[](NativeContext *context) {
            *static_cast<int32_t *>(context->args[1].p) = 1;
            context->result[0].i = 2;
        });
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Get the vehicle in this slot"));
    waitForVehicle(101);
    CHECK_EQUAL(requests, 1);
    CHECK_EQUAL(requestedPlace.x, fake::playerPosition.x);
    CHECK(requestedPlace.y > fake::playerPosition.y);
}

namespace {

/* A loading screen. In another save nothing of what was made is there any more. */
void load(bool isOtherSave) {
    test::game.loading = 1;
    test::frame();
    if (isOtherSave) {
        test::put(addresses::entityObject, fake::entityObject);
    }
    test::game.loading = 0;
    test::frames(45);
}

} // namespace

TEST(recoveryFindsAnUndrivenSpawnUntilAnotherSaveIsLoaded) {
    openVehicles("garage0=000007\nvehicle_enters_new=0\n");
    using Move = test::Recorded<natives::entityMove>;
    Move::use();
    test::putRest(needs<Vehicle::partNeeds>);
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Get the vehicle in this slot"));
    waitForVehicle(101);
    test::press(buttons::circle);
    CHECK(test::choose("Bring the last one I got"));
    CHECK_EQUAL(Move::count, 1);
    CHECK_EQUAL(Move::args[0].u, Vehicles::handle(spawned).lo);
    load(false); /* after a death it may still be there */
    test::openMenu();
    CHECK(test::choose("Bring the last one I got"));
    CHECK_EQUAL(Move::count, 2);
    load(true);
    test::openMenu();
    CHECK(test::choose("Bring the last one I got"));
    CHECK_EQUAL(Move::count, 2);
    CHECK(test::game.help.find("have not got a vehicle") != std::string::npos);
}

TEST(aBlockedApproachUsesAClearSideInstead) {
    openVehicles("garage0=000007\n");
    test::putRest(needs<Vehicle::partNeeds, rayNeeds>);
    static int32_t rays;
    rays = 0;
    test::put(
        natives::rayResult, +[](NativeContext *context) {
            *static_cast<int32_t *>(context->args[1].p) = ++rays == 1 ? 1 : 0;
            context->result[0].i = 2;
        });
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Get the vehicle in this slot"));
    waitForVehicle(101);
    CHECK_EQUAL(requests, 1);
    CHECK_EQUAL(requestedPlace.x, fake::playerPosition.x + 7.0F);
    CHECK_EQUAL(requestedPlace.y, fake::playerPosition.y);
}

TEST(aGarageTuneSurvivesSavingAndLoading) {
    test::start("handling_on=1\nhandling_engine=200\n");
    FakeCar::use({}, {});
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Save my vehicle in this slot"));
    test::press(test::openCombo);
    const std::string saved = test::game.saved;
    CHECK(saved.find("car_tune0=000009000038") != std::string::npos);
    const std::string reloaded = saved + "handling_engine=100\n";
    openVehicles(reloaded.c_str());
    test::putRest(needs<Vehicle::partNeeds>);
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Get the vehicle in this slot"));
    waitForVehicle(101);
    const auto preset = captureHandling(Vehicle(Vehicles::handle(spawned)));
    CHECK_EQUAL(preset.data[1], 200U);
    load(false);
    CHECK_EQUAL(captureHandling(Vehicle(Vehicles::handle(spawned))).data[1], 200U); /* the same car after a death */
}

namespace {

/* A file with names, handling and favourites that has room for less than one more car. */
std::string nearlyFull() {
    const std::string car = "=000007000000" + std::string(size_t{mostWornParts} * 6, '1') + "\n";
    std::string settings = "garage_favourites=00000300000000000000000000000000\n";
    for (int32_t i = 0; i < 100; i++) {
        settings += "car_name" + std::to_string(i) + "=Night Rider the longest of all\n";
        settings += "car_tune" + std::to_string(i) + "=000009000038\n";
    }
    int32_t cars = 0;
    test::start(settings.c_str());
    while (doSettingsFit()) {
        settings += "garage" + std::to_string(cars++) + car;
        test::start(settings.c_str());
    }
    settings.resize(settings.rfind("garage")); /* the last one was too much */
    settings += "garage" + std::to_string(cars - 1) + "=000007000000" + std::string(6, '1') + "\n";
    return settings;
}

} // namespace

TEST(aFullFileKeepsWhatWasThereOnEachRow) {
    const std::string settings = nearlyFull();
    std::vector<VehiclePart> all;
    std::vector<uint32_t> worn;
    for (uint32_t i = 1; i <= static_cast<uint32_t>(mostWornParts); i++) {
        all.push_back({.id = i * 7919, .slot = static_cast<PartSlot>(1000 + i)});
        worn.push_back(i * 7919);
    }
    test::start(settings.c_str());
    fake::Keyboard::use();
    FakeCar::use(all, worn);
    CHECK(doSettingsFit());
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Garage"));
    CHECK(test::shows("Night Rider the longest of all"));
    CHECK(test::choose("Save in a free slot"));
    CHECK(test::game.help.starts_with("Not saved: the settings file is full"));
    CHECK(test::shows("Night Rider the longest of all")); /* the slot is still the same */
    CHECK(doSettingsFit());
    CHECK(test::choose("Add or remove favourite")); /* takes no room of its own */
    CHECK_EQUAL(test::game.help, "Removed from favourites.");
    test::press(test::openCombo);
    CHECK_EQUAL(test::game.saves, 1);
    const std::string saved = test::game.saved;
    CHECK(saved.find("car_name99=Night Rider the longest of all\n") != std::string::npos);
    CHECK(saved.find("car_tune99=000009000038\n") != std::string::npos);
    CHECK(saved.find("garage_favourites=000002\n") != std::string::npos);
    test::start(saved.c_str());
    CHECK(!haveSettingsChanged());
}

/* 1.51.5 and the test builds of 1.52.0 know no names, favourites and handling. */
TEST(anOldSettingsFileKeepsItsCars) {
    openVehicles("garage_bank=2\ngarage_slot=3\ngarage12=000007000000" "00000a00000k\nhandling_on=1\nhandling_engine=300\n");
    test::putRest(needs<Vehicle::partNeeds>);
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Favourites"));
    CHECK(test::shows("No favourites yet"));
    test::press(buttons::circle);
    CHECK(test::choose("Get the vehicle in this slot"));
    waitForVehicle(101);
    CHECK_EQUAL(requested, 7U);
    CHECK_EQUAL(captureHandling(Vehicle(Vehicles::handle(spawned))).data[1], 300U); /* the numbers of the page */
    CHECK(test::choose("Add or remove favourite"));
    test::press(test::openCombo);
    CHECK(test::game.saved.find("garage12=00000700000000000a00000k\n") != std::string::npos);
    CHECK(test::game.saved.find("car_name12=\n") != std::string::npos);
    CHECK(test::game.saved.find("handling_engine=300\n") != std::string::npos);
}

TEST(anOversizedGarageDoesNotPublishAPartialSettingsFile) {
    std::string settings;
    std::string parts;
    for (int32_t i = 0; i < mostWornParts; i++) {
        parts += "000001";
    }
    for (int32_t i = 0; i < 82; i++) {
        settings += "garage" + std::to_string(i) + "=000007000000" + parts + "\n";
    }
    CHECK(settings.size() < 0x28000U);
    test::start(settings.c_str());
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Add or remove favourite"));
    test::press(test::openCombo);
    CHECK_EQUAL(test::game.saves, 0);
    CHECK(test::game.help.starts_with("The settings file is full"));
}

namespace {

constexpr size_t fileRoom = 0x28000;

/* A number as the file has it. */
std::string numberText(uint32_t number) {
    static constexpr char digits[] = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_";
    std::string text;
    for (int32_t digit = 5; digit >= 0; digit--) {
        text += digits[(number >> (static_cast<uint32_t>(digit) * 6)) & 0x3fU];
    }
    return text;
}

std::string lineOf(const std::string &text, const std::string &key) {
    const size_t start = ("\n" + text).find("\n" + key + "=");
    return start == std::string::npos ? "" : text.substr(start, text.find('\n', start) - start);
}

} // namespace

/* All cars share one room, so each change moves the others: every line has to stay as it was, up to a full file. */
TEST(aChangedSlotLeavesEveryOtherCarAlone) {
    std::vector<std::string> lines(100);
    std::string settings;
    uint32_t next = 12345;
    const auto random = [&next] { return next = (next * 1103515245U) + 12345U; };
    for (int32_t i = 0; i < 100; i++) {
        const uint32_t parts = i % 6 == 0 ? 320 : (random() >> 16U) % 280;
        lines[i] = "garage" + std::to_string(i) + "=" + numberText(100 + i) + numberText(1);
        for (uint32_t part = 0; part < parts; part++) {
            lines[i] += numberText(part % 9 == 0 && part + 1 < parts ? 0 : random() | 1U);
        }
        settings += lines[i] + "\n";
        settings += "car_name" + std::to_string(i) + "=Car " + std::to_string(i) + "\n";
    }
    CHECK(settings.size() > 80'000 && settings.size() < fileRoom);
    test::start(settings.c_str());
    std::vector<VehiclePart> all;
    std::vector<uint32_t> worn;
    for (uint32_t i = 1; i <= 40; i++) {
        all.push_back({.id = i * 7919, .slot = static_cast<PartSlot>(1000 + i)});
        worn.push_back(i * 7919);
    }
    FakeCar::use(all, worn);
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Garage"));
    std::string ownLine = numberText(7) + numberText(0);
    for (const uint32_t id : worn) {
        ownLine += numberText(id);
    }
    const auto check = [&] {
        test::press(test::openCombo);
        for (int32_t i = 0; i < 100; i++) {
            const std::string number = std::to_string(i);
            CHECK_EQUAL(lineOf(test::game.saved, "garage" + number), lines[i]);
        }
        test::press(test::openCombo);
    };
    /* The first one, one in the middle and the last one: replaced, cleared and saved again. */
    for (const int32_t index : {0, 6, 57, 99}) {
        CHECK(test::choose("Saved vehicles"));
        CHECK(test::choose(("Bank " + std::to_string((index / 10) + 1) + ", slot " + std::to_string((index % 10) + 1) + ": Car " +
                            std::to_string(index)).c_str()));
        CHECK(test::choose("Save my vehicle in this slot"));
        CHECK(test::choose("Save my vehicle in this slot"));
        CHECK_EQUAL(test::game.help, "Vehicle saved.");
        lines[index] = "garage" + std::to_string(index) + "=" + ownLine;
        check();
        CHECK(test::choose("Clear this slot"));
        CHECK(test::choose("Clear this slot"));
        lines[index] = "garage" + std::to_string(index) + "=";
        check();
        CHECK(test::choose("Save in a free slot"));
        CHECK(test::game.help.starts_with("Vehicle saved in bank"));
        lines[index] = "garage" + std::to_string(index) + "=" + ownLine;
        check();
    }
    const std::string saved = test::game.saved;
    test::start(saved.c_str());
    CHECK(!haveSettingsChanged()); /* the next start has the same cars */
}

/* The most numbers that a file can have. It has no room for all settings then, but no car may be lost over that. */
TEST(aFileFullOfPartsLosesNone) {
    std::string settings;
    std::vector<std::string> lines;
    while (true) {
        std::string line = "garage" + std::to_string(lines.size()) + "=" + numberText(7) + numberText(0);
        for (uint32_t part = 0; part < static_cast<uint32_t>(mostWornParts); part++) {
            line += numberText(static_cast<uint32_t>(lines.size() * 1000) + part + 1);
        }
        if (settings.size() + line.size() + 1 > fileRoom) {
            break;
        }
        settings += line + "\n";
        lines.push_back(line);
    }
    CHECK(lines.size() > 80);
    test::start(settings.c_str());
    static char text[fileRoom * 2];
    TextWriter out(text);
    const std::string written(text, writeSettings(out));
    for (size_t i = 0; i < lines.size(); i++) {
        CHECK_EQUAL(lineOf(written, "garage" + std::to_string(i)), lines[i]);
    }
}
