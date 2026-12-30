#include "check.hpp"
#include "fake_wardrobe.hpp"
#include "game.hpp"
#include "recorded.hpp"
#include "items/items.hpp"
#include "teleport/find_items.hpp"
#include "teleport/find_rewards.hpp"
#include "teleport/finds.hpp"
#include "teleport/place_list.hpp"

#include "ol/ol.hpp"

#include <array>
#include <cstring>
#include <map>
#include <memory>
#include <vector>
#include <set>
#include <string>

using namespace ol;

/* What the player has found, carries and wears. */

namespace {

struct Node {
    uint32_t record;
    uint32_t unknown;
    const uint8_t *state;
    const Node *next;
};

constexpr uint32_t bucketCount = 7;

struct Finds {
    alignas(8) uint8_t manager[0x60];
    const Node *buckets[bucketCount];
    Node nodes[4];
    alignas(8) uint8_t states[4][0x28];
    const void *managerAt;
} data;

const CatalogEntry *entryOf(int32_t find) {
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            for (const CatalogEntry &entry : group.entries) {
                if (entry.id == allFinds[find].entry) {
                    return &entry;
                }
            }
        }
    }
    return nullptr;
}

/* The first four things of the list. The first and the third are found. */
void fillFinds() {
    data = {};
    for (int32_t i = 0; i < 4; i++) {
        const uint32_t record = allFinds[i].record;
        data.states[i][0x20] = i % 2 == 0 ? 5 : 0;
        data.nodes[i] = {.record = record, .unknown = 0, .state = data.states[i], .next = data.buckets[record % bucketCount]};
        data.buckets[record % bucketCount] = &data.nodes[i];
    }
    const void *buckets = data.buckets;
    std::memcpy(data.manager + 0x48, &buckets, sizeof buckets);
    std::memcpy(data.manager + 0x50, &bucketCount, sizeof bucketCount);
    data.managerAt = data.manager;
    test::put(menu::addresses::discoverables, &data.managerAt);
}

} // namespace

TEST(readsWhatWasFound) {
    test::start("");
    CHECK_EQUAL(countFinds().all, 0); /* a game without the address */
    CHECK(!isFound(*entryOf(0)));
    fillFinds();
    CHECK_EQUAL(countFinds().all, 4);
    CHECK_EQUAL(countFinds().found, 2);
    CHECK(isFound(*entryOf(0)));
    CHECK(!isFound(*entryOf(1)));
    CHECK(isFound(*entryOf(2)));
    CHECK(!isFound(*entryOf(9))); /* not in the table */
    CHECK_EQUAL(countFinds().sold, 0);
    data.states[2][0x20] = 7; /* sold to Kenton, which is still found */
    CHECK_EQUAL(countFinds().found, 2);
    CHECK_EQUAL(countFinds().sold, 1);
    CHECK(isFound(*entryOf(2)));
    data.managerAt = nullptr;     /* no save is loaded */
    CHECK_EQUAL(countFinds().all, 0);
    CHECK(!isFound(*entryOf(0)));
}

TEST(aBrokenTableIsLeftAlone) {
    test::start("");
    fillFinds();
    const uint32_t tooMany = 0x20000;
    std::memcpy(data.manager + 0x50, &tooMany, sizeof tooMany);
    CHECK_EQUAL(countFinds().all, 0);
    fillFinds();
    for (Node &node : data.nodes) {
        node.next = &node; /* a ring */
    }
    CHECK(countFinds().all <= static_cast<int32_t>(64 * bucketCount));
}

TEST(theListOfFindsIsSorted) {
    CHECK(allFinds.size() > 700);
    for (int32_t i = 1; i < allFinds.size(); i++) {
        CHECK(allFinds[i - 1].entry < allFinds[i].entry);
    }
}

/* Seen on the console: the last loot stash of the list unlocked a card that lies near it. */
TEST(aRecordIsNotInListsOfOtherThings) {
    const std::set<std::string> without = {"Loot Stashes", "Safes", "Weapon Pickups", "Easter Eggs"};
    size_t seen = 0;
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            const bool isEgg = without.contains(section.name); /* a section with many lists */
            if (isEgg || without.contains(group.name)) {
                seen += !isEgg || &group == section.groups.begin() ? 1 : 0;
                for (const CatalogEntry &entry : group.entries) {
                    CHECK(!hasFind(entry));
                }
            }
        }
    }
    CHECK_EQUAL(seen, without.size());
}

TEST(marksWhatWasFound) {
    test::start("");
    test::putRest(needs<Player::teleportNeeds>);
    fillFinds();
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Check marks"));
    CHECK(test::choose("Update the check marks"));
    test::frames(2);
    CHECK(test::game.help.find("The game counts 2 of 4 finds.") != std::string::npos);
}

TEST(staysOnTheFeet) {
    using SetFlag = test::Recorded<natives::pedSetFlag>;
    using CanFall = test::Recorded<menu::natives::pedCanRagdoll>;
    test::start("player_upright=1\n");
    SetFlag::use();
    CanFall::use();
    test::frames(3);
    CHECK(CanFall::count > 0);
    CHECK_EQUAL(CanFall::args[2].u, 0);
    test::openMenu();
    CHECK(test::choose("Player"));
    CHECK(test::choose("No ragdoll"));
    test::frames(3);
    CHECK_EQUAL(CanFall::args[2].u, 1);
    CHECK_EQUAL(SetFlag::count, 0); /* it takes the focus away */
}

TEST(everyItemIsListedOnce) {
    std::set<uint64_t> ids;
    for (const CatalogGroup &group : itemGroups) {
        CHECK(group.entries.size() > 0);
        CHECK(group.entries.size() <= Catalog::mostEntries);
        for (const CatalogEntry &entry : group.entries) {
            CHECK(ids.insert(entry.id).second);
        }
    }
}

