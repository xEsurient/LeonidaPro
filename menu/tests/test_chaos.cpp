#include "check.hpp"
#include "fake_traffic.hpp"

#include "chaos/targets.hpp"

#include <map>
#include <string>
#include <vector>

/* Zombies, the crowd and the toys of the Chaos page. */

using namespace ol;

namespace {

using Lightning = test::Recorded<menu::natives::lightning>;
using Attack = test::Recorded<natives::pedAttack>;
using IgnoreEvents = test::Recorded<menu::natives::pedIgnoreEvents>;
using WalkStyle = test::Recorded<menu::natives::pedWalkStyle>;

constexpr uint32_t playerGroup = 0x6f0783f5;
constexpr uint32_t policeGroup = 0xa49e591c;
constexpr uint32_t zombieGroup = 0x00f2bfe2;
constexpr uint32_t citizens = 0x1234;

enum Origin : uint32_t { Street = 5, Mission = 7 };

std::map<int32_t, uint32_t> groups;
std::map<int32_t, int32_t> health;
std::map<int32_t, int32_t> pushes; /* by slot */
std::vector<Vec3> blasts;
int32_t playerHealth;
int32_t removed;
int32_t nextSlot;
int32_t created;
uint8_t mission;
uint32_t outside;
uint64_t wantedModel;
const uint32_t modelPlace = 11;

alignas(8) uint8_t human[0x80];

struct ModelTable {
    uint32_t unknown1 = 0;
    uint32_t buckets = 1; /* the table starts here */
    uint32_t unknown2 = 0;
    uint32_t count = 1;
    const uint64_t *models = &wantedModel;
    uint64_t unknown3 = 0;
    const uint32_t *places = &modelPlace;
    uint8_t unknown4[0x38] = {};
} table;

void place(int32_t slot, const Vec3 &where) {
    FakeTraffic::places[slot] = where;
    FakeTraffic::Entities::set(slot, 0x70, where);
}

Person addPerson(int32_t slot, float east, Origin origin = Street) {
    constexpr uint32_t out = 0x4;
    FakeTraffic::addPerson(slot);
    FakeTraffic::Entities::set(slot, 0x20, static_cast<const uint8_t *>(human));
    FakeTraffic::Entities::set(slot, 0xe8, (static_cast<uint32_t>(origin) << 18U) | out);
    place(slot, {.x = east});
    groups[slot] = citizens;
    health[slot] = 100;
    return Person(FakeTraffic::Entities::handle(slot));
}

void addCar(int32_t slot, float east, Origin origin = Street) {
    FakeTraffic::addCar(slot, static_cast<uint32_t>(100 + slot));
    FakeTraffic::Entities::set(slot, 0xe8, static_cast<uint32_t>(origin) << 18U);
    place(slot, {.x = east});
}

void gone(int32_t slot) {
    FakeTraffic::Entities::set(slot, 0x30, EntityKind::None);
    health[slot] = 0;
}

uintptr_t create(const uint8_t * /*options*/) {
    created++;
    addPerson(nextSlot, 30.0F, Mission);
    return FakeTraffic::Entities::object(nextSlot++);
}

void remove(uintptr_t object) {
    for (int32_t slot = 0; slot < FakeTraffic::size; slot++) {
        if (FakeTraffic::Entities::object(slot) == object) {
            gone(slot);
            removed++;
        }
    }
}

/* The lists hold people and vehicles together, unlike the game's. The menu asks each one what it is. */
void begin() {
    test::start("");
    FakeTraffic::use();
    const uint32_t species = 0xf6a70676;
    std::memcpy(human, &species, sizeof species);
    groups.clear();
    health.clear();
    pushes.clear();
    blasts.clear();
    playerHealth = 200;
    removed = created = 0;
    nextSlot = 6;
    mission = 0;
    test::put(values::entityOrigin, 0xe8);
    test::put(values::entityPlace, 0x70);
    test::put(values::entityCell, 0x7c);
    test::put(values::archetypeSpecies, 0);
    test::put(menu::addresses::missionFlag, &mission);
    test::put(natives::entityHealth, +[](NativeContext *context) {
        const int32_t slot = FakeTraffic::slotOf(context);
        const bool isPlayer = context->args[0].u == fake::player.lo;
        context->result[0].i = isPlayer ? playerHealth : slot == FakeTraffic::player ? 0 : health[slot];
    });
    test::put(natives::entitySetHealth,
              +[](NativeContext *context) { health[FakeTraffic::slotOf(context)] = context->args[2].i; });
    test::put(natives::entitySetVelocity, +[](NativeContext *context) { pushes[FakeTraffic::slotOf(context)]++; });
    test::put(menu::natives::pedGroup,
              +[](NativeContext *context) { context->result[0].u = groups[FakeTraffic::slotOf(context)]; });
    test::put(natives::pedSetGroup, +[](NativeContext *context) {
        groups[FakeTraffic::slotOf(context)] = static_cast<uint32_t>(context->args[2].u);
    });
    test::put(natives::explosion, +[](NativeContext *context) {
        Vec3 where;
        std::memcpy(&where, context->args, sizeof where);
        blasts.push_back(where);
    });
    test::put(natives::surfaceHeight, +[](NativeContext *context) { context->result[0].u = 1; });
    Lightning::use();
    Attack::use();
    IgnoreEvents::use();
    WalkStyle::use();
    /* New people. */
    test::Recorded<natives::modelLoaded>::use();
    test::Recorded<natives::modelLoaded>::result = 1;
    test::Recorded<natives::outfitLoaded>::use();
    test::Recorded<natives::outfitLoaded>::result = 1;
    test::put(natives::modelRequest, +[](NativeContext *context) { wantedModel = context->args[0].u; });
    test::put(addresses::outfitFind, +[](uint64_t, uint32_t look) { return Outfit{.id = 1, .variant = look}; });
    test::put(addresses::outfitLoad, +[](const Outfit *) {});
    test::put(addresses::outfitRelease, +[](const Outfit *) {});
    test::put(addresses::personCreate, create);
    test::put(addresses::personAdd, +[](uintptr_t) {});
    test::put(addresses::modelTable, &table.buckets);
    test::put(addresses::outside, &outside);
    test::put(addresses::entityDelete, remove);
    test::put(addresses::vehicleDelete, remove);
    /* A wall is asked for with another kind of ray than the ground. */
    static bool isGround;
    test::put(natives::rayStart, +[](NativeContext *context) {
        isGround = context->args[4].i == static_cast<int32_t>(RayKind::World);
        context->result[0].i = 1;
    });
    test::put(natives::rayResult, +[](NativeContext *context) {
        *reinterpret_cast<int32_t *>(context->args[1].u) = isGround ? 1 : 0;
        context->result[0].i = 2;
    });
    test::putRest(needs<strangerNeeds, personNeeds, Entity::removeNeeds, Entity::velocityNeeds, natives::pedStopTasks,
                        menu::natives::pedCombatFlag, menu::natives::pedCombatAbility, menu::natives::pedCombatMovement, menu::natives::waypointIsSet,
                        menu::natives::waypointPlace, natives::explosion, cameraRayNeeds>);
}

void openToys() {
    test::openMenu();
    CHECK(test::choose("Chaos"));
}

void openZombies() {
    test::openMenu();
    CHECK(test::choose("Chaos"));
    CHECK(test::choose("Zombies"));
}

void load() {
    test::game.loading = 1;
    test::frames(3);
    test::game.loading = 0;
    while (!isInPlay()) {
        test::frame();
    }
    test::frames(3);
}

void backToMain() {
    test::press(buttons::circle);
    test::press(buttons::circle);
}

int32_t zombies() {
    int32_t found = 0;
    for (const auto &[slot, group] : groups) {
        found += group == zombieGroup && health[slot] > 0 ? 1 : 0;
    }
    return found;
}

} // namespace

