#include "check.hpp"
#include "fitness/records.hpp"
#include "game.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

#include <cstring>
#include <string>
#include <vector>

using namespace ol;
using fitness::AppRecord;
using fitness::Profile;
using fitness::Skill;
using fitness::Who;

namespace {

constexpr int32_t clockNow = 1'566'325'405;
constexpr int32_t hour = 3600;

/* The parts of the game's memory, as they were seen on a console with 01.003.001. */
struct Memory {
    alignas(16) uint8_t scripts[0x4000] = {};
    alignas(16) uint8_t manager[0x40] = {};
    alignas(16) uint8_t blocks[2 * 0x6b8] = {};
    alignas(16) uint8_t stats[2][3][2][0x60] = {};
    alignas(16) uint8_t bodies[2][0x40] = {};
    alignas(16) uint8_t kinds[2][0x80] = {};
    alignas(16) uint8_t bond[0x200] = {};
    alignas(16) uint8_t profiles[2][0x1710] = {}; /* groups of 16 people */
    uintptr_t scriptStart = 0;
    uint64_t scriptSize = sizeof scripts;
    uintptr_t managerAt = 0;
    uintptr_t bondAt = 0;
};

Memory data;

template <typename T> void set(uint8_t *place, T value) {
    std::memcpy(place, &value, sizeof value);
}

int32_t numberAt(const uint8_t *place) {
    int32_t value = 0;
    std::memcpy(&value, place, sizeof value);
    return value;
}

uintptr_t at(const uint8_t *place) {
    return reinterpret_cast<uintptr_t>(place);
}

uint8_t *recordIn(int32_t i) {
    return data.scripts + 0x1008 + (i * 0x400);
}

/* A list with its pairs. */
uint8_t *addList(uint8_t *field, uint32_t place, std::vector<std::pair<int32_t, int32_t>> pairs) {
    uint8_t *const list = data.scripts + place;
    uint8_t *const pairData = list + 0x20;
    set(field, at(list));
    set(list + 0x8, at(pairData));
    set(list + 0x10, static_cast<uint32_t>(pairs.size()));
    set<uint32_t>(pairData + 0x8, 11);
    for (size_t i = 0; i < pairs.size(); i++) {
        set(pairData + 0x28 + (i * 8), pairs[i].first);
        set(pairData + 0x2c + (i * 8), pairs[i].second);
    }
    return pairData + 0x28;
}

uint8_t *personIn(int32_t group, int32_t place) {
    return data.profiles[group] + 0x10 + (place * 0x170);
}

void addPerson(int32_t group, int32_t place, uint32_t name, float score, int32_t breaks) {
    data.profiles[group][place] = 0x12;
    set(personIn(group, place), name);
    set(personIn(group, place) + 0x14c, score);
    set(personIn(group, place) + 0x150, breaks);
}

uint8_t *times[2];
uint8_t *amounts[2];

/* Lucia is the first of the blocks, and her object comes first. */
void fill() {
    data = {};
    constexpr uint32_t names[2] = {0xd058819f, 0x072b3ff4};
    constexpr uint32_t persons[2] = {0xb3634b85, 0x25350e5c};
    constexpr int32_t levels[2][3] = {{2, 3, 1}, {3, 3, 2}};
    constexpr uint64_t models[2] = {0x6b13b6b43f959856, 0xfbf1dae41545b75d};
    constexpr int32_t values[2][3] = {{90, 100, 75}, {95, 93, 75}};
    for (int32_t i = 0; i < 2; i++) {
        uint8_t *const object = data.scripts + 0x100 + (i * 0xa0);
        uint8_t *const record = recordIn(i);
        set(data.scripts + 0x80 + (i * 8) + 4, names[i]); /* the name alone, which is not an object */
        set(object + 0xc, names[i]);
        set(object + 0x14, persons[i]);
        set(object + 0x50, at(record - 8));
        set(object + 0x60, clockNow);
        set(record, names[i]);
        for (int32_t k = 0; k < 3; k++) {
            set(record + 0x14 + (k * 12), levels[i][k]);
        }
        set(record + 0x24, 28);
        set(record + 0x30, 91);
        times[i] = addList(record + 0x68, 0x2000 + (i * 0x800),
                           {{clockNow + hour, 1}, {clockNow + (40 * hour), 0}, {clockNow - 5, 9}, {clockNow + 900, 3}});
        amounts[i] = addList(record + 0x58, 0x2200 + (i * 0x800), {{clockNow - 9, 10}, {clockNow - 8, 18}});

        uint8_t *const block = data.blocks + (i * 0x6b8);
        set(block + 0x8, at(data.bodies[i]));
        set(data.bodies[i] + 0x20, at(data.kinds[i]));
        set(data.kinds[i] + 0x60, models[i]);
        for (int32_t k = 0; k < 3; k++) {
            for (int32_t copy = 0; copy < 2; copy++) {
                uint8_t *const stat = data.stats[i][k][copy];
                set(block + (copy == 0 ? 0x30 : 0x120) + (k * 8), at(stat));
                set(stat + 0x8, at(block));
                set(stat + 0x28, 100);
                set(stat + 0x18, values[i][k]);
                set(stat + 0x2c, values[i][k]);
                set(stat + 0x30, values[i][k]);
                set(stat + 0x34, values[i][k] + 1);
            }
        }
    }
    set(data.manager, at(data.blocks));
    set<uint32_t>(data.manager + 0x8, 0x6b8);
    set(data.bond + 0x17c, 70);
    set(data.bond + 0x188, 100);
    set<uint32_t>(data.bond + 0x148, 2);
    set(data.bond + 0x150, at(data.profiles[0]));
    std::memset(data.profiles[0], 0x80, 16);
    std::memset(data.profiles[1], 0x80, 16);
    addPerson(0, 3, 0x2fe5af54, -26.0F, 0);
    addPerson(1, 15, 0x257e5bac, -100.0F, 3);
    data.scriptStart = at(data.scripts);
    data.managerAt = at(data.manager);
    data.bondAt = at(data.bond);
}

void begin(const char *settings = nullptr) {
    fill();
    test::start(settings);
    test::put(values::entityArchetype, 0x20);
    test::put(values::archetypeModel, 0x60);
    test::put(menu::addresses::scriptMemory, &data.scriptStart);
    test::put(menu::addresses::scriptMemorySize, &data.scriptSize);
    test::put(menu::addresses::personStats, &data.managerAt);
    test::put(menu::addresses::relationship, &data.bondAt);
    static uint8_t noMission;
    test::put(menu::addresses::missionFlag, &noMission);
    test::frames(70); /* it looks for the records only now and then */
}

} // namespace