TEST(putsAHatOnAndTakesItOff) {
    constexpr uint32_t cap = 0x100;
    constexpr uint32_t beanie = 0x200;
    constexpr uint32_t shirt = 0x300;
    constexpr uint32_t trousers = 0x400;
    test::start("");
    test::FakeWardrobe wardrobe;
    wardrobe.sell(cap, ClothesSlot::Hats, test::FakeWardrobe::men);
    wardrobe.sell(beanie, ClothesSlot::Hats, test::FakeWardrobe::men);
    wardrobe.sell(shirt, ClothesSlot::TShirts, test::FakeWardrobe::men);
    wardrobe.sell(trousers, ClothesSlot::Trousers, test::FakeWardrobe::men);
    wardrobe.name(cap, "Cap", "Red");
    wardrobe.name(beanie, "Beanie", "Blue");
    wardrobe.wear({shirt, trousers});
    test::openMenu();
    CHECK(test::choose("Clothes and looks"));
    CHECK(test::choose("Wardrobe"));
    CHECK(test::choose("Head"));
    CHECK(test::choose("Hats"));
    CHECK(test::choose("Beanie, Blue"));
    test::frames(70);
    CHECK(wardrobe.worn() == std::vector<uint32_t>({beanie, shirt, trousers}));
    CHECK(test::choose("Cap, Red"));
    test::frames(70);
    CHECK(wardrobe.worn() == std::vector<uint32_t>({cap, shirt, trousers}));
    CHECK(test::choose("Cap, Red"));
    test::frames(70);
    CHECK(wardrobe.worn() == std::vector<uint32_t>({shirt, trousers}));
    CHECK_EQUAL(wardrobe.drafts, 0);
}

/* --- Unlocking --------------------------------------------------------------------------------- */

namespace {

int32_t marks;
uint32_t lastAmount;
uint32_t lastShown;
bool isStubborn;

void mark(uint8_t *state, uint32_t amount, uint32_t shows) {
    marks++;
    lastAmount = amount;
    lastShown = shows;
    state[0x20] = isStubborn ? state[0x20] : state[0x20] | 5;
}

void markCounted(uint8_t *state, uint32_t amount, uint32_t shows) {
    mark(state, amount, shows);
}

void strange(uint8_t * /*state*/, uint32_t /*amount*/, uint32_t /*shows*/) {
    marks += 1000;
}

/* The game asks with a second argument, so the menu must not call this. */
bool isOfKind(const uint8_t * /*state*/, uint32_t /*kind*/) {
    marks += 1000;
    return true;
}

uintptr_t functionsOf[21];

void fillForUnlock(void (*markFunction)(uint8_t *, uint32_t, uint32_t)) {
    fillFinds();
    marks = 0;
    isStubborn = false;
    functionsOf[2] = reinterpret_cast<uintptr_t>(isOfKind);
    functionsOf[16] = reinterpret_cast<uintptr_t>(markFunction);
    const uintptr_t *const functions = functionsOf;
    for (auto &state : data.states) {
        std::memcpy(state, &functions, sizeof functions);
    }
    test::put(menu::addresses::findMark, mark);
    test::put(menu::addresses::findMarkCounted, markCounted);
}

} // namespace

TEST(theGameItselfMarksAFind) {
    test::start("");
    CHECK(unlockFind(*entryOf(1), true) == Unlock::Failed); /* a game without the addresses */
    for (auto *function : {mark, markCounted}) {
        fillForUnlock(function);
        /* On the console these are in the game's code, which cannot be read. */
        const auto one = reinterpret_cast<uintptr_t>(mark);
        const auto other = reinterpret_cast<uintptr_t>(markCounted);
        test::game.host.imageBase = one < other ? one : other;
        test::put(addresses::codeEnd, reinterpret_cast<const uint8_t *>((one < other ? other : one) + 1));
        CHECK(memory::readPointer(reinterpret_cast<uintptr_t>(&functionsOf[16])) == 0);
        CHECK(unlockFind(*entryOf(1), true) == Unlock::Done);
        CHECK_EQUAL(marks, 1);
        CHECK_EQUAL(lastAmount, 1U);
        CHECK_EQUAL(lastShown, 1U);
        CHECK(isFound(*entryOf(1)));
        CHECK(unlockFind(*entryOf(1), true) == Unlock::Already);
        CHECK(unlockFind(*entryOf(0), true) == Unlock::Already);
        CHECK(unlockFind(*entryOf(9), true) == Unlock::Missing); /* this game has no record of it */
        const CatalogEntry shop = {.name = "", .id = 0xffff};
        CHECK(unlockFind(shop, true) == Unlock::Unknown);
        CHECK_EQUAL(marks, 1);
        CHECK(unlockFind(*entryOf(3), false) == Unlock::Done);
        CHECK_EQUAL(lastShown, 0U);
        test::put(addresses::codeEnd, static_cast<const uint8_t *>(nullptr));
    }
}

TEST(tellsWhatIsNotInTheGamesList) {
    test::start("unlock_shows_each=0");
    fillForUnlock(mark);
    int32_t missing = 0;
    int32_t linked = 0;
    int32_t unknown = 0;
    int32_t all = 0;
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            for (const CatalogEntry &entry : group.entries) {
                const Unlock result = unlockFind(entry, false);
                missing += result == Unlock::Missing ? 1 : 0;
                unknown += result == Unlock::Unknown ? 1 : 0;
                linked += hasFind(entry) ? 1 : 0;
                all++;
            }
        }
    }
    CHECK_EQUAL(unknown, all - linked);
    CHECK(missing < linked);
    CHECK(missing >= linked - 8); /* this game has only four records, and two places can share one */
    CHECK_EQUAL(unlockRecord(0x12345678, false), Unlock::Missing);

    fillForUnlock(mark);
    data.managerAt = nullptr; /* no list at all, as while a save loads */
    CHECK(unlockFind(*entryOf(1), false) == Unlock::Failed);

    fillForUnlock(mark);
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Unlock collectibles"));
    CHECK(test::choose("Unlock every list"));
    CHECK(test::choose("Unlock every list"));
    for (int32_t i = 0; i < 300; i++) {
        test::game.clock += 16'667;
        test::frame();
    }
    CHECK(test::game.help.find("Not in the game's list: ") != std::string::npos);
}