TEST(zombiesComeUpToTheChosenNumberAndGo) {
    begin();
    openZombies();
    CHECK(test::select("How many"));
    for (int32_t i = 0; i < 5; i++) {
        test::press(buttons::padLeft); /* 3 */
    }
    test::frames(300);
    CHECK_EQUAL(created, 0);
    CHECK(test::choose("Zombies"));
    test::frames(600);
    CHECK_EQUAL(created, 3);
    CHECK_EQUAL(zombies(), 3);
    CHECK_EQUAL(WalkStyle::args[2].u, 0xb4de951e);
    CHECK_EQUAL(Attack::args[2].u, fake::player.lo);

    health[6] = 0; /* a dead one makes room */
    test::frames(200);
    CHECK_EQUAL(removed, 1);
    CHECK_EQUAL(created, 4);
    CHECK(test::choose("Zombies"));
    test::frames(5);
    CHECK_EQUAL(removed, 4);
    test::frames(300);
    CHECK_EQUAL(created, 4);
}

TEST(zombiesPauseForAMissionAndEndWithAnythingElse) {
    for (const char *const end : {"mission", "death", "load", "off"}) {
        begin();
        openZombies();
        CHECK(test::choose("Zombies"));
        test::frames(120);
        CHECK(zombies() > 0);
        const bool isMission = std::string(end) == "mission";
        if (isMission) {
            mission = 1;
        } else if (std::string(end) == "death") {
            playerHealth = 0;
            test::frames(3);
            playerHealth = 200;
        } else if (std::string(end) == "load") {
            load();
        } else {
            backToMain();
            CHECK(test::choose("Turn everything off"));
        }
        test::frames(3);
        CHECK_EQUAL(zombies(), 0);
        const int32_t before = created;
        test::frames(200);
        CHECK_EQUAL(created, before);
        if (isMission) {
            CHECK(test::shows("Paused for the mission."));
            mission = 0;
            test::frames(100);
            CHECK(created > before);
            CHECK(test::choose("Zombies"));
            test::frames(3);
        }
        CHECK_EQUAL(zombies(), 0);
    }
}