TEST(readsWhatTheConsoleHad) {
    begin();
    const AppRecord lucia = AppRecord::of(Who::Lucia);
    const AppRecord jason = AppRecord::of(Who::Jason);
    CHECK_EQUAL(lucia.level(Skill::Strength), 3);
    CHECK_EQUAL(lucia.level(Skill::Stamina), 4);
    CHECK_EQUAL(lucia.level(Skill::Focus), 2);
    CHECK_EQUAL(jason.level(Skill::Strength), 4);
    CHECK_EQUAL(jason.level(Skill::Focus), 3);
    CHECK_EQUAL(fitness::bodyOf(Who::Lucia, Skill::Strength), 90);
    CHECK_EQUAL(fitness::bodyOf(Who::Jason, Skill::Stamina), 93);
    CHECK_EQUAL(fitness::relationship(), 70);
}

TEST(setsTheCriminalProfile) {
    begin();
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Hardened);
    CHECK(fitness::profileOf(Who::Jason) == Profile::Irredeemable);
    const Memory before = data;
    CHECK(!fitness::setProfile(Who::Jason, Profile::Irredeemable));
    CHECK(!fitness::setProfile(Who::Jason, Profile::Unknown));
    CHECK_EQUAL(std::memcmp(&before, &data, sizeof data), 0);

    CHECK(fitness::setProfile(Who::Jason, Profile::Professional));
    CHECK(fitness::profileOf(Who::Jason) == Profile::Professional);
    CHECK_EQUAL(numberAt(personIn(1, 15) + 0x150), 0);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Hardened);
    for (const Profile wanted : {Profile::Psycho, Profile::Violent, Profile::Hardened, Profile::Professional}) {
        CHECK(fitness::setProfile(Who::Lucia, wanted));
        CHECK(fitness::profileOf(Who::Lucia) == wanted);
    }
    Memory expected = before; /* nothing else has changed */
    set(expected.profiles[0] + 0x10 + (3 * 0x170) + 0x14c, 0.0F);
    set(expected.profiles[1] + 0x10 + (15 * 0x170) + 0x14c, 0.0F);
    set(expected.profiles[1] + 0x10 + (15 * 0x170) + 0x150, 0);
    CHECK_EQUAL(std::memcmp(&expected, &data, sizeof data), 0);
}

TEST(leavesAStrangeProfileAlone) {
    const auto isLeftAlone = [] {
        const Memory before = data;
        const bool isUnknown = fitness::profileOf(Who::Lucia) == Profile::Unknown;
        return isUnknown && !fitness::setProfile(Who::Lucia, Profile::Violent) && std::memcmp(&before, &data, sizeof data) == 0;
    };
    begin();
    set(personIn(0, 3) + 0x14c, 5000.0F);
    CHECK(isLeftAlone());
    set(personIn(0, 3) + 0x14c, __builtin_nanf(""));
    CHECK(isLeftAlone());
    begin();
    set(personIn(0, 3) + 0x150, 77);
    CHECK(isLeftAlone());
    begin();
    data.profiles[0][3] = 0x80; /* not used any more */
    CHECK(isLeftAlone());
    for (const uint32_t count : {0U, 3U, 128U, 0xffffffffU}) {
        begin();
        set(data.bond + 0x148, count);
        CHECK(isLeftAlone());
    }
    begin();
    set<uint64_t>(data.bond + 0x150, 0);
    CHECK(isLeftAlone());
    begin();
    set<uint64_t>(data.bond + 0x150, 0x1234567);
    CHECK(isLeftAlone());
    data.bondAt = 0;
    CHECK(isLeftAlone());
}

TEST(thePageChangesTheCriminalProfile) {
    begin();
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::select("Criminal profile"));
    CHECK(test::shows(">Hardened<"));
    test::press(buttons::padRight);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Hardened); /* not before Cross */
    test::press(buttons::cross);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Hardened); /* the first press only asks */
    test::press(buttons::cross);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Violent);
    CHECK(fitness::profileOf(Who::Jason) == Profile::Irredeemable);
}

TEST(theLockHoldsTheCriminalProfile) {
    begin();
    test::frames(700); /* the wait after loading */
    uint8_t *const score = personIn(0, 3) + 0x14c;
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::choose("Lock the criminal profile"));
    test::frames(70);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Hardened);
    CHECK(fitness::profileOf(Who::Jason) == Profile::Irredeemable); /* left as it was */

    set(score, -90.0F); /* a crime */
    set(personIn(0, 3) + 0x150, 3);
    test::frames(70);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Hardened);

    set(score, 0.0F); /* what is better stays */
    test::frames(70);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Professional);

    CHECK(test::select("Criminal profile")); /* a worse one, but chosen */
    test::press(buttons::padRight);
    test::press(buttons::padRight);
    test::press(buttons::cross);
    test::press(buttons::cross);
    const Profile chosen = fitness::profileOf(Who::Lucia);
    CHECK(chosen > Profile::Hardened && chosen < Profile::Irredeemable);
    test::frames(70);
    CHECK(fitness::profileOf(Who::Lucia) == chosen);

    CHECK(test::choose("Lock the criminal profile"));
    set(score, -90.0F);
    test::frames(70);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Psycho);
}

TEST(theLockLeavesAnotherSaveAlone) {
    begin("fitness_keeps_profile=1\nfitness_profiles=000002000000\n"); /* from an older version */
    CHECK(fitness::setProfile(Who::Lucia, Profile::Violent)); /* comes late */
    test::frames(900);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Violent);
    test::game.loading = 1;
    test::frames(5);
    test::game.loading = 0;
    test::frames(70);
    CHECK(fitness::setProfile(Who::Lucia, Profile::Psycho)); /* the other save, which comes late */
    test::frames(900);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Psycho);
}