TEST(neverCallsAFunctionItDoesNotKnow) {
    test::start("");
    fillForUnlock(strange);
    CHECK(unlockFind(*entryOf(1), true) == Unlock::Skipped);
    CHECK_EQUAL(marks, 0);
    fillForUnlock(mark);
    std::memset(data.states[1], 0, 8);
    CHECK(unlockFind(*entryOf(1), true) == Unlock::Failed);
    CHECK_EQUAL(marks, 0);
}

TEST(seesWhenItFailed) {
    test::start("");
    fillForUnlock(mark);
    isStubborn = true;
    CHECK(unlockFind(*entryOf(1), true) == Unlock::Failed);
}

TEST(unlocksOneAndThenEverything) {
    test::start("unlock_shows_each=0");
    fillForUnlock(mark);
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Unlock collectibles"));
    CHECK(test::choose("Unlock the next one"));
    const int32_t first = marks;
    CHECK(first <= 1);
    CHECK(test::choose("Unlock every list"));
    test::frames(60);
    CHECK_EQUAL(marks, first); /* it only asks at first */
    CHECK(test::choose("Unlock every list"));
    for (int32_t i = 0; i < 300; i++) {
        test::game.clock += 16'667;
        test::frame();
    }
    CHECK_EQUAL(marks, 2);
    CHECK_EQUAL(countFinds().found, 4);
    CHECK(test::game.help.find("Nothing is left here.") != std::string::npos);
}

TEST(turningEverythingOffEndsTheUnlocking) {
    test::start("unlock_shows_each=1");
    fillForUnlock(mark);
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Unlock collectibles"));
    CHECK(test::choose("Unlock every list"));
    CHECK(test::choose("Unlock every list"));
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
    const int32_t before = marks;
    CHECK_EQUAL(before, 1);
    for (int32_t i = 0; i < 300; i++) {
        test::game.clock += 16'667;
        test::frame();
    }
    CHECK_EQUAL(marks, before);
}

TEST(stopsAtTheFirstThatFails) {
    test::start("");
    fillForUnlock(mark);
    isStubborn = true;
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Unlock collectibles"));
    CHECK(test::choose("Unlock every list"));
    CHECK(test::choose("Unlock every list"));
    test::frames(200);
    CHECK_EQUAL(marks, 1);
    CHECK(test::game.help.find("did not accept") != std::string::npos);
}

namespace {

std::vector<uint32_t> seenFinds;

void watch(int32_t frames) {
    for (int32_t i = 0; i < frames; i++) {
        watchFinds([](uint32_t record) { seenFinds.push_back(record); });
    }
}

} // namespace

TEST(noticesWhatIsFoundWhilePlaying) {
    test::start("");
    seenFinds.clear();
    resetFindWatch();
    fillFinds();
    constexpr int32_t round = (static_cast<int32_t>(bucketCount) / 64) + 2;
    watch(3 * round);
    CHECK_EQUAL(seenFinds.size(), 0U); /* found before */
    data.states[1][0x20] = 5;
    watch(3 * round);
    CHECK_EQUAL(seenFinds.size(), 1U);
    CHECK(!seenFinds.empty() && seenFinds[0] == allFinds[1].record);
    data.states[2][0x20] = 7; /* sold, which is no new find and no other save */
    watch(3 * round);
    CHECK_EQUAL(seenFinds.size(), 1U);
    data.states[0][0x20] = 0; /* another save, which has one that this one did not have */
    data.states[3][0x20] = 5;
    watch(3 * round);
    CHECK_EQUAL(seenFinds.size(), 1U);
    data.states[0][0x20] = 5;
    watch(3 * round);
    CHECK_EQUAL(seenFinds.size(), 2U);
    data.managerAt = nullptr;
    watch(5);
    CHECK_EQUAL(seenFinds.size(), 2U);
}

/* It was under Clothing too, but it is a place of a gang. */
TEST(aHideoutIsNoShop) {
    int32_t found = 0;
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            for (const CatalogEntry &entry : group.entries) {
                if (std::string(entry.name).find("Illegal Goods") != std::string::npos) {
                    found++;
                    CHECK_EQUAL(std::string(group.name), std::string("Illegal Operations"));
                }
            }
        }
    }
    CHECK_EQUAL(found, 1);
}

TEST(meditationSpotsAreInTheOrderOfTheGuides) {
    int32_t number = 0;
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            if (std::strcmp(group.name, "Meditation Spots") != 0) {
                continue;
            }
            for (const CatalogEntry &entry : group.entries) {
                number++;
                CHECK(std::string(entry.name).starts_with("Meditation " + std::to_string(number) + ": "));
                CHECK_EQUAL(entry.id, 4491 + number);
            }
        }
    }
    CHECK_EQUAL(number, 11);
}