TEST(aZombieThatArrivesTooLateIsRemoved) {
    begin();
    test::Recorded<natives::outfitLoaded>::result = 0;
    openZombies();
    CHECK(test::choose("Zombies"));
    test::frames(60);
    CHECK_EQUAL(created, 0);
    CHECK(test::choose("Zombies"));
    test::Recorded<natives::outfitLoaded>::result = 1;
    test::frames(5);
    CHECK_EQUAL(created, 1);
    CHECK_EQUAL(removed, 1);
}

TEST(onlyStrangersFightAndTheyCalmDown) {
    begin();
    openToys();
    addPerson(1, 20.0F);
    addPerson(2, 22.0F);
    addPerson(3, 24.0F, Mission); /* also a bodyguard */
    addPerson(4, 26.0F);
    groups[4] = policeGroup;
    addPerson(5, 28.0F);
    groups[5] = playerGroup;
    CHECK(test::select("Mood"));
    test::press(buttons::padRight);
    test::frames(70);
    CHECK(groups[1] != citizens);
    CHECK_EQUAL(groups[1], groups[2]);
    CHECK_EQUAL(groups[3], citizens);
    CHECK_EQUAL(groups[4], policeGroup);
    CHECK_EQUAL(groups[5], playerGroup);
    CHECK_EQUAL(Attack::count, 1); /* the second one attacks the first */
    CHECK_EQUAL(Attack::args[2].u, FakeTraffic::Entities::handle(1).lo);

    mission = 1;
    test::frames(3);
    CHECK_EQUAL(groups[1], citizens);
    CHECK_EQUAL(groups[2], citizens);
    CHECK_EQUAL(IgnoreEvents::args[2].u, 0);
    mission = 0;
    test::frames(70);
    CHECK(groups[1] != citizens);
    playerHealth = 0;
    test::frames(3);
    playerHealth = 200;
    test::frames(70);
    CHECK_EQUAL(groups[1], citizens);
}

TEST(notEverybodyFightsAtOnce) {
    begin();
    openToys();
    for (int32_t i = 0; i < 10; i++) {
        addPerson(i, 20.0F + static_cast<float>(i));
    }
    CHECK(test::select("Mood"));
    test::press(buttons::padRight);
    test::press(buttons::padRight); /* they attack the player */
    const auto fighting = [] {
        int32_t found = 0;
        for (const auto &[slot, group] : groups) {
            found += group != citizens ? 1 : 0;
        }
        return found;
    };
    int32_t most = 0;
    for (int32_t i = 0, before = fighting(); i < 120; i++) {
        test::frame();
        most = std::max(most, fighting() - before);
        before = fighting();
    }
    CHECK(most <= 4);
    CHECK_EQUAL(fighting(), 10);
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
    test::frames(3);
    CHECK_EQUAL(fighting(), 0);
}

TEST(launchesOnlyWhatIsFree) {
    begin();
    openToys();
    addCar(1, 20.0F);
    addCar(2, 22.0F, Mission); /* also the convoy */
    addCar(3, 24.0F);
    FakeTraffic::rides[FakeTraffic::player] = FakeTraffic::Entities::handle(3);
    test::frames(2);
    FakeTraffic::rides[FakeTraffic::player] = {}; /* parked, and still theirs */
    test::frames(2);
    addPerson(4, 26.0F);
    addPerson(5, 28.0F, Mission);
    CHECK(test::choose("Launch cars and people"));
    test::frames(95);
    CHECK(pushes[1] > 0);
    CHECK(pushes[4] > 0);
    CHECK_EQUAL(pushes[2], 0);
    CHECK_EQUAL(pushes[3], 0);
    CHECK_EQUAL(pushes[5], 0);
    CHECK(test::choose("Launch cars and people"));
}