TEST(aLevelStartsItsWeeksAgain) {
    begin();
    const AppRecord lucia = AppRecord::of(Who::Lucia);
    CHECK(lucia.setLevel(Skill::Stamina, 2));
    CHECK_EQUAL(numberAt(recordIn(0) + 0x20), 1);
    CHECK_EQUAL(numberAt(recordIn(0) + 0x24), 0);
    CHECK_EQUAL(numberAt(amounts[0] + 4), 0);
    CHECK_EQUAL(numberAt(amounts[0] + 12), 0);
    CHECK_EQUAL(numberAt(amounts[0]), clockNow - 9);
    CHECK(lucia.setLevel(Skill::Focus, 4));
    CHECK_EQUAL(numberAt(recordIn(0) + 0x30), 91); /* counted in another way */
    CHECK(!lucia.setLevel(Skill::Focus, 5));
    CHECK(!lucia.setLevel(Skill::Focus, 0));
    CHECK_EQUAL(numberAt(recordIn(1) + 0x20), 3);
    CHECK_EQUAL(numberAt(amounts[1] + 4), 10);
}

TEST(theThirdWeekRaisesTheLevel) {
    begin();
    const AppRecord lucia = AppRecord::of(Who::Lucia);
    CHECK(lucia.finishWeek(Skill::Strength));
    CHECK(lucia.finishWeek(Skill::Strength));
    CHECK_EQUAL(lucia.weeks(Skill::Strength), 2);
    CHECK_EQUAL(lucia.level(Skill::Strength), 3);
    CHECK(lucia.finishWeek(Skill::Strength));
    CHECK_EQUAL(lucia.level(Skill::Strength), 4);
    CHECK_EQUAL(lucia.weeks(Skill::Strength), 0);
    for (int32_t i = 0; i < 5; i++) {
        CHECK(lucia.finishWeek(Skill::Strength));
    }
    CHECK_EQUAL(lucia.level(Skill::Strength), 4);
    CHECK_EQUAL(lucia.weeks(Skill::Strength), 3);
    CHECK(!lucia.finishWeek(Skill::Focus));
}

TEST(theGameRaisesAPreparedLevel) {
    begin();
    uint8_t *const record = recordIn(0);
    uint8_t *const strength = addList(record + 0x50, 0x2400, {});
    uint8_t *const focus = addList(record + 0x60, 0x2600, std::vector<std::pair<int32_t, int32_t>>(11, {5, 8}));
    set(record + 0x30, 88);
    const AppRecord lucia = AppRecord::of(Who::Lucia);
    for (int32_t i = 0; i < 2; i++) { /* the second time changes nothing */
        CHECK(lucia.prepareLevel(Skill::Strength));
        CHECK_EQUAL(lucia.level(Skill::Strength), 3); /* left to the game */
        CHECK_EQUAL(lucia.weeks(Skill::Strength), 2);
        CHECK_EQUAL(numberAt(record + 0x18), 200);
        CHECK_EQUAL(numberAt(data.scripts + 0x2410), 1);
        CHECK_EQUAL(numberAt(strength), clockNow);
        CHECK_EQUAL(numberAt(strength + 4), 200);

        CHECK(lucia.prepareLevel(Skill::Focus)); /* its list is full */
        CHECK_EQUAL(lucia.level(Skill::Focus), 2);
        CHECK_EQUAL(numberAt(record + 0x30), 300);
        CHECK_EQUAL(numberAt(data.scripts + 0x2610), 11);
        CHECK_EQUAL(numberAt(focus + 84), 8 + 212);
    }
    const Memory before = data;
    CHECK(!lucia.prepareLevel(Skill::Stamina)); /* at the top */
    CHECK(!AppRecord::of(Who::Jason).prepareLevel(Skill::Focus)); /* no list */
    CHECK_EQUAL(std::memcmp(&before, &data, sizeof data), 0);

    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::choose("Fitness app"));
    CHECK(test::choose("Next training levels up"));
    CHECK(test::game.help.find("strength, focus") != std::string::npos);
    CHECK_EQUAL(numberAt(times[0] + 24), clockNow - 60); /* no break before it */
}

TEST(theSwitchesChangeOnlyTheirTimes) {
    begin("fitness_keeps_training=1\nfitness_no_breaks=1\n");
    test::frames(70);
    for (const uint8_t *const list : times) {
        CHECK_EQUAL(numberAt(list), clockNow + (24 * hour));
        CHECK_EQUAL(numberAt(list + 8), clockNow + (40 * hour));
        CHECK_EQUAL(numberAt(list + 16), clockNow - 5);
        CHECK_EQUAL(numberAt(list + 24), clockNow - 60);
    }
}

TEST(findsThePersonByTheModel) {
    begin();
    std::swap(data.kinds[0], data.kinds[1]);
    CHECK_EQUAL(fitness::bodyOf(Who::Lucia, Skill::Strength), 95);
    set<uint64_t>(data.kinds[1] + 0x60, 5); /* who looks like somebody else is the one that is left */
    CHECK_EQUAL(fitness::bodyOf(Who::Lucia, Skill::Strength), 95);
    CHECK_EQUAL(fitness::bodyOf(Who::Jason, Skill::Strength), 90);
    set<uint64_t>(data.kinds[0] + 0x60, 5);
    CHECK_EQUAL(fitness::bodyOf(Who::Lucia, Skill::Strength), -1);
    CHECK(!fitness::setBody(Who::Lucia, Skill::Strength, 100));
}

TEST(setsABodyInBothPlaces) {
    begin();
    CHECK(fitness::setBody(Who::Jason, Skill::Focus, 80));
    for (const auto &stat : data.stats[1][2]) {
        CHECK_EQUAL(numberAt(stat + 0x18), 80);
        CHECK_EQUAL(numberAt(stat + 0x2c), 80);
        CHECK_EQUAL(numberAt(stat + 0x30), 80);
        CHECK_EQUAL(numberAt(stat + 0x34), 81);
    }
    CHECK(fitness::setBody(Who::Jason, Skill::Focus, 100));
    CHECK_EQUAL(numberAt(data.stats[1][2][0] + 0x34), 100);
    CHECK_EQUAL(numberAt(data.stats[0][2][0] + 0x18), 75);
    CHECK(!fitness::setBody(Who::Jason, Skill::Focus, 101));
}

TEST(theStoryCanHoldTheRelationship) {
    begin();
    CHECK(fitness::setRelationship(100));
    CHECK_EQUAL(numberAt(data.bond + 0x17c), 100);
    data.bond[0x191] = 1;
    CHECK(!fitness::setRelationship(20));
    CHECK_EQUAL(numberAt(data.bond + 0x17c), 100);
}

