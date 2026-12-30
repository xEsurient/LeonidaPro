#include "teleport/check_marks.hpp"

#include "common/common.hpp"
#include "common/second_press.hpp"
#include "teleport/finds.hpp"
#include "teleport/place_counts.hpp"
#include "teleport/place_search.hpp"

using namespace ol;

namespace places {

static_assert(placeIdCount <= mostPlaces);
uint32_t doneBits[mostPlaces / bitsEach];
uint32_t visitedBits[mostPlaces / bitsEach];
uint32_t markVersion[1];
int32_t skips = 1;
uint32_t findsSeen;

namespace {

bool isVisited(const CatalogEntry &entry) {
    return entry.id < mostPlaces && ((visitedBits[entry.id / bitsEach] >> (entry.id % bitsEach)) & 1U) != 0;
}

/* Where the menu took the player, until they have been there for some seconds. */
struct Visit {
    const CatalogEntry *entry = nullptr;
    uint64_t since = 0;
} visit;

/* The nearest thing that the game just marked as found, when the menu does not know which one its record is. Only what is
 * found, not shops and the like, and nothing whose own record says otherwise. */
const CatalogEntry *findNearby(float &distance) {
    constexpr float seenFrom = 20.0F;
    constexpr float reach = 6.0F;
    constexpr float floorHeight = 5.0F;
    const Vec3 player = Player::current().position();
    const CatalogEntry *nearest = nullptr;
    eachPlace(
        [&](const CatalogEntry &entry) {
            const Vec3 way = spotOf(entry) - player;
            const float away = way.horizontalLength();
            if (away > seenFrom || (nearest != nullptr && away >= distance) || isDone(entry) || hasFind(entry)) {
                return;
            }
            const Kind kind = kindOf(entry);
            const bool isSeen = kind == Kind::Scan || kind == Kind::Thing || kind == Kind::Wall;
            const bool isOtherFloor = way.z > noHeight / 2.0F && __builtin_fabsf(way.z) > (isSeen ? seenFrom : floorHeight);
            if ((!isSeen && away > reach) || isOtherFloor) {
                return;
            }
            nearest = &entry;
            distance = away;
        },
        sectionsWithFinds);
    return nearest;
}

} // namespace

bool isDone(const CatalogEntry &entry) {
    return entry.id < mostPlaces && ((doneBits[entry.id / bitsEach] >> (entry.id % bitsEach)) & 1U) != 0;
}

void setDone(const CatalogEntry &entry, bool done) {
    if (entry.id < mostPlaces) {
        const uint32_t bit = 1U << (entry.id % bitsEach);
        uint32_t &bits = doneBits[entry.id / bitsEach];
        bits = done ? bits | bit : bits & ~bit;
    }
}

bool isSkipped(const CatalogEntry &entry) {
    constexpr int32_t foundOnes = 1;
    constexpr int32_t visitedToo = 2;
    return (skips >= foundOnes && isDone(entry)) || (skips == visitedToo && isVisited(entry));
}

int32_t countDone(const CatalogGroup &group) {
    int32_t count = 0;
    for (const CatalogEntry &entry : group.entries) {
        count += isDone(entry) ? 1 : 0;
    }
    return count;
}

int32_t markFinds() {
    int32_t marked = 0;
    eachPlace([&marked](const CatalogEntry &entry) {
        if (!isDone(entry) && isFound(entry)) {
            setDone(entry, true);
            marked++;
        }
    });
    for (const FindKind &kind : findKinds) { /* when all are found, it does not matter which is which */
        const FindCount count = countFinds(kind.records);
        if (count.all != kind.records.size() || count.found != count.all) {
            continue;
        }
        for (const uint16_t id : kind.entries) {
            const CatalogEntry entry = {.name = "", .id = id};
            if (!isDone(entry)) {
                setDone(entry, true);
                marked++;
            }
        }
    }
    return marked;
}

uint32_t doneIcon(const CatalogEntry &entry) {
    return isDone(entry) ? icons::check : isVisited(entry) ? icons::eye : 0;
}

int32_t countLinked(const CatalogGroup &group) {
    int32_t count = 0;
    for (const CatalogEntry &entry : group.entries) {
        count += hasFind(entry) ? 1 : 0;
    }
    return count;
}

void markFound(uint32_t record) {
    findsSeen++;
    const uint32_t title = titleOf(record);
    const CatalogEntry *marked = nullptr;
    float distance = 0.0F;
    for (const Find &find : allFinds) { /* a thing can be in two lists */
        const CatalogEntry *const entry = find.record == title ? entryWithId(find.entry) : nullptr;
        if (entry != nullptr) {
            setDone(*entry, true);
            marked = entry;
        }
    }
    const bool isLinked = marked != nullptr;
    if (!isLinked) {
        marked = findNearby(distance);
        if (marked != nullptr) {
            setDone(*marked, true);
        }
    }
    char number[9] = {};
    for (int32_t i = 0; i < 8; i++) {
        number[i] = "0123456789abcdef"[(record >> (28 - (4 * i))) & 0xfU];
    }
    char text[200];
    TextWriter out(text);
    out.append("find: record ", number).append(isLinked ? ", known" : ", not known");
    if (marked != nullptr) { /* with these lines the record can be linked for good */
        out.append(", place ", static_cast<int32_t>(marked->id), " ", marked->name).append(", away by ", static_cast<int32_t>(distance));
    }
    log(text);
}

/* Up to 1.14.0 that of a basketball hoop, up to 1.33.3 that of a card nearby. Their marks may be wrong. */
void dropWrongMarks() {
    constexpr uint32_t version = 2;
    constexpr uint16_t first[] = {3139, 3140, 3151, 3168, 3169, 5123, 5124, 5137, 5140, 5148,
                                  5154, 5160, 5162, 5168, 5178, 5182, 5187, 5191, 7406};
    constexpr uint16_t second[] = {3133, 4476, 4477, 4478, 4481, 4758, 4847, 5064, 5078, 5084, 5085, 5508, 5519, 5539,
                                   5554, 5563, 5573, 5577, 5592, 6860, 6893, 6921, 6922, 6923, 6929, 7331, 7335, 7349,
                                   7370, 7481, 7482, 7488, 7505, 7510, 7621, 7635, 7744, 7935, 7996, 7998, 8054, 8073,
                                   8098, 8114, 10221, 10241};
    const auto drop = [](List<const uint16_t> wrong) {
        for (const uint16_t id : wrong) {
            doneBits[id / bitsEach] &= ~(1U << (id % bitsEach));
        }
    };
    if (markVersion[0] < 1) {
        drop(first);
    }
    if (markVersion[0] < version) {
        drop(second);
        markVersion[0] = version;
    }
}

void startVisit(const CatalogEntry &entry) {
    visit = {.entry = entry.id < mostPlaces ? &entry : nullptr};
}

void updateVisit() {
    constexpr uint64_t longEnough = 5'000'000; /* microseconds */
    constexpr float close = 25.0F;
    if (visit.entry == nullptr) {
        return;
    }
    const uint64_t now = clockMicroseconds();
    if (Player::isTeleporting() || visit.since == 0) {
        visit.since = now;
    } else if (now - visit.since > longEnough) {
        if ((Player::current().position() - spotOf(*visit.entry)).horizontalLength() < close) {
            visitedBits[visit.entry->id / bitsEach] |= 1U << (visit.entry->id % bitsEach);
        }
        visit = {};
    }
}

void forgetVisit() {
    visit = {};
}

/* --- The page -------------------------------------------------------------------------------------- */

namespace {

void readFinds() {
    const FindCount count = countFinds();
    if (count.all == 0) {
        showHelp("The game has no list of finds now. Try again when your save is loaded.");
        return;
    }
    const int32_t marked = markFinds();
    static char text[96];
    showHelp(TextWriter(text).append("New check marks: ", marked, ". The game counts ", count.found, " of ", count.all, " finds.").text());
}

void forgetMarks() {
    static SecondPress second;
    if (!second.confirms("Press again to take away all check marks and eyes. What the game has on record comes back.")) {
        return;
    }
    for (uint32_t &bits : doneBits) {
        bits = 0;
    }
    for (uint32_t &bits : visitedBits) {
        bits = 0;
    }
    markFinds();
    showHelp("The marks are gone.");
}

void writeFinds(TextWriter &out) {
    const FindCount count = countFinds();
    if (count.all == 0) {
        out.append("No save is loaded");
    } else {
        out.append(count.found, " of ", count.all);
    }
}

/* How many the game counts, for the kind at this index. */
template <int32_t index> void writeKind(TextWriter &out) {
    const FindCount count = countFinds(findKinds[index].records);
    if (count.all == 0) {
        out.append("-");
    } else {
        out.append(count.found, " of ", count.all);
    }
}

constexpr Item markItems[] = {
    Info("The game counts", writeFinds)
        .about("Everything it keeps a record of in this save: scans, cards, relics, doubloons, hoops and more.")
        .needs(needs<menu::addresses::discoverables>),
    Action("Update the check marks", readFinds)
        .about("Reads the game's records now. The menu also does this when you open the lists.")
        .needs(needs<menu::addresses::discoverables>),
    Section("Counted by the game, without places"),
    Info("Cocaine Flamingos", writeKind<0>)
        .about("The game says how many of these you have, but not which. All their places get the mark when you have them all."),
    Info("Meteorites", writeKind<1>),
    Info("Street Art", writeKind<2>),
    Info("No Flusher Tags", writeKind<3>),
    Info("Billboards and Murals", writeKind<4>),
    Info("Luxury Watches", writeKind<5>),
    Info("Hats, glasses and masks", writeKind<6>),
    Info("Styling magazines", writeKind<7>),
    Info("Tattoo magazines", writeKind<8>),
    Section("What the marks mean"),
    Info("Check mark", [](TextWriter &out) { out.append("Found"); })
        .icon(icons::check)
        .about("The game has it on record, it was counted while you stood there, or you marked it yourself."),
    Info("Eye", [](TextWriter &out) { out.append("Visited"); })
        .icon(icons::eye)
        .about("The menu took you there, but does not know whether you found it. Mark it under Go through a list."),
    Section("Start over"),
    Action("Take all marks away", forgetMarks).about("For another save. What the game has on record comes back at once."),
};

} // namespace

const Page marksPage = {.title = "Check marks", .items = markItems, .hasFixedRows = true};

} // namespace places
