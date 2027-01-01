#include "check.hpp"
#include "fake_traffic.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cstring>
#include <map>

/* World effects: fireworks, money, clouds, fog, the air, the sea, dark cities and light cars. */

using namespace ol;

namespace {

using Blast = test::Recorded<natives::explosion>;
using Loaded = test::Recorded<natives::particlesLoaded>;
using Load = test::Recorded<natives::particlesLoad>;
using Loop = test::Recorded<natives::particleLoop>;
using Place = test::Recorded<natives::particlePlace>;
using StartAt = test::Recorded<natives::particleStartAt>;
using Stop = test::Recorded<natives::particleStop>;
using Exists = test::Recorded<natives::particleExists>;
using Water = test::Recorded<menu::natives::waterHeight>;
using Lamps = test::Recorded<menu::natives::lampsOut>;

struct Change {
    struct Number {
        uint32_t id;
        float value;
        float unknown;
    };
    uint32_t capacity;
    uint32_t count;
    Number *numbers;
    uint8_t unknown[0x40];
    int32_t priority;
};

struct NamedChange {
    uint64_t name;
    Change *change;
};

constexpr uint32_t sea = 0x45c49d82;
constexpr uint32_t dark = 0x68ce9624;
constexpr uint32_t denseFog = 0x97f0ee9f;
constexpr uint32_t calm = 0xf6a16eb2;

struct Pictures {
    static inline uint64_t shown;
    static inline std::map<uint32_t, uint64_t> places;
    static inline Change::Number seaNumbers[8];
    static inline Change::Number darkNumbers[7];
    static inline Change ofSea = {.capacity = 8, .count = 8, .numbers = seaNumbers, .unknown = {}, .priority = 1};
    static inline Change ofDark = {.capacity = 7, .count = 7, .numbers = darkNumbers, .unknown = {}, .priority = 1};
    static inline NamedChange names[] = {{sea, &ofSea}, {dark, &ofDark}};
    static inline struct {
        NamedChange *names;
        uint16_t count;
    } table = {names, 2};

    static uint64_t add(uint32_t name, bool /*again*/, float /*strength*/) {
        const uint64_t place = places.emplace(name, 1ULL << places.size()).first->second;
        shown |= place;
        return place;
    }

    static bool shows(uint32_t name) { return places.contains(name) && (shown & places[name]) != 0; }

    static void use() {
        shown = 0;
        places.clear();
        for (uint32_t i = 0; i < 8; i++) {
            seaNumbers[i] = {.id = 900 + i, .value = 7.0F, .unknown = 0.0F};
        }
        for (uint32_t i = 0; i < 7; i++) {
            darkNumbers[i] = {.id = 950 + i, .value = 7.0F, .unknown = 0.0F};
        }
        test::put(menu::addresses::pictureChanges, &table);
        test::put(menu::addresses::pictureChangeAdd, add);
        test::put(menu::addresses::pictureChangesShown, &shown);
        test::put(menu::values::pictureWater, 0x509);
        test::put(menu::values::pictureGlow, 0x2c);
        test::put(menu::values::pictureLamps, 0x122);
        test::put(menu::values::pictureLights, 0xf4);
    }
};

struct Weathers {
    static constexpr int32_t weathers = 3;
    static inline uint64_t table[weathers][7];
    static inline uint64_t sets[2][0x170 / 8];
    static inline const void *tablePointer = table;
    static inline const void *setsPointer = sets;
    static inline int32_t weatherCount = weathers;
    static inline uint32_t setCount = 2;

    static uint64_t cloudsOf(int32_t weather) { return table[weather][5]; }