TEST(leavesUnexpectedMemoryAlone) {
    begin();
    set(recordIn(0) + 0x14, 9);
    set(data.stats[0][0][1] + 0x28, 6);
    set(data.bond + 0x188, 700);
    set(data.scripts + 0x2000 + 0x800 + 0x10, 500U); /* more times than there is room for */
    const Memory before = data;
    CHECK(!AppRecord::of(Who::Lucia));
    CHECK(!AppRecord::of(Who::Lucia).setLevel(Skill::Strength, 1));
    CHECK(!fitness::setBody(Who::Lucia, Skill::Strength, 10));
    CHECK(!fitness::setRelationship(5));
    AppRecord::of(Who::Jason).endBreaks();
    AppRecord::of(Who::Jason).keepTrainingOpen();
    CHECK_EQUAL(std::memcmp(&before, &data, sizeof data), 0);

    data.scriptSize = 0x100000000;
    CHECK(!AppRecord::of(Who::Jason));
    data.scriptStart = 0;
    data.managerAt = 0;
    data.bondAt = 0;
    CHECK(!AppRecord::of(Who::Jason));
    CHECK_EQUAL(fitness::bodyOf(Who::Jason, Skill::Focus), -1);
    CHECK_EQUAL(fitness::relationship(), -1);
}

TEST(findsARecordThatMoved) {
    begin();
    CHECK(AppRecord::of(Who::Jason));
    std::memmove(data.scripts + 0x300, data.scripts + 0x1a0, 0xa0);
    std::memset(data.scripts + 0x1a0, 0, 0xa0);
    test::frames(70);
    CHECK_EQUAL(AppRecord::of(Who::Jason).level(Skill::Focus), 3);
}

TEST(thePageShowsAndChangesThem) {
    begin();
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::shows(">70%<"));
    CHECK(test::select("Relationship"));
    test::press(buttons::padRight);
    CHECK_EQUAL(fitness::relationship(), 70); /* not before Cross */
    test::press(buttons::cross);
    CHECK_EQUAL(fitness::relationship(), 70); /* the first press only asks */
    test::press(buttons::cross);
    CHECK_EQUAL(fitness::relationship(), 75);
    CHECK(test::choose("Fitness app"));
    CHECK(test::select("Focus level"));
    CHECK(test::shows(">Level 2<"));
    test::press(buttons::padRight);
    test::press(buttons::cross);
    test::frames(140); /* Jason's is somewhere else than in the last test, and it looks for it only now and then */
    CHECK_EQUAL(AppRecord::of(Who::Lucia).level(Skill::Focus), 3);
    CHECK_EQUAL(AppRecord::of(Who::Jason).level(Skill::Focus), 3);

    test::press(buttons::circle);
    CHECK(test::choose("Max out Lucia and Jason"));
    test::press(buttons::cross);
    for (const Who who : {Who::Lucia, Who::Jason}) {
        for (const Skill skill : {Skill::Strength, Skill::Stamina, Skill::Focus}) {
            CHECK_EQUAL(AppRecord::of(who).level(skill), 4);
            CHECK_EQUAL(fitness::bodyOf(who, skill), 100);
        }
    }
}

namespace {

/* The game's own numbers, as after a load or some time. */
void gameSetsBodies(int32_t value) {
    for (const Who who : {Who::Lucia, Who::Jason}) {
        for (const Skill skill : {Skill::Strength, Skill::Stamina, Skill::Focus}) {
            CHECK(fitness::setBody(who, skill, value));
        }
    }
}

} // namespace

TEST(aBodyStaysAsItWasSet) {
    begin();
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::choose("Strength, stamina and focus"));
    CHECK(test::select("Strength"));
    test::press(buttons::padRight);
    test::press(buttons::cross);
    CHECK_EQUAL(fitness::bodyOf(Who::Lucia, Skill::Strength), 95);
    gameSetsBodies(40);
    test::frames(40);
    CHECK_EQUAL(fitness::bodyOf(Who::Lucia, Skill::Strength), 95);
    CHECK_EQUAL(numberAt(data.stats[0][0][1] + 0x18), 95);
    CHECK_EQUAL(fitness::bodyOf(Who::Lucia, Skill::Focus), 40); /* not set by the user */
    CHECK_EQUAL(fitness::bodyOf(Who::Jason, Skill::Strength), 40);

    CHECK(test::choose("Leave them to the game again"));
    gameSetsBodies(40);
    test::frames(40);
    CHECK_EQUAL(fitness::bodyOf(Who::Lucia, Skill::Strength), 40);
}

TEST(aBodyIsNotKeptInAnotherSave) {
    begin();
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::choose("Max out Lucia and Jason"));
    test::press(buttons::cross);
    test::game.loading = 1;
    test::frames(5);
    gameSetsBodies(40);
    test::game.loading = 0;
    test::frames(70);
    CHECK_EQUAL(fitness::bodyOf(Who::Lucia, Skill::Strength), 40);
}

TEST(aBodyIsOnlyKeptWhenWanted) {
    begin("fitness_keeps_body=0\n");
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::choose("Max out Lucia and Jason"));
    test::press(buttons::cross);
    CHECK_EQUAL(fitness::bodyOf(Who::Jason, Skill::Focus), 100);
    gameSetsBodies(40);
    test::frames(40);
    CHECK_EQUAL(fitness::bodyOf(Who::Jason, Skill::Focus), 40);
}

TEST(theGameIsToldOfALevel) {
    using Told = test::Recorded<menu::natives::fitnessLevelChanged>;
    begin();
    Told::use();
    CHECK(AppRecord::of(Who::Jason).setLevel(Skill::Focus, 4));
    CHECK_EQUAL(Told::count, 1);
    CHECK_EQUAL(static_cast<uint32_t>(Told::args[0].u), 0x25350e5cU);
    CHECK_EQUAL(static_cast<uint32_t>(Told::args[1].u), 0xe391e9e5U);
    CHECK_EQUAL(Told::args[2].i, 3);
    CHECK(AppRecord::of(Who::Jason).setLevel(Skill::Focus, 4)); /* it is that already */
    CHECK_EQUAL(Told::count, 1);
}

namespace {

struct Kept {
    uint32_t character;
    int32_t attribute;
    int32_t value;
};
std::vector<Kept> kept;
std::vector<std::pair<uint32_t, int32_t>> statistics;

} // namespace