TEST(launchesAFewPeopleAtATime) {
    begin();
    openToys();
    for (int32_t i = 0; i < 11; i++) {
        addPerson(i, 20.0F + static_cast<float>(i));
    }
    CHECK(test::choose("Launch cars and people"));
    for (int32_t i = 0; i < 95 && blasts.empty(); i++) {
        test::frame();
    }
    CHECK_EQUAL(blasts.size(), 8U);
    CHECK(test::choose("Launch cars and people"));
}

TEST(peopleDropDeadOneAfterAnother) {
    begin();
    openToys();
    addPerson(1, 20.0F);
    addPerson(2, 5.0F);           /* too close */
    addPerson(3, 24.0F, Mission); /* needed */
    CHECK(test::choose("People drop dead"));
    test::frames(60);
    CHECK_EQUAL(health[1], 0);
    CHECK_EQUAL(health[2], 100);
    CHECK_EQUAL(health[3], 100);
    CHECK(test::choose("People drop dead"));
}

TEST(explosionsSpareWhatThePlayerNeeds) {
    begin();
    addCar(1, 40.0F, Mission);
    addCar(2, 80.0F);
    CHECK(!canExplodeAt({.x = 5.0F}));  /* the player */
    CHECK(!canExplodeAt({.x = 45.0F})); /* the vehicle of a mission */
    CHECK(canExplodeAt({.x = 60.0F}));
    CHECK(canExplodeAt({.x = 80.0F}));
    rememberOwnCar(Vehicle(FakeTraffic::Entities::handle(2)));
    CHECK(!canExplodeAt({.x = 80.0F}));
}

TEST(theStormStrikesStrangersAndPauses) {
    begin();
    openToys();
    addPerson(1, 40.0F);
    CHECK(test::choose("Lightning storm"));
    test::frames(200);
    CHECK_EQUAL(Lightning::count, static_cast<int32_t>(blasts.size()));
    CHECK(blasts.size() >= 2);
    CHECK_EQUAL(blasts[0].x, 40.0F);
    blasts.clear();
    mission = 1;
    test::frames(300);
    CHECK_EQUAL(blasts.size(), 0U);
    CHECK(test::shows("Paused for the mission."));
    mission = 0;
    load();
    blasts.clear();
    test::frames(300);
    CHECK_EQUAL(blasts.size(), 0U);
}

TEST(theHugeExplosionNeedsAWaypointAndEnds) {
    using IsSet = test::Recorded<menu::natives::waypointIsSet>;
    begin();
    IsSet::use();
    test::put(menu::natives::waypointPlace, +[](NativeContext *context) {
        const Vec3 where = {.x = 300.0F, .y = 10.0F};
        std::memcpy(context->result, &where, sizeof where);
    });
    openToys();
    CHECK(test::choose("Huge explosion at the waypoint"));
    test::frames(100);
    CHECK_EQUAL(blasts.size(), 0U);
    IsSet::result = 1;
    CHECK(test::choose("Huge explosion at the waypoint"));
    test::frames(300);
    CHECK_EQUAL(blasts.size(), 40U);
    for (const Vec3 &blast : blasts) {
        CHECK(blast.distance({.x = 300.0F, .y = 10.0F}) < 60.0F);
    }
    blasts.clear();
    CHECK(test::choose("Huge explosion at the waypoint"));
    test::frames(10);
    mission = 1;
    test::frames(3);
    blasts.clear();
    mission = 0;
    test::frames(100);
    CHECK_EQUAL(blasts.size(), 0U);
}

TEST(surprisesKeepTheirDistanceInTime) {
    begin();
    openToys();
    addPerson(1, 40.0F);
    CHECK(test::choose("Nasty surprises"));
    test::frames(28 * 30);
    CHECK(!blasts.empty() || pushes[1] > 0);
    CHECK(blasts.size() <= 2U + 2U);
}

TEST(newChaosIsNotSaved) {
    begin();
    openToys();
    for (const char *const row : {"Nasty surprises", "Lightning storm", "Launch cars and people", "People drop dead"}) {
        CHECK(test::choose(row));
    }
    test::press(test::openCombo);
    for (const char *const word : {"zombie", "chaos", "storm", "mood", "surprise"}) {
        CHECK(test::game.saved.find(word) == std::string::npos);
    }
}

TEST(chaosIsGreyWithoutItsNatives) {
    begin();
    test::remove(menu::natives::lightning);
    test::remove(menu::natives::pedWalkStyle);
    openToys();
    addPerson(1, 20.0F);
    CHECK(test::choose("Lightning storm"));
    test::frames(200);
    CHECK_EQUAL(blasts.size(), 0U);
    CHECK(test::choose("Zombies"));
    CHECK(test::choose("Zombies"));
    test::frames(200);
    CHECK_EQUAL(created, 0);
}