    static void use() {
        std::memset(table, 0, sizeof table);
        std::memset(sets, 0, sizeof sets);
        for (int32_t i = 0; i < weathers; i++) {
            table[i][5] = reinterpret_cast<uint64_t>(sets[0]);
        }
        sets[1][0] = textKeyOf("cloudscape_cloudless");
        test::put(menu::addresses::weathers, &tablePointer);
        test::put(menu::addresses::cloudSets, &setsPointer);
        test::put(menu::addresses::weatherCount, &weatherCount);
        test::put(menu::addresses::cloudSetCount, &setCount);
    }
};

uint8_t *missionFlag() {
    static uint8_t flag;
    return &flag;
}

void begin(const char *settings = nullptr) {
    test::start(settings);
    Blast::use();
    Loaded::use();
    Load::use();
    Loop::use();
    Place::use();
    StartAt::use();
    Stop::use();
    Exists::use();
    Water::use();
    Lamps::use();
    Pictures::use();
    Weathers::use();
    Loaded::result = Exists::result = 1;
    Loop::result = 41;
    Place::result = 51;
    test::putRest(needs<particleNeeds>);
    *missionFlag() = 0;
    test::put(menu::addresses::missionFlag, missionFlag());
}

void open() {
    test::openMenu();
    CHECK(test::choose("World"));
    CHECK(test::choose("World effects"));
}

void turnAllOff() {
    for (int32_t i = 0; i < 4; i++) {
        test::press(buttons::circle);
    }
    test::openMenu();
    CHECK(test::choose("Turn everything off"));
    test::frames(3);
}

} // namespace

TEST(nothingOfTheWorldIsTouchedUntilChosen) {
    begin();
    test::frames(300);
    CHECK_EQUAL(Blast::count + Load::count + Loop::count + Place::count + StartAt::count + Stop::count, 0);
    CHECK_EQUAL(Water::count + Lamps::count, 0);
    CHECK_EQUAL(Pictures::shown, 0U);
    CHECK_EQUAL(Pictures::seaNumbers[0].id, 900U);
}

TEST(fireworksGoOffHighInTheSky) {
    begin();
    open();
    CHECK(test::select("Fireworks"));
    test::press(buttons::padRight);
    test::frames(200);
    const int32_t few = Blast::count;
    CHECK(few > 0);
    CHECK_EQUAL(Blast::args[2].i, static_cast<int32_t>(ExplosionKind::Firework));
    CHECK(Blast::argument<Vec3>(0).z > Player::current().position().z + 27.0F);
    test::press(buttons::padRight);
    test::press(buttons::padRight);
    Blast::count = 0;
    test::frames(200);
    CHECK(Blast::count > few * 3);
    *missionFlag() = 1; /* a mission has its own plans */
    test::frames(3);
    Blast::count = 0;
    test::frames(200);
    CHECK_EQUAL(Blast::count, 0);
    *missionFlag() = 0;
    turnAllOff();
    Blast::count = 0;
    test::frames(200);
    CHECK_EQUAL(Blast::count, 0);
}

TEST(moneyFallsOnceItsFileIsThere) {
    begin();
    Loaded::result = 0;
    open();
    CHECK(test::choose("Money rain"));
    test::frames(60);
    CHECK(Load::count > 0);
    CHECK_EQUAL(StartAt::count, 0);
    Loaded::result = 1;
    test::frames(60);
    CHECK(StartAt::count > 0);
    CHECK_EQUAL(StartAt::args[0].u, textKeyOf("exp_grd_breach_cash"));
}

TEST(theAirFollowsThePlayerUntilItIsOff) {
    begin();
    open();
    CHECK(test::select("In the air"));
    test::press(buttons::padRight);
    test::frames(5);
    CHECK_EQUAL(Loop::count, 1);
    CHECK_EQUAL(Loop::args[0].u, textKeyOf("ent_amb_insects_fireflies"));
    test::press(buttons::padLeft);
    test::frames(5);
    CHECK_EQUAL(Stop::count, 1);
    CHECK_EQUAL(Stop::args[0].i, 41);
}

TEST(effectsStayWhereTheyWereLeft) {
    begin();
    open();
    CHECK(test::choose("Leave an effect here"));
    test::frames(3);
    CHECK_EQUAL(Place::count, 1);
    CHECK_EQUAL(Place::args[0].u, textKeyOf("ent_amb_fountain_jet"));
    for (int32_t i = 0; i < 8; i++) {
        test::press(buttons::cross);
        test::frames(3);
    }
    CHECK_EQUAL(Place::count, 9);
    CHECK_EQUAL(Stop::count, 1); /* the oldest of nine */
    CHECK(test::choose("Remove the effects I left"));
    CHECK_EQUAL(Stop::count, 9);
    CHECK(test::choose("Remove the effects I left"));
    CHECK_EQUAL(Stop::count, 9);
}