TEST(aBodyIsKeptInTheStatisticsToo) {
    begin();
    CHECK(!fitness::keepBody(Who::Lucia, Skill::Focus, 80)); /* a game without those natives */
    kept.clear();
    statistics.clear();
    test::put(
        menu::natives::characterSetAttribute, +[](NativeContext *context) {
            kept.push_back({static_cast<uint32_t>(context->args[0].u), static_cast<int32_t>(context->args[1].i),
                            static_cast<int32_t>(context->args[2].i)});
        });
    test::put(
        menu::natives::statSet, +[](NativeContext *context) {
            const auto *const name = static_cast<const uint32_t *>(context->args[0].p);
            CHECK_EQUAL(name[2], 0xb3634b85U);
            CHECK_EQUAL(name[3], 0xffffffffU);
            statistics.emplace_back(name[1], static_cast<int32_t>(context->args[1].i));
        });
    CHECK(fitness::keepBody(Who::Lucia, Skill::Stamina, 65));
    CHECK_EQUAL(kept.size(), 2U);
    CHECK_EQUAL(kept[0].character, 0x2fe5af54U);
    CHECK_EQUAL(kept[0].attribute, 1);
    CHECK_EQUAL(kept[1].attribute, 31);
    CHECK_EQUAL(kept[1].value, 65);
    CHECK_EQUAL(statistics.size(), 2U);
    CHECK_EQUAL(statistics[0].first, 0xbce54899U);
    CHECK(fitness::keepBody(Who::Lucia, Skill::Focus, 80)); /* focus and the stamina in fights */
    CHECK_EQUAL(kept.size(), 6U);
    CHECK_EQUAL(kept[4].attribute, 3);
    CHECK_EQUAL(statistics.back().first, 0x3fcf821aU);
}

TEST(theRelationshipChangesInTheGamesWay) {
    begin();
    CHECK(!fitness::changeRelationship(90)); /* a game without those natives */
    set(data.bond + 0x188, 80);
    data.bond[0x191] = 1;
    test::put(
        menu::natives::relationshipSetMax, +[](NativeContext *context) { set(data.bond + 0x188, static_cast<int32_t>(context->args[0].i)); });
    test::put(
        menu::natives::relationshipSetMin, +[](NativeContext *context) { set(data.bond + 0x18c, static_cast<int32_t>(context->args[0].i)); });
    test::put(
        menu::natives::relationshipSetPoints, +[](NativeContext *context) {
            CHECK_EQUAL(data.bond[0x191], 0);
            CHECK(context->args[0].i <= numberAt(data.bond + 0x188));
            set(data.bond + 0x17c, static_cast<int32_t>(context->args[0].i));
        });
    using Tier = test::Recorded<menu::natives::relationshipSetTier>;
    Tier::use();
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::select("Relationship"));
    for (int32_t i = 0; i < 6; i++) {
        test::press(buttons::padRight);
    }
    test::press(buttons::cross);
    test::press(buttons::cross);
    CHECK_EQUAL(fitness::relationship(), 100);
    CHECK_EQUAL(numberAt(data.bond + 0x188), 80); /* the story's own again */
    CHECK_EQUAL(data.bond[0x191], 1);
    test::frames(15);
    CHECK_EQUAL(Tier::count, 1);
    CHECK_EQUAL(Tier::args[0].i, 3);
    CHECK_EQUAL(data.bond[0x191], 1);
}

/* --- The fifth level of Lucia's strength ----------------------------------------------------------- */

TEST(onlyLuciaHasAFifthLevelOfStrength) {
    begin();
    set(recordIn(0) + 0x14, 4);
    const AppRecord lucia = AppRecord::of(Who::Lucia);
    CHECK_EQUAL(lucia.level(Skill::Strength), 5);
    CHECK(!lucia.setLevel(Skill::Stamina, 5));
    CHECK(!AppRecord::of(Who::Jason).setLevel(Skill::Strength, 5));

    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::choose("Fitness app"));
    CHECK(test::shows(">Level 5<"));
    test::press(buttons::circle);
    CHECK(test::choose("Max out Lucia and Jason"));
    test::press(buttons::cross);
    CHECK_EQUAL(lucia.level(Skill::Strength), 5); /* not taken away */
    CHECK_EQUAL(AppRecord::of(Who::Jason).level(Skill::Strength), 4);

    CHECK(test::choose("Fitness app"));
    CHECK(test::select("Strength level"));
    test::press(buttons::padLeft);
    test::press(buttons::cross);
    CHECK_EQUAL(lucia.level(Skill::Strength), 4);
    test::press(buttons::padRight);
    test::press(buttons::cross);
    CHECK_EQUAL(lucia.level(Skill::Strength), 5);

    CHECK(test::select("Person"));
    test::press(buttons::padRight);
    CHECK(!test::shows(">Level 5<"));
    CHECK(test::select("Strength level"));
    for (int32_t i = 0; i < 6; i++) {
        test::press(buttons::padRight);
        test::press(buttons::cross);
        CHECK(AppRecord::of(Who::Jason).level(Skill::Strength) <= 4);
    }

    set(recordIn(1) + 0x14, 4); /* not one that the game has */
    CHECK(!AppRecord::of(Who::Jason));
}

/* --- What the game asks for ------------------------------------------------------------------------- */

namespace {

struct Rules {
    int32_t unknown[2];
    int32_t points;
    int32_t hours;
};
Rules rules;

/* All levels of all skills ask for the same. */
void useRules(int32_t points, int32_t hours) {
    rules = {.unknown = {}, .points = points, .hours = hours};
    test::put(
        menu::natives::fitnessLevel, +[](NativeContext *context) {
            CHECK(static_cast<uint32_t>(context->args[0].u) == 0xd058819fU || static_cast<uint32_t>(context->args[0].u) == 0x072b3ff4U);
            *static_cast<bool *>(const_cast<void *>(context->args[3].p)) = context->args[2].i < 5;
            context->result[0].u = at(reinterpret_cast<const uint8_t *>(&rules));
        });
}

} // namespace

TEST(theTrainingTimeIsFilled) {
    begin();
    useRules(60, 72);
    const AppRecord lucia = AppRecord::of(Who::Lucia);
    CHECK_EQUAL(lucia.timeLeft(Skill::Strength), hour);
    CHECK_EQUAL(lucia.timeLeft(Skill::Stamina), 40 * hour);
    CHECK_EQUAL(lucia.fullTime(Skill::Strength), 72 * hour);
    CHECK_EQUAL(lucia.fullTime(Skill::Focus), 0);
    CHECK(!lucia.fillTime(Skill::Focus));

    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::choose("Fitness app"));
    CHECK(test::select("Strength time left"));
    CHECK(test::shows(">1 of 72 h<"));
    CHECK(test::choose("Fill the training time"));
    CHECK_EQUAL(numberAt(times[0]), clockNow + (72 * hour));
    CHECK_EQUAL(numberAt(times[0] + 8), clockNow + (72 * hour));
    CHECK_EQUAL(numberAt(times[0] + 16), clockNow - 5);
    CHECK_EQUAL(numberAt(times[0] + 24), clockNow + 900);
    CHECK_EQUAL(numberAt(times[1]), clockNow + hour);
    CHECK_EQUAL(lucia.weeks(Skill::Strength), 0);

    set(times[0], clockNow - 50); /* it ran out */
    CHECK_EQUAL(lucia.timeLeft(Skill::Strength), 0);
    CHECK(test::choose("Finish this week's training"));
    CHECK_EQUAL(numberAt(times[0]), clockNow + (72 * hour));
    CHECK_EQUAL(lucia.weeks(Skill::Strength), 1);
}