/* As many as the game keeps records of, at least. */
TEST(theListsOfCollectiblesAreComplete) {
    constexpr struct {
        const char *name;
        int32_t fewest;
    } lists[] = {{"Landmarks", 31},       {"Curiosities", 35},   {"Sculptures and Statues", 23}, {"Street Art", 112},
                 {"No Flusher Tags", 15}, {"Gold Doubloons", 99}, {"Cocaine Flamingos", 125},     {"Meteorites", 312},
                 {"Luxury Watches", 39},  {"Unique Weapons", 138}, {"Basketball Hoops", 101},     {"Kenton's Treasures", 50},
                 {"Stunt Jumps", 130},    {"Playlists", 7},       {"Messages in Bottles", 6}};
    int32_t found = 0;
    int32_t cards = 0;
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            for (const auto &list : lists) {
                if (std::strcmp(group.name, list.name) == 0) {
                    found++;
                    CHECK(group.entries.size() >= list.fewest);
                }
            }
            cards += std::strcmp(section.name, "Collectible Cards") == 0 ? group.entries.size() : 0;
            for (const CatalogEntry &entry : group.entries) {
                CHECK(entry.id < 12'288); /* room for its check mark */
            }
        }
    }
    CHECK_EQUAL(found, static_cast<int32_t>(sizeof lists / sizeof lists[0]));
    CHECK_EQUAL(cards, 482); /* as many as the game has: two of them lie at two places */
}

namespace {

/* All No Flusher tags, whose records are known, but not which tag each one is. */
struct Tags {
    std::vector<Node> nodes;
    std::vector<std::vector<uint64_t>> states;
    std::vector<const Node *> buckets;
} tags;

const FindKind &tagKind() {
    for (const FindKind &kind : findKinds) {
        if (std::string(kind.name) == "No Flusher Tags") {
            return kind;
        }
    }
    return findKinds[0];
}

/* With so many of them found. */
void fillTags(int32_t found) {
    fillForUnlock(mark);
    const uintptr_t *const functions = functionsOf;
    const int32_t size = tagKind().records.size();
    tags = {};
    tags.nodes.resize(size);
    tags.states.assign(size, std::vector<uint64_t>(5));
    tags.buckets.resize(bucketCount);
    for (int32_t i = 0; i < size; i++) {
        const uint32_t record = tagKind().records[i];
        auto *const state = reinterpret_cast<uint8_t *>(tags.states[i].data());
        std::memcpy(state, &functions, sizeof functions);
        state[0x20] = i < found ? 5 : 0;
        const Node *&bucket = tags.buckets[record % bucketCount];
        tags.nodes[i] = {.record = record, .unknown = 0, .state = state, .next = bucket};
        bucket = &tags.nodes[i];
    }
    const void *const buckets = tags.buckets.data();
    std::memcpy(data.manager + 0x48, &buckets, sizeof buckets);
}

std::string newMarks() {
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Check marks"));
    CHECK(test::choose("Update the check marks"));
    test::frames(2);
    return test::game.help;
}

} // namespace

/* Which tag is which is not known, but when all are found that does not matter. */
TEST(aWholeKindGetsItsMarks) {
    for (const bool isWhole : {false, true}) {
        test::start("");
        test::putRest(needs<Player::teleportNeeds>);
        const int32_t size = tagKind().records.size();
        fillTags(isWhole ? size : 0);
        CHECK_EQUAL(countFinds(tagKind().records).all, size);
        const std::string text = newMarks();
        CHECK(text.find(isWhole ? "The game counts 15 of 15" : "The game counts 0 of 15") != std::string::npos);
        test::press(test::openCombo);
        CHECK(test::game.saved.find("teleport_done=") != std::string::npos);
        CHECK_EQUAL(test::game.saved.find("teleport_done=\n") == std::string::npos, isWhole); /* empty: no marks */
    }
}

/* The game counts a magazine once, whichever of its copies was read. */
TEST(oneCopyOfAMagazineIsEnough) {
    CHECK_EQUAL(findCopies.size(), 10);
    for (const List<const uint32_t> &copies : findCopies) {
        const CatalogEntry *place = nullptr;
        int32_t places = 0;
        for (const PlaceSection &section : placeSections) {
            for (const CatalogGroup &group : section.groups) {
                for (const CatalogEntry &entry : group.entries) {
                    if (recordOf(entry) == copies[0]) {
                        CHECK_EQUAL(std::string(group.name), std::string("Magazines, Books and Comics"));
                        place = &entry;
                        places++;
                    }
                }
            }
        }
        CHECK(place != nullptr && places >= 2);
        test::start("");
        test::putRest(needs<Player::teleportNeeds>);
        fillForUnlock(mark);
        const uint32_t last = copies[copies.size() - 1];
        data.nodes[0].record = last;
        data.nodes[1].record = copies[0];
        for (const Node *&bucket : data.buckets) {
            bucket = nullptr;
        }
        for (Node *const node : {&data.nodes[0], &data.nodes[1]}) {
            node->next = data.buckets[node->record % bucketCount];
            data.buckets[node->record % bucketCount] = node;
        }
        uint8_t *const read = data.states[0] + 0x20;
        data.states[1][0x20] = 0;
        *read = 0;
        CHECK_EQUAL(titleOf(last), copies[0]);
        CHECK(!isFound(*place));
        *read = 5; /* another copy than the one that stands for the title */
        CHECK(isFound(*place));
        CHECK_EQUAL(countFinds({&copies[0], 1}).found, 1);
        CHECK(unlockFind(*place, false) == Unlock::Already);
        *read = 0;
        CHECK(unlockFind(*place, false) == Unlock::Done);
        CHECK(isFound(*place));
    }
}

/* All 27 titles, and the seven Pick Your Path books of the book swaps. */
TEST(everythingToReadHasItsRecord) {
    std::set<uint32_t> titles;
    std::set<uint32_t> swaps;
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            for (const CatalogEntry &entry : group.entries) {
                if (std::string(group.name) == "Magazines, Books and Comics" && hasFind(entry)) {
                    titles.insert(recordOf(entry));
                } else if (std::string(group.name) == "Book Swaps") {
                    CHECK(hasFind(entry));
                    swaps.insert(recordOf(entry));
                }
            }
        }
    }
    CHECK_EQUAL(titles.size(), 27U);
    CHECK_EQUAL(swaps.size(), 7U);
}