/* The numbers are of the old world, where another effect may have them now. */
TEST(aLoadForgetsTheEffects) {
    begin();
    open();
    CHECK(test::choose("Leave an effect here"));
    test::frames(3);
    CHECK(test::select("Water level"));
    test::press(buttons::padRight);
    test::frames(3);
    CHECK_EQUAL(Water::argument<float>(0), 1.0F);
    test::game.loading = 1;
    test::frames(5);
    test::game.loading = 0;
    test::frames(40);
    CHECK_EQUAL(Water::argument<float>(0), 0.0F);
    test::openMenu(); /* where it was */
    turnAllOff();
    CHECK_EQUAL(Stop::count, 0);
}

TEST(theSeaChangesAndComesBack) {
    begin();
    open();
    CHECK(test::select("Waves"));
    test::press(buttons::padRight);
    test::frames(3);
    CHECK(Pictures::shows(calm));
    CHECK(test::select("Colour of the water"));
    test::press(buttons::padRight);
    test::frames(3);
    CHECK(Pictures::shows(sea));
    CHECK_EQUAL(Pictures::seaNumbers[0].id, 0x509U);
    CHECK_EQUAL(Pictures::seaNumbers[0].value, 1.0F);
    CHECK_EQUAL(Pictures::seaNumbers[4].id, 0x50dU);
    CHECK_EQUAL(Pictures::seaNumbers[4].value, 0.3F);
    CHECK(test::select("Water level"));
    test::press(buttons::padRight);
    test::frames(3);
    CHECK_EQUAL(Water::argument<float>(0), 1.0F);
    turnAllOff();
    CHECK_EQUAL(Pictures::shown, 0U);
    CHECK_EQUAL(Pictures::seaNumbers[0].id, 900U);
    CHECK_EQUAL(Pictures::seaNumbers[7].id, 907U);
    CHECK_EQUAL(Water::argument<float>(0), 0.0F);
}

TEST(theLightsOfTheCityGoOutAndOn) {
    begin();
    open();
    CHECK(test::select("Lights out"));
    test::press(buttons::padRight);
    test::frames(3);
    CHECK(Pictures::shows(dark));
    CHECK_EQUAL(Lamps::args[0].u & 1U, 1U);
    CHECK(std::ranges::none_of(Pictures::darkNumbers, [](const auto &one) { return one.id == 0xf4; }));
    test::press(buttons::padRight);
    test::frames(3);
    CHECK(std::ranges::any_of(Pictures::darkNumbers, [](const auto &one) { return one.id == 0xf4; }));
    test::press(buttons::padRight);
    test::frames(3);
    CHECK_EQUAL(Lamps::args[0].u & 1U, 0U);
    CHECK_EQUAL(Pictures::shown, 0U);
    CHECK_EQUAL(Pictures::darkNumbers[0].id, 950U);
}

TEST(fogAndCloudsStayInEveryWeather) {
    begin("world_fog=1\nworld_clouds=1\n");
    test::frames(40);
    CHECK(Pictures::shows(denseFog));
    const auto none = reinterpret_cast<uint64_t>(Weathers::sets[1]);
    const auto usual = reinterpret_cast<uint64_t>(Weathers::sets[0]);
    CHECK_EQUAL(Weathers::cloudsOf(0), none);
    CHECK_EQUAL(Weathers::cloudsOf(2), none);
    Weathers::table[1][5] = usual; /* the game loads some of it again */
    test::frames(80);
    CHECK_EQUAL(Weathers::cloudsOf(1), none);
    test::openMenu();
    CHECK(test::choose("Turn everything off"));
    test::frames(3);
    CHECK_EQUAL(Weathers::cloudsOf(0), usual);
    CHECK_EQUAL(Weathers::cloudsOf(2), usual);
    CHECK(!Pictures::shows(denseFog));
}

TEST(lightCarsFloatButNotThoseOfAMission) {
    using Speed = test::Recorded<natives::entitySetVelocity>;
    begin();
    FakeTraffic::use();
    Speed::use();
    test::putRest(needs<nearbyNeeds, Entity::velocityNeeds, natives::entityHeight>);
    FakeTraffic::addCar(3, 103);
    FakeTraffic::places[3] = Player::current().position();
    FakeTraffic::Entities::set(3, 0x70, Player::current().position());
    open();
    CHECK(test::choose("No gravity for vehicles"));
    test::frames(5);
    CHECK(Speed::count > 0);
    CHECK_EQUAL(Speed::argument<Vec3>(2).z, 2.5F);
    *missionFlag() = 1;
    test::frames(3);
    Speed::count = 0;
    test::frames(10);
    CHECK_EQUAL(Speed::count, 0);
}
