#include "check.hpp"
#include "game.hpp"
#include "recorded.hpp"
#include "teleport/finds.hpp"
#include "teleport/place_list.hpp"
#include "teleport/teleport.hpp"

#include "ol/ol.hpp"

#include <cstring>
#include <set>
#include <string>

using namespace ol;

/* The mark on the map at the nearest place that is left. */

namespace {

struct Node {
    uint32_t record;
    uint32_t unknown;
    void *state;
    void *next;
};

/* The game's records of two hoops, all in one bucket. */
Node nodes[2];
uint8_t states[2][0x30];
const void *bucket;
const void *buckets;
uint8_t manager[0x60];
const void *managerAt;

Vec3 player;
Vec3 marked;
std::set<uint32_t> marks;
uint32_t lastMark;
int32_t moves;

const CatalogEntry *linked[2]; /* what the two records are of, in one list */
const CatalogGroup *list;

void begin(int32_t which) {
    test::start(which == 0 ? "" : "teleport_nearest_of=1\n");
    /* Two places of the first list in which the menu knows them, with one record for each. */
    linked[0] = linked[1] = nullptr;
    for (const CatalogGroup &group : placeSections[0].groups) {
        for (const CatalogEntry &entry : group.entries) {
            if (linked[1] == nullptr && hasFind(entry) && (linked[0] == nullptr || recordOf(entry) != recordOf(*linked[0]))) {
                linked[linked[0] == nullptr ? 0 : 1] = &entry;
                list = &group;
            }
        }
        if (linked[1] != nullptr) {
            break;
        }
        linked[0] = nullptr;
    }
    CHECK(linked[1] != nullptr);
    std::memset(states, 0, sizeof states);
    std::memset(manager, 0, sizeof manager);
    for (int32_t i = 0; i < 2; i++) {
        nodes[i] = {.record = recordOf(*linked[i]), .unknown = 0, .state = states[i], .next = i == 0 ? &nodes[1] : nullptr};
    }
    bucket = nodes;
    buckets = &bucket;
    constexpr uint32_t bucketCount = 1;
    std::memcpy(manager + 0x48, &buckets, sizeof buckets);
    std::memcpy(manager + 0x50, &bucketCount, sizeof bucketCount);
    managerAt = manager;
    test::put(menu::addresses::discoverables, &managerAt);
    marks.clear();
    lastMark = 500;
    moves = 0;
    test::put(menu::natives::mapMarkAdd, +[](NativeContext *context) {
        std::memcpy(&marked, &context->args[1], sizeof marked);
        marks.insert(++lastMark);
        context->result[0].u = lastMark;
    });
    test::put(menu::natives::mapMarkMove, +[](NativeContext *context) {
        const bool isThere = marks.contains(static_cast<uint32_t>(context->args[0].u));
        if (isThere) {
            std::memcpy(&marked, &context->args[1], sizeof marked);
            moves++;
        }
        context->result[0].u = isThere ? 1 : 0;
    });
    test::put(menu::natives::markRemove,
              +[](NativeContext *context) { marks.erase(*static_cast<const uint32_t *>(context->args[0].p)); });
    test::put(natives::entityPosition, +[](NativeContext *context) { std::memcpy(context->result, &player, sizeof player); });
    test::putRest(needs<Player::teleportNeeds>);
    test::frame();
    player = spotOf(*linked[0]) + Vec3{.x = 1.0F};
}

void turnOn() {
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Mark the nearest one left"));
    test::frames(70);
}

bool isAt(const CatalogEntry &entry) {
    return (marked - spotOf(entry)).horizontalLength() < 0.1F;
}

} // namespace

TEST(theNearestOneLeftIsMarked) {
    begin(1);
    turnOn();
    CHECK_EQUAL(marks.size(), 1U);
    CHECK(isAt(*linked[0]));
    CHECK(marked.z > -1000.0F);
    CHECK(test::shows((std::string("m: ") + linked[0]->name).c_str()));
    test::frames(200);
    CHECK_EQUAL(moves, 0); /* nothing to do while it stays the same one */
    states[0][0x20] = 5;   /* found */
    test::frames(200);
    CHECK_EQUAL(marks.size(), 1U); /* the same mark, somewhere else */
    CHECK(!isAt(*linked[0]));
    CHECK(test::choose("Mark the nearest one left"));
    test::frames(70);
    CHECK(marks.empty());
}

TEST(theNearestOneOfAListNeedsAList) {
    begin(0);
    turnOn();
    CHECK(marks.empty());
    CHECK(test::game.help.find("first, or choose all") != std::string::npos);
    test::press(buttons::circle);
    test::press(test::openCombo);
    goToPlace(linked[1]->id);
    test::frames(1500);
    player = spotOf(*linked[1]) + Vec3{.x = 1.0F};
    states[1][0x20] = 5; /* found before the switch is on */
    turnOn();
    CHECK_EQUAL(marks.size(), 1U);
    CHECK(!isAt(*linked[1]));
    bool isInList = false;
    for (const CatalogEntry &entry : list->entries) {
        isInList = isInList || isAt(entry);
    }
    CHECK(isInList);
}

TEST(theNearestMarkEndsWithEverythingElse) {
    begin(1);
    turnOn();
    CHECK_EQUAL(marks.size(), 1U);
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
    test::frames(100);
    CHECK(marks.empty());
}

TEST(anotherSaveGetsANearestMarkOfItsOwn) {
    begin(1);
    turnOn();
    const uint32_t before = lastMark;
    marks.clear(); /* they went with the old save */
    test::game.loading = 1;
    test::frames(3);
    test::game.loading = 0;
    test::frames(120);
    CHECK_EQUAL(lastMark, before + 1);
    CHECK_EQUAL(marks.size(), 1U);
    CHECK_EQUAL(moves, 0); /* the old number is not used */
}

/* An older game version does not tell what is found. */
TEST(theNearestMarkNeedsTheRecords) {
    begin(1);
    test::remove(menu::addresses::discoverables);
    turnOn();
    CHECK(marks.empty());
}

TEST(aFullMapEndsTheNearestMark) {
    static int32_t tries;
    tries = 0;
    begin(1);
    test::put(menu::natives::mapMarkAdd, +[](NativeContext * /*context*/) { tries++; });
    turnOn();
    test::frames(600);
    CHECK_EQUAL(tries, 3);
    CHECK(test::game.help.find("takes no mark") != std::string::npos);
}