/* The page with the counts goes by their order. */
TEST(theKindsAreInTheOrderOfThePage) {
    constexpr const char *names[] = {"Cocaine Flamingos",     "Meteorites",     "Street Art",     "No Flusher Tags",
                                     "Billboards and Murals", "Luxury Watches", "Clothing Finds", "Styling Magazines",
                                     "Tattoo Magazines"};
    for (int32_t i = 0; i < static_cast<int32_t>(sizeof names / sizeof *names); i++) {
        CHECK_EQUAL(std::string(findKinds[i].name), std::string(names[i]));
    }
}

TEST(unlocksAWholeKind) {
    test::start("unlock_shows_each=0");
    fillTags(2);
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Unlock collectibles"));
    CHECK(test::choose("Unlock every list"));
    CHECK(test::choose("Unlock every list"));
    for (int32_t i = 0; i < 600; i++) {
        test::game.clock += 16'667;
        test::frame();
    }
    CHECK_EQUAL(marks, 13);
    CHECK_EQUAL(countFinds(tagKind().records).found, 15);
    CHECK(test::game.help.find("Nothing is left here.") != std::string::npos);
}

/* --- Items of finds ---------------------------------------------------------------------------- */

namespace {

/* Seen on the console: 312 meteorites counted as found, but none could be sold. */
struct Shop {
    InventoryData bag;
    uintptr_t component[4];
    std::vector<Node> nodes;
    std::vector<std::vector<uint64_t>> states;
    std::vector<const Node *> buckets;
    std::map<uint32_t, int32_t> has;
    std::map<uint32_t, int32_t> coming; /* the game needs some frames */
    int32_t room = 1000;                /* of one item */
    int32_t most = 0;                   /* in one request */
} shop;

constexpr uint32_t refusedRequest = 0xffff;

/* All finds of one kind, with so many of them found. */
int32_t fillShop(SaleKind kind, int32_t found) {
    fillForUnlock(mark);
    shop = {};
    std::vector<uint32_t> records;
    for (const FindItem &find : findItems) {
        if (find.kind == kind) {
            records.push_back(find.record);
        }
    }
    const uintptr_t *const functions = functionsOf;
    shop.nodes.resize(records.size());
    shop.states.assign(records.size(), std::vector<uint64_t>(5));
    shop.buckets.resize(997);
    const auto buckets = static_cast<uint32_t>(shop.buckets.size());
    for (size_t i = 0; i < records.size(); i++) {
        auto *const state = reinterpret_cast<uint8_t *>(shop.states[i].data());
        std::memcpy(state, &functions, sizeof functions);
        state[0x20] = static_cast<int32_t>(i) < found ? 5 : 0;
        const Node *&bucket = shop.buckets[records[i] % buckets];
        shop.nodes[i] = {.record = records[i], .unknown = 0, .state = state, .next = bucket};
        bucket = &shop.nodes[i];
    }
    const void *const first = shop.buckets.data();
    std::memcpy(data.manager + 0x48, &first, sizeof first);
    std::memcpy(data.manager + 0x50, &buckets, sizeof buckets);
    shop.component[3] = reinterpret_cast<uintptr_t>(&shop.bag);
    test::put(addresses::noRequest, &refusedRequest);
    test::put(addresses::inventoryOf, +[](uint32_t /*number*/) { return reinterpret_cast<uintptr_t>(shop.component); });
    test::put(addresses::inventoryAmount, +[](const void * /*contents*/, ItemId item) { return shop.has[static_cast<uint32_t>(item)]; });
    test::put(
        addresses::inventoryGive, +[](uint32_t *request, const InventoryData * /*to*/, ItemId item, int64_t amount) {
            const auto id = static_cast<uint32_t>(item);
            const auto asked = static_cast<int32_t>(amount);
            shop.most = asked > shop.most ? asked : shop.most;
            const bool fits = shop.has[id] + shop.coming[id] + asked <= shop.room; /* all or nothing */
            shop.coming[id] += fits ? asked : 0;
            *request = fits ? 3 : refusedRequest;
        });
    return static_cast<int32_t>(records.size());
}

void settleStats();

void play(int32_t frames) {
    for (int32_t i = 0; i < frames; i++) {
        test::game.clock += 16'667;
        test::frame();
        if (i % 10 == 9) {
            for (auto &[item, amount] : shop.coming) {
                shop.has[item] += amount;
                amount = 0;
            }
            settleStats();
        }
    }
}

int32_t carried() {
    int32_t all = 0;
    for (const auto &[item, amount] : shop.has) {
        all += amount;
    }
    return all;
}

} // namespace

TEST(theItemsOfFindsAreSorted) {
    CHECK_EQUAL(findItems.size(), 935);
    for (int32_t i = 1; i < findItems.size(); i++) {
        CHECK(findItems[i - 1].record < findItems[i].record);
    }
}

TEST(givesTheMeteoritesThatCountAsFound) {
    test::start("");
    fillShop(SaleKind::Meteorite, 60);
    shop.has[0x11fc3a9d] = 5; /* picked up themselves */
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Unlock collectibles"));
    CHECK(test::choose("Give me the meteorites"));
    play(900);
    CHECK_EQUAL(carried(), 60);
    CHECK_EQUAL(shop.most, 25);
    CHECK(test::game.help.find("Done. Items you got: 55.") != std::string::npos);
    CHECK(test::choose("Give me the meteorites"));
    play(200);
    CHECK_EQUAL(carried(), 60); /* not twice */
}