TEST(aMissingTrainingTimeIsAdded) {
    begin();
    useRules(60, 48);
    uint8_t *const list = addList(recordIn(0) + 0x68, 0x2000, {{clockNow - 5, 9}});
    const AppRecord lucia = AppRecord::of(Who::Lucia);
    CHECK_EQUAL(lucia.timeLeft(Skill::Stamina), 0);
    CHECK(lucia.fillTime(Skill::Stamina));
    CHECK_EQUAL(numberAt(data.scripts + 0x2010), 2);
    CHECK_EQUAL(numberAt(list + 8), clockNow + (48 * hour));
    CHECK_EQUAL(numberAt(list + 12), 0);
    addList(recordIn(0) + 0x68, 0x2000, std::vector<std::pair<int32_t, int32_t>>(11, {5, 9}));
    const Memory before = data;
    CHECK(!lucia.fillTime(Skill::Strength)); /* no room */
    CHECK_EQUAL(std::memcmp(&before, &data, sizeof data), 0);
}

TEST(strangeRulesAreNotUsed) {
    begin();
    const AppRecord lucia = AppRecord::of(Who::Lucia);
    CHECK_EQUAL(lucia.fullTime(Skill::Strength), 24 * hour); /* a game without the native */
    useRules(-4, 1'000'000);
    CHECK_EQUAL(lucia.fullTime(Skill::Strength), 24 * hour);
    addList(recordIn(0) + 0x50, 0x2400, {});
    CHECK(lucia.prepareLevel(Skill::Strength));
    CHECK_EQUAL(lucia.points(Skill::Strength), 200);
    begin();
    useRules(60, 72);
    addList(recordIn(0) + 0x50, 0x2400, {});
    CHECK(AppRecord::of(Who::Lucia).prepareLevel(Skill::Strength));
    CHECK_EQUAL(AppRecord::of(Who::Lucia).points(Skill::Strength), 60);
}

/* --- The criminal profile in the way of the game ---------------------------------------------------- */

namespace {

bool isDeaf;    /* the game does not do what it is asked */
int32_t resets; /* of the state */
std::vector<uint32_t> reasons;

uint8_t *placeOf(const NativeContext *context) {
    return static_cast<uint32_t>(context->args[0].u) == 0x2fe5af54U ? personIn(0, 3) : personIn(1, 15);
}

void useProfileNatives() {
    isDeaf = false;
    resets = 0;
    reasons.clear();
    test::put(addresses::objectNumber, +[](uint32_t *number) { *number = 9; }); /* a script runs */
    test::put(
        menu::natives::profileAdd, +[](NativeContext *context) {
            reasons.push_back(static_cast<uint32_t>(context->args[1].u));
            if (isDeaf) {
                return;
            }
            float score = 0.0F; /* to the end of the next step, as in the game */
            std::memcpy(&score, placeOf(context) + 0x14c, sizeof score);
            const float down = score > -11.0F ? -25.0F : score > -41.0F ? -55.0F : reasons.back() == 0x5bf31c91 ? -70.0F : -85.0F;
            const float up = score <= -71.0F ? -55.0F : score <= -41.0F ? -25.0F : 0.0F;
            set(placeOf(context) + 0x14c, reasons.back() == 0xa03e7082 ? up : down);
        });
    test::put(menu::natives::profileState, +[](NativeContext *context) { context->result[0].i = numberAt(placeOf(context) + 0x150); });
    test::put(
        menu::natives::profileSetState, +[](NativeContext *context) {
            resets++;
            set(placeOf(context) + 0x150, static_cast<int32_t>(context->args[1].i));
        });
    test::put(
        menu::natives::profileSet, +[](NativeContext *context) {
            if (!isDeaf) {
                set(placeOf(context) + 0x14c, context->args[1].f);
            }
        });
}

} // namespace

TEST(theGameChangesTheCriminalProfileItself) {
    begin();
    CHECK(!fitness::changeProfile(Who::Lucia, Profile::Violent)); /* a game without those natives */
    useProfileNatives();
    CHECK(!fitness::changeProfile(Who::Lucia, Profile::Irredeemable));
    CHECK(fitness::changeProfile(Who::Lucia, Profile::Violent));
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Violent);
    CHECK_EQUAL(resets, 0);
    CHECK(reasons == std::vector<uint32_t>{0x5bf31c91});
    CHECK(fitness::changeProfile(Who::Jason, Profile::Hardened));
    CHECK(fitness::profileOf(Who::Jason) == Profile::Hardened);
    CHECK_EQUAL(resets, 1);
}

static void requestViolentProfile(bool lock = false) {
    begin(lock ? "fitness_keeps_profile=1\n" : nullptr);
    if (lock) {
        test::frames(700);
    }
    useProfileNatives();
    isDeaf = true;
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::select("Criminal profile"));
    test::press(buttons::padRight);
    test::press(buttons::cross);
    test::press(buttons::cross);
}

TEST(aProfileThatTheGameDoesNotChangeIsWritten) {
    requestViolentProfile();
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Hardened); /* it gets some time for it */
    test::frames(40);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Violent);
}

TEST(aFailedProfileWriteDoesNotReportSuccessOrChangeTheLock) {
    requestViolentProfile(true);
    data.profiles[0][3] = 0x80;
    test::frames(20);
    CHECK(test::game.help.find("Try again") != std::string::npos);
    data.profiles[0][3] = 0x12;
    CHECK(fitness::setProfile(Who::Lucia, Profile::Psycho));
    test::frames(70);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Hardened);
    for (int32_t i = 0; i < 25; i++) {
        test::game.clock += 200'000;
        test::frame();
    }
    CHECK(test::game.help.find("now has") == std::string::npos);
}

