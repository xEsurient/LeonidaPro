#include "check.hpp"
#include "game.hpp"
#include "weapons/ranges.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace ol;
using ranges::Winner;

/* Gold medals, with a game that counts as the real one does. */

namespace {

constexpr uint32_t goldStat = 0x3568f5fe;
constexpr uint32_t medalStat = 0x88b7a27f;
constexpr uint32_t playedStat = 0x6fb7dc51;
constexpr uint32_t bestTimeStat = 0x28c2ae44;
constexpr uint32_t master = 0xf21da8b2;

using Name = std::array<uint32_t, 3>;

std::map<Name, int32_t> stats;
std::map<Name, int32_t> medals; /* place, course, level */
std::set<Name> unlocked;
std::vector<Name> begun;
Name chosen;
bool isDeaf;

/* What the map shows: group, both halves of the id, flag. */
using Flag = std::array<uint64_t, 4>;
constexpr uint32_t flagKinds[] = {0x5bf7f75e, 0x9d6d8fb4, 0xc9640383, 0x8e75a817};
std::set<Flag> flags;
std::set<uint32_t> closedGroups;
int32_t flagsAdded;

/* Round ids as the game keeps them. */
constexpr std::array<uint64_t, 2> zombieBeginner = {0x11d96c7ecf813d4f, 0xc3eac201a14b56a2};
constexpr std::array<uint64_t, 2> zombieMaster = {0x11da7ae7af32c41d, 0xcaecc201a14be899};
constexpr std::array<uint64_t, 2> compoundIntermediate = {0x49d04692d22acc51, 0x666af2276938908f};
constexpr std::array<uint64_t, 2> compoundAdvanced = {0x495c635f569d8814, 0x18e20207a8fffd85};
constexpr std::array<uint64_t, 2> compoundMaster = {0x49a786a6d6f72ffa, 0xe8caeb5f2079d7b2};
constexpr uint32_t zombieGroup = 0x63acff42;
constexpr uint32_t compoundGroup = 0x757835cd;

void show(uint32_t group, const std::array<uint64_t, 2> &id, int32_t count = 4) {
    for (int32_t i = 0; i < count; i++) {
        flags.insert({group, id[0], id[1], flagKinds[i]});
    }
}

int32_t shown(uint32_t group, const std::array<uint64_t, 2> &id) {
    int32_t count = 0;
    for (const uint32_t kind : flagKinds) {
        count += flags.contains({group, id[0], id[1], kind}) ? 1 : 0;
    }
    return count;
}

void startGame() {
    test::start("");
    stats.clear();
    medals.clear();
    unlocked.clear();
    begun.clear();
    chosen = {};
    isDeaf = false;
    flags.clear();
    closedGroups.clear();
    flagsAdded = 0;
    static const auto readFlag = [](NativeContext *context) {
        CHECK_EQUAL(context->argumentCount, 4);
        return Flag{context->args[0].u, context->args[1].u, context->args[2].u, context->args[3].u & 0xffffffffU};
    };
    test::put(
        menu::natives::contentAddFlag, +[](NativeContext *context) {
            const Flag flag = readFlag(context);
            CHECK(flag[1] != 0 && flag[2] != 0);
            flagsAdded++;
            if (!closedGroups.contains(static_cast<uint32_t>(flag[0]))) {
                flags.insert(flag);
            }
        });
    test::put(
        menu::natives::contentHasFlag,
        +[](NativeContext *context) { context->result[0].u = flags.contains(readFlag(context)) ? 1 : 0; });
    stats[{goldStat, 0, 0x7267abb1}] = 0;
    test::put(
        menu::natives::statGet, +[](NativeContext *context) {
            const auto *const name = static_cast<const uint32_t *>(context->args[0].p);
            CHECK_EQUAL(name[3], 0xffffffffU);
            *static_cast<int32_t *>(context->args[1].p) = stats[{name[0], name[1], name[2]}];
            context->result[0].u = 1;
        });
    const auto read = [](NativeContext *context) {
        return Name{static_cast<uint32_t>(context->args[0].u), static_cast<uint32_t>(context->args[1].u),
                    static_cast<uint32_t>(context->args[2].u)};
    };
    static const auto readName = read;
    test::put(menu::natives::rangeUnlock, +[](NativeContext *context) { unlocked.insert(readName(context)); });
    test::put(
        menu::natives::rangeBegin, +[](NativeContext *context) {
            chosen = readName(context);
            begun.push_back(chosen);
        });
    test::put(
        menu::natives::rangeFinish, +[](NativeContext *context) {
            CHECK_EQUAL(chosen[0], 0x7267abb1U); /* only there it is a time */
            int32_t &best = stats[{bestTimeStat, chosen[2], chosen[1]}];
            CHECK_EQUAL(context->args[1].u, best == 0 ? 90'000U : 0U); /* a record stays */
            best = best == 0 ? 90'000 : best;
            CHECK(chosen[1] != 0);
            CHECK(unlocked.contains(chosen));
            const auto medal = static_cast<int32_t>(context->args[0].u);
            if (!isDeaf && medals[chosen] < 4 && medal == 4) {
                stats[{goldStat, 0, chosen[0]}]++;
                stats[{goldStat, 0, chosen[1]}]++;
            }
            medals[chosen] = medal > medals[chosen] ? medal : medals[chosen];
            if (!isDeaf) {
                stats[{medalStat, chosen[2], chosen[1]}] = medals[chosen] | 0x1200;
            }
            stats[{playedStat, chosen[2], chosen[1]}]++;
            chosen = {};
        });
    test::put(
        menu::natives::rangeFinishPoints, +[](NativeContext *context) {
            CHECK_EQUAL(chosen[0], 0xa510dffcU);
            CHECK(unlocked.contains(chosen));
            CHECK_EQUAL(context->args[0].u, 4U);
            int32_t &best = stats[{bestTimeStat, chosen[2], chosen[1]}];
            const auto points = static_cast<int32_t>(context->args[1].u);
            best = points > best ? points : best;
            if (!isDeaf && medals[chosen] < 4) {
                stats[{goldStat, 0, chosen[0]}]++;
                stats[{goldStat, 0, chosen[1]}]++;
            }
            medals[chosen] = 4;
            stats[{medalStat, chosen[2], chosen[1]}] = 4;
            stats[{playedStat, chosen[2], chosen[1]}]++;
            chosen = {};
        });
    test::frame();
}

void play(uint32_t place, uint32_t course, uint32_t level, int32_t medal) {
    medals[{place, course, level}] = medal;
    stats[{medalStat, level, course}] = medal;
    stats[{playedStat, level, course}]++;
    stats[{bestTimeStat, level, course}] = 12'000;
    if (medal == 4) {
        stats[{goldStat, 0, place}]++;
        stats[{goldStat, 0, course}]++;
    }
}

} // namespace

TEST(aNewGoldMedalShowsOnTheMap) {
    startGame();
    play(0x7267abb1, 0x9d80e001, 0xf2be5437, 4);
    play(0x7267abb1, 0x9d80e001, 0x0b71a8a7, 4);
    show(compoundGroup, compoundIntermediate);
    show(compoundGroup, compoundAdvanced);
    Winner::one().start(1, 1);
    test::frames(60);
    CHECK_EQUAL(shown(compoundGroup, compoundMaster), 4);
    CHECK_EQUAL(flags.size(), 12U);
    CHECK_EQUAL(flagsAdded, 4); /* only what was missing */
    CHECK_EQUAL((stats[{bestTimeStat, master, 0x9d80e001}]), 90'000);
}

/* The four Zombie rounds as they were on the console: gold everywhere, but the map knew only what was really won. */
TEST(repairShowsGoldThatTheMapDoesNot) {
    startGame();
    constexpr uint32_t zombie = 0x8e14fb43;
    constexpr uint32_t rodgers = 0xa510dffc;
    for (const uint32_t level : {0x51af2b7eU, 0xf2be5437U, 0x0b71a8a7U, master}) {
        play(rodgers, zombie, level, 4);
    }
    play(rodgers, 0x39c71eea, 0xf2be5437, 3); /* silver stays silver */
    show(zombieGroup, zombieBeginner);
    show(zombieGroup, {0x11d997927aef58f5, 0xc3eac201a14b6891}, 3);
    show(zombieGroup, {0x11da7ad71fb7a983, 0xcaecc201a14be899}, 3);
    Winner::one().repair();
    test::frames(200);
    CHECK(!Winner::one().isOn());
    CHECK_EQUAL(begun.size(), 0U); /* no round is played again */
    CHECK_EQUAL(shown(zombieGroup, zombieMaster), 4);
    CHECK_EQUAL(flags.size(), 16U);
    CHECK_EQUAL(flagsAdded, 6);
    CHECK_EQUAL((stats[{bestTimeStat, master, zombie}]), 12'000);
    CHECK(test::game.help.find("Medals repaired: 3") != std::string::npos);
    Winner::one().repair();
    test::frames(60);
    CHECK(test::game.help.find("Nothing is left") != std::string::npos);
}

TEST(repairGivesAMissingTime) {
    startGame();
    constexpr uint32_t villa = 0x29e41e4c;
    play(0x7267abb1, villa, master, 4);
    stats[{bestTimeStat, master, villa}] = 0;
    Winner::one().repair();
    test::frames(60);
    CHECK_EQUAL(begun.size(), 1U);
    CHECK_EQUAL((stats[{bestTimeStat, master, villa}]), 90'000);
    CHECK_EQUAL(shown(0xb4f50292, {0x4fc9ca497adacd04, 0x3dfe8fedd6d063a3}), 4);
}

/* Winning also shows a gold medal that is there already. */
TEST(winningShowsOldGoldToo) {
    startGame();
    play(0xa510dffc, 0x8e14fb43, master, 4);
    Winner::one().start(11, ranges::allRounds);
    test::frames(200);
    CHECK_EQUAL(begun.size(), 3U);
    CHECK_EQUAL(flags.size(), 16U);
    CHECK_EQUAL(shown(zombieGroup, zombieMaster), 4);
}

TEST(saysWhenTheMapCannotShowIt) {
    startGame();
    closedGroups.insert(zombieGroup);
    Winner::one().start(11, ranges::allRounds);
    test::frames(200);
    CHECK(!Winner::one().isOn());
    CHECK_EQUAL(begun.size(), 1U);
    CHECK(test::game.help.find("does not show it") != std::string::npos);
}

TEST(noMedalsWithoutTheGame) {
    test::start("");
    CHECK_EQUAL(ranges::goldsOf(-1), -1);
    CHECK_EQUAL(ranges::goldsOf(0), -1);
}

TEST(winsOneGoldAtTheRoundWithoutOne) {
    startGame();
    play(0x7267abb1, 0x9d80e001, 0xf2be5437, 4);
    play(0x7267abb1, 0x9d80e001, 0x0b71a8a7, 4);
    show(compoundGroup, compoundIntermediate);
    show(compoundGroup, compoundAdvanced);
    CHECK_EQUAL(ranges::goldsOf(1), 2);
    CHECK_EQUAL(ranges::roundsOf(1), 3);
    Winner::one().start(1, 1);
    test::frames(60);
    CHECK(!Winner::one().isOn());
    CHECK_EQUAL(begun.size(), 1U); /* those with gold are left alone */
    CHECK(begun[0] == Name({0x7267abb1, 0x9d80e001, master}));
    CHECK_EQUAL(ranges::goldsOf(1), 3);
    CHECK(test::game.help.find("New gold medals: 1") != std::string::npos);
    CHECK(test::game.help.find("save your game and load that save") != std::string::npos);
    Winner::one().start(1, 42);
    test::frames(60);
    CHECK_EQUAL(begun.size(), 1U);
    CHECK(test::game.help.find("Nothing is left") != std::string::npos);
}

TEST(rodgersRanchCountsPoints) {
    startGame();
    constexpr uint32_t zombie = 0x8e14fb43;
    stats[{goldStat, 0, 0xa510dffc}] = 0;
    play(0xa510dffc, zombie, 0xf2be5437, 3);
    stats[{bestTimeStat, 0xf2be5437, zombie}] = 4625;
    Winner::one().start(11, ranges::allRounds);
    test::frames(200);
    CHECK_EQUAL(ranges::goldsOf(11), 4);
    CHECK_EQUAL((stats[{bestTimeStat, master, zombie}]), 1);       /* easy to beat */
    CHECK_EQUAL((stats[{bestTimeStat, 0xf2be5437, zombie}]), 4625); /* the real one stays */
}

TEST(winsThemAllAndTheMastersInARow) {
    startGame();
    play(0x7267abb1, 0x2da06564, 0x51af2b7e, 4);
    play(0x7267abb1, 0x2da06564, 0xf2be5437, 2); /* bronze becomes gold */
    Winner::one().start(-1, ranges::allRounds);
    test::frames(1200);
    CHECK(!Winner::one().isOn());
    CHECK_EQUAL(ranges::goldsOf(-1), ranges::allRounds);
    int32_t golds = 0;
    for (const auto &[name, medal] : medals) {
        golds += medal == 4 ? 1 : 0;
    }
    CHECK_EQUAL(golds, ranges::allRounds);
    CHECK_EQUAL(flags.size(), 4U * ranges::allRounds); /* every round has an id of its own */
    int32_t row = 0;
    int32_t best = 0;
    for (const Name &name : begun) {
        row = name[2] == master ? row + 1 : 0;
        best = row > best ? row : best;
    }
    CHECK_EQUAL(best, 9);
}

TEST(stopsWhenTheGameDoesNotCount) {
    startGame();
    isDeaf = true;
    Winner::one().start(-1, ranges::allRounds);
    test::frames(200);
    CHECK(!Winner::one().isOn());
    CHECK_EQUAL(begun.size(), 1U);
    CHECK(test::game.help.find("did not count") != std::string::npos);
}

TEST(theRangePageAsksBeforeEverything) {
    startGame();
    test::openMenu();
    CHECK(test::choose("Missions"));
    CHECK(test::choose("Gold medals at the shooting ranges"));
    CHECK(test::choose("Win every gold medal"));
    test::frames(60);
    CHECK_EQUAL(begun.size(), 0U);
    CHECK(test::choose("Win every gold medal"));
    test::frames(60);
    CHECK(begun.size() > 1);
    CHECK(test::choose("Win every gold medal")); /* stops it */
    const size_t now = begun.size();
    test::frames(60);
    CHECK_EQUAL(begun.size(), now);
}

TEST(anotherSaveGetsNoMedalsAndNoSecondPress) {
    const auto loadASave = [] {
        test::game.loading = 1;
        test::frames(3);
        test::game.loading = 0;
        while (!isInPlay()) {
            test::frame();
        }
    };
    startGame();
    Winner::one().start(-1, ranges::allRounds);
    test::frames(20);
    CHECK(Winner::one().isOn());
    loadASave();
    CHECK(!Winner::one().isOn());

    startGame();
    test::openMenu();
    CHECK(test::choose("Missions"));
    CHECK(test::choose("Gold medals at the shooting ranges"));
    CHECK(test::choose("Win every gold medal"));
    loadASave();
    test::openMenu(); /* on the same page */
    CHECK(test::choose("Win every gold medal"));
    CHECK(!Winner::one().isOn()); /* it asks again */
    test::press(buttons::cross);
    CHECK(Winner::one().isOn());
}

TEST(turningEverythingOffEndsTheRounds) {
    startGame();
    Winner::one().start(-1, ranges::allRounds);
    test::frames(20);
    CHECK(Winner::one().isOn());
    test::openMenu();
    CHECK(test::choose("Turn everything off"));
    CHECK(!Winner::one().isOn());
}

TEST(goldAtOneCourseAsksFirst) {
    for (const char *const row : {"Win one gold here", "Win all gold here"}) {
        startGame();
        test::openMenu();
        CHECK(test::choose("Missions"));
        CHECK(test::choose("Gold medals at the shooting ranges"));
        CHECK(test::choose(row));
        test::frames(20);
        CHECK_EQUAL(begun.size(), 0U);
        CHECK(test::select("Course"));
        test::press(buttons::padRight);
        CHECK(test::choose(row)); /* another course, so it asks again */
        test::frames(20);
        CHECK_EQUAL(begun.size(), 0U);
        CHECK(test::game.help.find("Griffin: Compound") != std::string::npos);
        test::press(buttons::cross);
        CHECK(Winner::one().isOn());
        test::press(buttons::cross); /* stops it at once */
        CHECK(!Winner::one().isOn());
        CHECK(test::game.help.find("Stopped.") != std::string::npos);
        test::press(buttons::cross); /* and does not count as a first press */
        CHECK(!Winner::one().isOn());
    }
}