TEST(fillsTheRoomThereIsForMeteorites) {
    test::start("");
    const int32_t all = fillShop(SaleKind::Meteorite, 1000);
    shop.room = 99;
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Unlock collectibles"));
    CHECK(test::choose("Give me the meteorites"));
    play(1500);
    CHECK_EQUAL(shop.has[0x11fc3a9d], 99);
    CHECK_EQUAL(carried(), 99 + 9); /* and the nine others */
    CHECK_EQUAL(all, 314);
    CHECK(test::game.help.find("No room for: 206. Sell some and press again.") != std::string::npos);
}

TEST(aSoldTreasureIsNotGivenAgain) {
    test::start("");
    const int32_t all = fillShop(SaleKind::Treasure, 1000);
    for (int32_t i = 0; i < 40; i++) {
        reinterpret_cast<uint8_t *>(shop.states[i].data())[0x20] = 7;
    }
    CHECK_EQUAL(all, 41);
    CHECK_EQUAL(countFinds().found, 41);
    CHECK_EQUAL(countFinds().sold, 40);
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Unlock collectibles"));
    CHECK(test::choose("Give me Kenton's treasures"));
    play(300);
    CHECK_EQUAL(carried(), 1);
}

TEST(givesEachTreasureOnce) {
    test::start("");
    const int32_t all = fillShop(SaleKind::Treasure, 1000);
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Unlock collectibles"));
    CHECK(test::choose("Give me Kenton's treasures"));
    play(1500);
    CHECK_EQUAL(all, 41);
    CHECK_EQUAL(carried(), 41);
    CHECK_EQUAL(shop.has.size(), 41U);
}

TEST(unlockingAlsoGivesTheItem) {
    test::start("unlock_shows_each=0");
    const int32_t all = fillShop(SaleKind::Doubloon, 10);
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Unlock collectibles"));
    CHECK(test::choose("Unlock every list"));
    CHECK(test::choose("Unlock every list"));
    play(3000);
    CHECK_EQUAL(countFinds().found, all - 1); /* one record is what the others are made from */
    CHECK_EQUAL(carried(), all - 11);         /* those that were found before give nothing */
    CHECK(test::game.help.find("Items to sell: 89.") != std::string::npos);
}

/* Seen on the console: 23 cards of the Manatees counted as 24, as one of them had two pins. Now each has one, but Chastity
 * lies at two places in the game itself. */
TEST(aCardWithTwoPinsCountsOnce) {
    test::start("");
    fillShop(SaleKind::Card, 1000);
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Unlock collectibles"));
    bool seesManatees = false;
    bool seesHookers = false;
    bool seesNarcos = false;
    CHECK(test::select("List"));
    for (int32_t i = 0; i < 128; i++) {
        test::press(buttons::padRight);
        seesManatees = seesManatees || (test::shows("Vice City Manatees") && test::shows("24 of 24"));
        seesHookers = seesHookers || (test::shows("America's Next Top Hooker") && test::shows("24 of 24")); /* 25 places */
        seesNarcos = seesNarcos || (test::shows("Vice City Narcos") && test::shows("24 of 24"));
    }
    CHECK(seesManatees);
    CHECK(seesHookers);
    CHECK(seesNarcos);
}

/* --- Hoops, watches and clothes ----------------------------------------------------------------- */