TEST(bothProfileChangesFinishWhenRequestedTogether) {
    requestViolentProfile();
    CHECK(fitness::setProfile(Who::Jason, Profile::Hardened));
    test::press(buttons::padUp); /* Now */
    test::press(buttons::padUp); /* Person */
    CHECK(test::select("Person"));
    test::frame(buttons::padRight);
    CHECK(test::select("Criminal profile"));
    test::frame(buttons::padRight);
    test::press(buttons::cross);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Hardened);
    test::press(buttons::cross);
    test::frames(20);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Violent);
    CHECK(fitness::profileOf(Who::Jason) == Profile::Violent);
}

TEST(aProfileMessageDoesNotFollowThePlayerToAnotherSave) {
    requestViolentProfile();
    test::frames(20);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Violent);
    test::game.loading = 1;
    test::frame();
    test::game.loading = 0;
    test::frames(40);
    for (int32_t i = 0; i < 25; i++) {
        test::game.clock += 200'000;
        test::frame();
    }
    CHECK(test::game.help.find("now has") == std::string::npos);
}

TEST(theGameHearsOfEachChangeOnce) {
    begin();
    useProfileNatives();
    constexpr Profile all[] = {Profile::Professional, Profile::Hardened, Profile::Violent, Profile::Psycho};
    for (const Profile from : all) {
        for (const Profile to : all) {
            CHECK(fitness::setProfile(Who::Lucia, from));
            reasons.clear();
            CHECK(fitness::changeProfile(Who::Lucia, to));
            CHECK(fitness::profileOf(Who::Lucia) == to);
            CHECK_EQUAL(reasons.size(), from == to ? 0U : 1U);
        }
    }
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::select("Criminal profile")); /* Psycho now */
    test::press(buttons::padLeft);
    test::press(buttons::cross);
    test::press(buttons::cross);
    CHECK(test::game.help.empty() || test::game.help.find("criminal profile") == std::string::npos);
    test::frames(20); /* the check comes first */
    for (int32_t i = 0; i < 30; i++) {
        CHECK(i > 15 || test::game.help.find("criminal profile") == std::string::npos); /* not within 3 seconds */
        test::game.clock += 200'000;
        test::frame();
    }
    CHECK_EQUAL(test::game.help, "Lucia now has the criminal profile Violent.");
}

TEST(theFreezeHoldsTheRelationship) {
    begin();
    test::frames(700); /* the wait after loading */
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::choose("Freeze the relationship"));
    test::frames(70);
    CHECK_EQUAL(fitness::relationship(), 70);
    for (const int32_t changed : {40, 95}) {
        set(data.bond + 0x17c, changed);
        test::frames(70);
        CHECK_EQUAL(fitness::relationship(), 70);
    }

    data.bond[0x190] = 1; /* a scene of the story */
    set(data.bond + 0x17c, 40);
    test::frames(70);
    CHECK_EQUAL(fitness::relationship(), 40);
    data.bond[0x190] = 0;
    test::frames(70);
    CHECK_EQUAL(fitness::relationship(), 70);

    set(data.bond + 0x188, 60); /* the most that the story allows */
    set(data.bond + 0x17c, 40);
    test::frames(70);
    CHECK_EQUAL(fitness::relationship(), 60);
    set(data.bond + 0x188, 100);
    test::frames(70);
    CHECK_EQUAL(fitness::relationship(), 70);

    CHECK(test::select("Relationship")); /* another one, chosen */
    test::press(buttons::padRight);
    test::press(buttons::cross);
    test::press(buttons::cross);
    test::frames(70);
    CHECK_EQUAL(fitness::relationship(), 75);
    set(data.bond + 0x17c, 40);
    test::frames(70);
    CHECK_EQUAL(fitness::relationship(), 75);

    CHECK(test::choose("Freeze the relationship"));
    set(data.bond + 0x17c, 40);
    test::frames(70);
    CHECK_EQUAL(fitness::relationship(), 40);
}

TEST(theFreezeLeavesAnotherSaveAlone) {
    begin();
    test::frames(700); /* the wait after loading */
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::choose("Freeze the relationship"));
    test::frames(70);
    CHECK_EQUAL(fitness::relationship(), 70);
    test::game.loading = 1;
    test::frames(5);
    test::game.loading = 0;
    test::frames(70);
    set(data.bond + 0x17c, 30); /* the other save, which comes late */
    test::frames(900);
    CHECK_EQUAL(fitness::relationship(), 30);
    set(data.bond + 0x17c, 50); /* frozen there */
    test::frames(70);
    CHECK_EQUAL(fitness::relationship(), 30);
}

TEST(theFreezeLeavesTheSaveAloneAfterARestart) {
    begin("fitness_keeps_relationship=1\nfitness_relationship=81\n"); /* the save has 70 */
    test::frames(70);
    set(data.bond + 0x17c, 40); /* comes late */
    test::frames(900);
    CHECK_EQUAL(fitness::relationship(), 40);
}

TEST(theFreezeWaitsWhenSwitchedOnRightAfterLoading) {
    begin();
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::choose("Freeze the relationship"));
    test::frames(70);
    set(data.bond + 0x17c, 40); /* comes late */
    test::frames(900);
    CHECK_EQUAL(fitness::relationship(), 40);
}

TEST(theFreezeStopsWhenTheGameRefuses) {
    begin("fitness_keeps_relationship=1\n");
    test::frames(700); /* the wait after loading */
    test::putRest(needs<fitness::relationshipNatives>);
    using Points = test::Recorded<menu::natives::relationshipSetPoints>;
    Points::use();
    test::frames(70);
    CHECK_EQUAL(Points::count, 0); /* nothing to change */
    set(data.bond + 0x17c, 40);
    test::frames(600);
    CHECK_EQUAL(Points::count, 5);
}

TEST(aMissionCanChangeAFrozenRelationship) {
    begin("fitness_keeps_relationship=1\n");
    test::frames(700); /* the wait after loading */
    static uint8_t mission;
    mission = 1;
    test::put(menu::addresses::missionFlag, &mission);
    set(data.bond + 0x17c, 40);
    test::frames(900);
    CHECK_EQUAL(fitness::relationship(), 40);
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::shows("Off"));
    static_cast<void>(test::choose("Freeze the relationship")); /* does nothing now */
    CHECK(test::shows("Paused for a mission"));

    mission = 0;
    test::frames(70);
    set(data.bond + 0x17c, 50); /* comes with the end of it */
    test::frames(900);
    CHECK_EQUAL(fitness::relationship(), 50);
    CHECK(!test::shows("Off"));
    CHECK(!test::shows("Paused for a mission"));
    CHECK(test::game.help.find("elationship") == std::string::npos); /* nothing on the screen */

    set(data.bond + 0x17c, 20); /* frozen again, at that */
    test::frames(70);
    CHECK_EQUAL(fitness::relationship(), 50);
}