namespace {

/* Seen on the console: 100 hoops unlocked, but the game counted one. Watches and clothes counted as found, but nobody had
 * them. */
struct Piece {
    uint64_t unknown1 = 0;
    const void *children = nullptr;
    uint16_t childCount = 0;
    uint64_t unknown2 = 0;
    uint64_t id[2] = {};
    const Piece *parent = nullptr;
    const uint32_t *info = nullptr;
    uint32_t slot = 0;
    uint32_t state = 0;
};
static_assert(sizeof(Piece) == 0x48);
static_assert(offsetof(Piece, info) == 0x38);

constexpr uint32_t rootInfo[4] = {0, 0, 0x48c58e62};
constexpr uint32_t characterInfo[4] = {0, 0, 0x4f31c2d3};
constexpr uint32_t wardrobeInfo[4] = {0, 0, 0x350bcc77};
constexpr uint32_t shirtInfo[4] = {0, 0, 0x1234};
constexpr int32_t shirts = 100; /* more than fit in what other items have */

struct Closet { /* 0 is Jason, 1 is Lucia. It points into itself */
    Piece root, characters[2], wardrobes[2], shirt;
    const Piece *ofRoot[2];
    const Piece *ofCharacter[2][1];
    std::vector<const Piece *> clothes[2];
    std::vector<std::unique_ptr<Piece>> made;
    std::vector<std::unique_ptr<uint32_t[]>> infos;
    const Piece *listed[1];
    std::map<uint32_t, uint32_t> added[2]; /* the piece and its slot */
    std::vector<std::array<uint32_t, 3>> asked;
    bool refuses = false;
    bool loses = false;
    int32_t played = 0;
} closet;

std::map<uint32_t, int32_t> hoopStats;
std::map<uint32_t, int32_t> comingStats; /* the game sets them some frames later */
bool isStatDeaf;

void settleStats() {
    for (const auto &[name, value] : comingStats) {
        hoopStats[name] = value;
    }
    comingStats.clear();
}

void showClothes(int32_t who) {
    closet.wardrobes[who].children = closet.clothes[who].data();
    closet.wardrobes[who].childCount = static_cast<uint16_t>(closet.clothes[who].size());
}

void hang(int32_t who, uint32_t item, uint32_t slot) {
    closet.infos.push_back(std::unique_ptr<uint32_t[]>(new uint32_t[4]{0, 0, item, 0}));
    closet.made.push_back(std::make_unique<Piece>());
    Piece &piece = *closet.made.back();
    piece.parent = &closet.wardrobes[who];
    piece.info = closet.infos.back().get();
    piece.slot = slot;
    closet.clothes[who].push_back(&piece);
    closet.added[who][item] = slot;
    showClothes(who);
}

/* What they carry hangs below whoever is played: 0 is Jason, 1 is Lucia. */
void playAs(int32_t who) {
    closet.played = who;
    closet.listed[0] = &closet.wardrobes[who];
}

int32_t garmentsOf(Wearer wearer, int32_t end) {
    int32_t all = 0;
    for (int32_t i = 0; i < end; i++) {
        all += findGarments[i].wearer == wearer ? 1 : 0;
    }
    return all;
}

/* The hoops and garments, with the first so many of each marked as found. */
void fillCloset(int32_t hoops, int32_t garments) {
    fillShop(SaleKind::Treasure, 0);
    std::vector<std::pair<uint32_t, bool>> records;
    for (int32_t i = 0; i < hoopRecords.size(); i++) {
        records.emplace_back(hoopRecords[i], i < hoops);
    }
    for (int32_t i = 0; i < findGarments.size(); i++) {
        records.emplace_back(findGarments[i].record, i < garments);
    }
    const uintptr_t *const functions = functionsOf;
    shop.nodes.assign(records.size(), {});
    shop.states.assign(records.size(), std::vector<uint64_t>(5));
    shop.buckets.assign(997, nullptr);
    for (size_t i = 0; i < records.size(); i++) {
        auto *const state = reinterpret_cast<uint8_t *>(shop.states[i].data());
        std::memcpy(state, &functions, sizeof functions);
        state[0x20] = records[i].second ? 5 : 0;
        const Node *&bucket = shop.buckets[records[i].first % shop.buckets.size()];
        shop.nodes[i] = {.record = records[i].first, .unknown = 0, .state = state, .next = bucket};
        bucket = &shop.nodes[i];
    }
    closet.root = {.info = rootInfo};
    closet.shirt = {.info = shirtInfo};
    constexpr uint32_t characterSlots[] = {0xd07c7f8d, 0xdea71bfa};
    closet.made.clear();
    closet.infos.clear();
    for (int32_t who = 0; who < 2; who++) {
        closet.characters[who] = {.children = closet.ofCharacter[who], .childCount = 1, .parent = &closet.root, .info = characterInfo,
                                  .slot = characterSlots[who]};
        const auto id = static_cast<uint64_t>(500 + who);
        closet.wardrobes[who] = {.id = {id, id + 10}, .parent = &closet.characters[who], .info = wardrobeInfo};
        closet.ofCharacter[who][0] = &closet.wardrobes[who];
        closet.ofRoot[who] = &closet.characters[who];
        closet.clothes[who].assign(shirts, &closet.shirt);
        closet.added[who].clear();
        showClothes(who);
    }
    closet.root.children = closet.ofRoot;
    closet.root.childCount = 2;
    playAs(0);
    closet.asked.clear();
    closet.refuses = closet.loses = false;
    shop.bag.items = reinterpret_cast<uintptr_t>(closet.listed);
    shop.bag.count = 1;
    static const uint64_t noCatalog[16] = {};
    static const void *catalog = noCatalog;
    test::put(addresses::itemCatalog, &catalog);
    test::put(natives::inventoryUseItem, +[](NativeContext * /*context*/) {});
    test::put(natives::inventoryChangeBegin, +[](NativeContext *context) { context->result[0].i = 7; });
    test::put(
        natives::inventoryChangeAdd, +[](NativeContext *context) {
            const auto *const change = static_cast<const uint32_t *>(context->args[1].p);
            CHECK_EQUAL(change[10], 1U);
            CHECK_EQUAL(change[14], change[12] + 10); /* the id of a wardrobe */
            closet.asked.push_back({change[12] - 500, change[9], change[15]});
        });
    test::put(
        natives::inventoryChangeCommit, +[](NativeContext *context) {
            context->result[0].u = closet.refuses ? refusedRequest : 3;
            const auto [who, item, slot] = closet.asked.back();
            CHECK(who < 2);
            /* As seen on a console: the other wardrobe takes nothing, and the game does not say so. */
            if (!closet.refuses && !closet.loses && static_cast<int32_t>(who) == closet.played) {
                hang(static_cast<int32_t>(who), item, slot);
            }
        });
    isStatDeaf = false;
    hoopStats.clear();
    comingStats.clear();
    hoopStats[0x57682bab] = 0;
    for (const uint32_t hoop : hoopRecords) {
        hoopStats[hoop] = 0;
    }
    static const auto readName = [](NativeContext *context) {
        const auto *const name = static_cast<const uint32_t *>(context->args[0].p);
        CHECK_EQUAL(name[0], 0x41f14d28U);
        CHECK_EQUAL(name[2], 0x5b5eeffeU);
        CHECK_EQUAL(name[3], 0xffffffffU);
        return name[1];
    };
    test::put(
        menu::natives::statGet, +[](NativeContext *context) {
            const auto stat = hoopStats.find(readName(context));
            context->result[0].u = stat != hoopStats.end() ? 1 : 0;
            if (stat != hoopStats.end()) {
                std::memcpy(context->args[1].p, &stat->second, sizeof(int32_t));
            }
        });
    test::put(
        menu::natives::statSet, +[](NativeContext *context) {
            const uint32_t name = readName(context);
            CHECK(hoopStats.contains(name));
            /* As seen on a console: this does nothing to a yes or no. */
            if (!isStatDeaf && name == 0x57682bab) {
                comingStats[name] = static_cast<int32_t>(context->args[1].u);
            }
        });
    test::put(
        menu::natives::statSetBool, +[](NativeContext *context) {
            const uint32_t name = readName(context);
            CHECK(hoopStats.contains(name));
            CHECK(name != 0x57682bab);
            if (!isStatDeaf) {
                comingStats[name] = context->args[1].u != 0 ? 1 : 0;
            }
        });
}

int32_t hoopsScored() {
    int32_t all = 0;
    for (const uint32_t hoop : hoopRecords) {
        CHECK(hoopStats[hoop] == 0 || hoopStats[hoop] == 1);
        all += hoopStats[hoop];
    }
    return all;
}

void checkClothes(int32_t first, int32_t end) {
    CHECK_EQUAL(static_cast<int32_t>(closet.added[0].size() + closet.added[1].size()), end - first);
    for (int32_t i = first; i < end; i++) {
        const FindGarment &find = findGarments[i];
        const auto &pieces = closet.added[find.wearer == Wearer::Lucia ? 1 : 0];
        const auto piece = pieces.find(find.item);
        CHECK(piece != pieces.end() && piece->second == find.slot);
    }
}

void openUnlockPage() {
    test::openMenu();
    CHECK(test::choose("Collectibles"));
    CHECK(test::choose("Unlock collectibles"));
}

} // namespace