TEST(theFreezeLeavesAMissionThatBeginsAlone) {
    begin("fitness_keeps_relationship=1\n");
    test::frames(700); /* the wait after loading */
    static uint8_t mission;
    mission = 0;
    test::put(menu::addresses::missionFlag, &mission);
    test::putRest(needs<fitness::relationshipNatives>);
    using Points = test::Recorded<menu::natives::relationshipSetPoints>;
    using Tier = test::Recorded<menu::natives::relationshipSetTier>;
    Points::use();
    Tier::use();
    set(data.bond + 0x17c, 40);
    for (int32_t i = 0; i < 70 && Points::count == 0; i++) {
        test::frame();
    }
    CHECK_EQUAL(Points::count, 1);
    mission = 1; /* before the second step */
    test::frames(600);
    CHECK_EQUAL(Points::count, 1);
    CHECK_EQUAL(Tier::count, 0);
}

TEST(theFreezeNeedsTheMissionFlag) {
    begin("fitness_keeps_relationship=1\n");
    test::frames(700); /* the wait after loading */
    test::remove(menu::addresses::missionFlag);
    set(data.bond + 0x17c, 40);
    test::frames(200);
    CHECK_EQUAL(fitness::relationship(), 40);
}

/* --- The second press ----------------------------------------------------------------------------- */

TEST(maxingOutAsksFirst) {
    begin();
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    const Memory before = data;
    CHECK(test::choose("Max out Lucia and Jason"));
    CHECK_EQUAL(std::memcmp(&before, &data, sizeof data), 0);
    test::frames(400); /* too late, so it asks again */
    test::press(buttons::cross);
    CHECK_EQUAL(std::memcmp(&before, &data, sizeof data), 0);
    test::press(buttons::cross);
    CHECK_EQUAL(AppRecord::of(Who::Lucia).level(Skill::Focus), 4);
}

TEST(anotherRelationshipAsksAgain) {
    begin();
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::select("Relationship"));
    test::press(buttons::padRight);
    test::press(buttons::cross);
    CHECK(test::game.help.find("again for 75%") != std::string::npos);
    test::press(buttons::padRight);
    test::press(buttons::cross);
    CHECK_EQUAL(fitness::relationship(), 70);
    CHECK(test::game.help.find("again for 80%") != std::string::npos);
    test::press(buttons::cross);
    CHECK_EQUAL(fitness::relationship(), 80);
}

TEST(anotherProfileOrPersonAsksAgain) {
    begin();
    CHECK(fitness::setProfile(Who::Jason, Profile::Hardened)); /* the same row for both */
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::select("Criminal profile"));
    test::press(buttons::cross);
    test::press(buttons::padRight);
    test::press(buttons::cross);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Hardened);
    CHECK(test::game.help.find("make Lucia Violent") != std::string::npos);

    CHECK(test::select("Person"));
    test::press(buttons::padRight);
    CHECK(test::select("Criminal profile"));
    test::press(buttons::padRight);
    test::press(buttons::cross);
    CHECK(fitness::profileOf(Who::Jason) == Profile::Hardened);
    CHECK(test::game.help.find("make Jason Violent") != std::string::npos);
    test::press(buttons::cross);
    CHECK(fitness::profileOf(Who::Jason) == Profile::Violent);
    CHECK(fitness::profileOf(Who::Lucia) == Profile::Hardened);
}

TEST(showsHowFullAndRestedTheyAre) {
    begin();
    set(times[0] + (2 * 8), clockNow - (14 * hour)); /* the last meal, half of 28 hours ago */
    set(times[0] + (3 * 8), clockNow - (12 * hour));
    set(times[0] + (3 * 8) + 4, 8); /* the last sleep, a quarter of 48 hours ago */
    set(times[1] + (2 * 8), clockNow - (300 * hour));
    using fitness::Need;
    CHECK_EQUAL(AppRecord::of(Who::Lucia).left(Need::Food), 50);
    CHECK_EQUAL(AppRecord::of(Who::Lucia).left(Need::Sleep), 75);
    CHECK_EQUAL(AppRecord::of(Who::Jason).left(Need::Food), 0);
    CHECK_EQUAL(AppRecord::of(Who::Jason).left(Need::Sleep), -1); /* the list does not have it */
    set(times[0] + (2 * 8), clockNow + hour); /* the clock went back */
    CHECK_EQUAL(AppRecord::of(Who::Lucia).left(Need::Food), 100);
    set(times[0] + (2 * 8), clockNow - (14 * hour));
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::select("How full they are"));
    CHECK(test::shows("Lucia 50%, Jason 0%"));
    CHECK(test::shows("Lucia 75%, Jason -"));
}

TEST(neverHungryAndNeverTiredKeepThemFull) {
    begin();
    set(times[0] + (2 * 8), clockNow - (20 * hour));
    set(times[0] + (3 * 8), clockNow - (40 * hour));
    set(times[0] + (3 * 8) + 4, 8);
    const Memory before = data;
    test::frames(70);
    CHECK_EQUAL(std::memcmp(&before, &data, sizeof data), 0); /* both are off at first */
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("Fitness and relationship"));
    CHECK(test::choose("Never hungry"));
    test::frames(70);
    Memory expected = before; /* only the meals */
    const auto inExpected = [&expected](const uint8_t *place) { return expected.scripts + (place - data.scripts); };
    set(inExpected(times[0] + (2 * 8)), clockNow);
    set(inExpected(times[1] + (2 * 8)), clockNow);
    CHECK_EQUAL(std::memcmp(&expected, &data, sizeof data), 0);
    CHECK(test::choose("Never tired"));
    test::frames(70);
    set(inExpected(times[0] + (3 * 8)), clockNow);
    CHECK_EQUAL(std::memcmp(&expected, &data, sizeof data), 0);
    turnFeaturesOff();
    set(times[0] + (2 * 8), clockNow - (20 * hour));
    test::frames(70);
    CHECK_EQUAL(numberAt(times[0] + (2 * 8)), clockNow - (20 * hour));
}