TEST(theGarmentsAndHoopsAreComplete) {
    CHECK_EQUAL(hoopRecords.size(), 100);
    CHECK_EQUAL(findGarments.size(), 48);
    std::set<uint32_t> items;
    for (const FindGarment &find : findGarments) {
        items.insert(find.item);
    }
    CHECK_EQUAL(items.size(), 48U);
}

TEST(repairsWhatWasUnlockedBefore) {
    test::start("");
    fillCloset(100, 48);
    hoopStats[0x3e112002] = 1; /* the one that they really scored at */
    hoopStats[0x57682bab] = 1;
    hang(findGarments[0].wearer == Wearer::Lucia ? 1 : 0, findGarments[0].item, findGarments[0].slot); /* and really found */
    const int32_t jasons = garmentsOf(Wearer::Jason, 48);
    const int32_t lucias = garmentsOf(Wearer::Lucia, 48);
    openUnlockPage();
    CHECK(test::choose("Repair hoops, watches and clothes"));
    play(1500);
    CHECK_EQUAL(hoopsScored(), 100);
    CHECK_EQUAL(hoopStats[0x57682bab], 100);
    CHECK(test::game.help.find("Hoops the game counts: 100.") != std::string::npos);
    CHECK(test::game.help.find("For Lucia: " + std::to_string(lucias) + ". Switch to Lucia") != std::string::npos);
    CHECK_EQUAL(static_cast<int32_t>(closet.added[0].size()), jasons);
    CHECK(closet.added[1].empty());
    playAs(1);
    CHECK(test::choose("Repair hoops, watches and clothes"));
    play(1500);
    checkClothes(0, 48);
    CHECK_EQUAL(closet.asked.size(), 47U); /* nobody gets a second one */
    CHECK(test::game.help.find("Watches and clothes added: " + std::to_string(lucias) + ".") != std::string::npos);
    CHECK(test::game.help.find("Switch to") == std::string::npos);
    CHECK(test::choose("Repair hoops, watches and clothes"));
    play(300);
    CHECK_EQUAL(closet.asked.size(), 47U);
}

TEST(repairOnlyTouchesWhatIsFound) {
    test::start("");
    fillCloset(12, 5);
    hoopStats[0x57682bab] = 40; /* never down */
    openUnlockPage();
    for (const int32_t who : {0, 1}) {
        playAs(who);
        CHECK(test::choose("Repair hoops, watches and clothes"));
        play(300);
    }
    CHECK_EQUAL(hoopsScored(), 12);
    CHECK_EQUAL(hoopStats[0x57682bab], 40);
    checkClothes(0, 5);
}

TEST(saysWhenTheWardrobeTakesNothing) {
    for (const bool loses : {false, true}) {
        test::start("");
        fillCloset(3, 6);
        closet.loses = loses;
        closet.refuses = !loses;
        isStatDeaf = true;
        const int32_t jasons = garmentsOf(Wearer::Jason, 6);
        openUnlockPage();
        CHECK(test::choose("Repair hoops, watches and clothes"));
        play(600);
        CHECK_EQUAL(static_cast<int32_t>(closet.asked.size()), jasons); /* once each */
        CHECK(test::game.help.find("Hoops the game counts: 0. Watches and clothes added: 0. Refused: " + std::to_string(jasons) +
                                   ".") != std::string::npos);
    }
}

TEST(aLostWardrobeIsLeftAlone) {
    test::start("");
    fillCloset(0, 2);
    closet.root.childCount = 0;
    openUnlockPage();
    CHECK(test::choose("Repair hoops, watches and clothes"));
    play(200);
    CHECK_EQUAL(closet.asked.size(), 0U);
}

TEST(unlockingCountsHoopsAndFillsTheWardrobe) {
    test::start("unlock_shows_each=0");
    fillCloset(1, 0);
    hoopStats[hoopRecords[0]] = 1;
    hoopStats[0x57682bab] = 1;
    openUnlockPage();
    CHECK(test::choose("Unlock every list"));
    CHECK(test::choose("Unlock every list"));
    play(4000);
    CHECK_EQUAL(countFinds().found, 148);
    CHECK_EQUAL(hoopsScored(), 100);
    CHECK_EQUAL(hoopStats[0x57682bab], 100);
    const int32_t jasons = garmentsOf(Wearer::Jason, 48);
    CHECK_EQUAL(static_cast<int32_t>(closet.added[0].size()), jasons);
    CHECK(test::game.help.find("For the wardrobe: " + std::to_string(jasons) + ".") != std::string::npos);
    CHECK(test::game.help.find("For Lucia: " + std::to_string(48 - jasons) + ". Switch to Lucia") != std::string::npos);
    playAs(1);
    CHECK(test::choose("Repair hoops, watches and clothes"));
    play(1500);
    checkClothes(0, 48);
}
