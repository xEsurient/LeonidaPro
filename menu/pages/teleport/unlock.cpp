#include "teleport/unlock.hpp"

#include "common/second_press.hpp"
#include "teleport/find_items.hpp"
#include "teleport/find_rewards.hpp"
#include "teleport/finds.hpp"
#include "teleport/place_counts.hpp"
#include "teleport/place_list.hpp"

using namespace ol;

namespace {

/* --- The lists that the game keeps a record of ------------------------------------------------- */

constexpr int32_t mostLists = placeListCount;
const CatalogGroup *lists[mostLists];
const char *listNames[mostLists + 1] = {"-", nullptr};
int32_t listCount;
int32_t chosenList;
bool showsEach;

/* For a list whose places are not all known by their records. */
const FindKind *kindOf(const CatalogGroup &group) {
    for (const FindKind &kind : findKinds) {
        if (kind.isWholeList && sameText(kind.name, group.name)) {
            return &kind;
        }
    }
    return nullptr;
}

bool contains(List<const uint32_t> records, uint32_t wanted) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const uint32_t record : records) {
        if (record == wanted) {
            return true;
        }
    }
    return false;
}

FindCount countIn(const CatalogGroup &group) {
    if (const FindKind *kind = kindOf(group)) {
        return countFinds(kind->records);
    }
    /* Two pins can be of the same thing, which counts once. */
    constexpr int32_t mostRecords = 1024;
    static uint32_t records[mostRecords];
    int32_t used = 0;
    FindCount count;
    for (const CatalogEntry &entry : group.entries) {
        const uint32_t record = recordOf(entry);
        if (record != 0 && used < mostRecords && !contains({records, used}, record)) {
            records[used++] = record;
            count.all++;
            const FindCount one = countFinds({&record, 1});
            count.found += one.found;
            count.sold += one.sold;
        }
    }
    return count;
}

void readLists() {
    if (listCount != 0) {
        return;
    }
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            bool isKept = kindOf(group) != nullptr;
            for (const CatalogEntry &entry : group.entries) {
                isKept = isKept || hasFind(entry);
            }
            if (isKept && listCount < mostLists) {
                lists[listCount] = &group;
                listNames[listCount++] = group.name;
            }
        }
    }
    listNames[listCount == 0 ? 1 : listCount] = nullptr;
}

/* --- Unlocking --------------------------------------------------------------------------------- */

class Unlocker {
  public:
    [[nodiscard]] bool isOn() const { return static_cast<bool>(task_); }

    /* From one list up to another, at most so many finds. */
    void start(int32_t first, int32_t end, int32_t most) {
        list_ = first;
        end_ = end;
        most_ = most;
        entry_ = done_ = skipped_ = missing_ = given_ = clothes_ = others_ = refused_ = 0;
        other_ = nullptr;
        task_ = Scheduler::every({.seconds = showsEach ? 1.5F : 0.25F}, [] { unlocker.step(); });
        step();
    }

    void stop(const char *why) {
        static char text[384];
        task_.cancel();
        TextWriter out(text);
        out.append(why, " Unlocked: ", done_, ".");
        if (given_ > 0) {
            out.append(" Items to sell: ", given_, ".");
        }
        if (clothes_ > 0) {
            out.append(" For the wardrobe: ", clothes_, ".");
        }
        if (others_ > 0) {
            out.append(" For ", other_, ": ", others_, ". Switch to ", other_, " and press Repair hoops, watches and clothes.");
        }
        if (refused_ > 0) {
            out.append(" No room for: ", refused_, ".");
        }
        if (skipped_ > 0) {
            out.append(" Left out, because the game cannot mark them: ", skipped_, ".");
        }
        if (missing_ > 0) {
            out.append(" Not in the game's list: ", missing_, ".");
        }
        showHelp(out.text());
        char line[416];
        TextWriter(line).append("unlock: end: ", text);
        log(line);
    }

    void reset() { task_.cancel(); }

    static Unlocker &one() { return unlocker; }

  private:
    void step() {
        while (list_ < end_) {
            const List<const CatalogEntry> entries = lists[list_]->entries;
            const FindKind *const kind = kindOf(*lists[list_]);
            const int32_t size = kind != nullptr ? kind->records.size() : entries.size();
            while (entry_ < size) {
                const int32_t index = entry_++;
                const ScriptScope script; /* if there is one; marking also works without */
                const Unlock result =
                    kind != nullptr ? unlockRecord(kind->records[index], showsEach) : unlockFind(entries[index], showsEach);
                tell(kind != nullptr ? kind->name : entries[index].name, kind != nullptr ? index + 1 : 0, result);
                if (result == Unlock::Done) {
                    giveItem(kind != nullptr ? kind->records[index] : recordOf(entries[index]));
                    if (++done_ >= most_) {
                        stop("Done.");
                    }
                    return;
                }
                if (result == Unlock::Failed) {
                    stop("The game did not accept one, so this stops here.");
                    return;
                }
                skipped_ += result == Unlock::Skipped ? 1 : 0;
                missing_ += result == Unlock::Missing ? 1 : 0;
            }
            list_++;
            entry_ = 0;
        }
        stop("Nothing is left here.");
    }

    /* Who finds one also gets the thing itself, to sell or wear it. A hoop counts as one that they scored at. */
    void giveItem(uint32_t record) {
        if (isHoop(record)) {
            settleHoops();
            return;
        }
        if (const char *other = waitsForOther(record)) {
            other_ = other;
            others_++;
        }
        const ItemGift garment = giveGarmentOf(record);
        clothes_ += garment == ItemGift::Given ? 1 : 0;
        refused_ += garment == ItemGift::Refused ? 1 : 0;
        const ItemGift gift = giveItemOf(record);
        given_ += gift == ItemGift::Given ? 1 : 0;
        refused_ += gift == ItemGift::Refused ? 1 : 0;
    }

    /* For the log. Most of a list may be found already or have no record, so that is left out. */
    static void tell(const char *name, int32_t number, Unlock result) {
        constexpr const char *results[] = {"done", "already", "unknown", "not in the game's list", "skipped", "failed"};
        if (result != Unlock::Already && result != Unlock::Unknown) {
            char text[128];
            TextWriter out(text);
            out.append("unlock: ", name);
            if (number != 0) {
                out.append(" ", number);
            }
            out.append(": ", results[static_cast<int32_t>(result)]);
            log(text);
        }
    }

    static Unlocker unlocker;
    Task task_;
    int32_t list_ = 0;
    int32_t end_ = 0;
    int32_t entry_ = 0;
    int32_t most_ = 0;
    int32_t done_ = 0;
    int32_t skipped_ = 0;
    int32_t missing_ = 0;
    int32_t given_ = 0;
    int32_t clothes_ = 0;
    int32_t others_ = 0; /* clothes for whoever is not played now */
    const char *other_ = nullptr;
    int32_t refused_ = 0;
};

constinit Unlocker Unlocker::unlocker;

/* False when there is nothing to work with. A press while it runs only stops it. */
bool isReady() {
    if (Unlocker::one().isOn()) {
        Unlocker::one().stop("Stopped.");
        return false;
    }
    if (listCount == 0 || countFinds().all == 0) {
        showHelp("The game has no list of finds now. Try again when your save is loaded.");
        return false;
    }
    return true;
}

constexpr int32_t noLimit = 1'000'000;

void unlockNext() {
    if (isReady()) {
        Unlocker::one().start(chosenList, chosenList + 1, 1);
    }
}

void unlockList() {
    static SecondPress second;
    char question[160]; /* with the name, as the row can be used from somewhere else, where the list is not shown */
    TextWriter(question).append("This cannot be undone. Press again to unlock the whole list: ", listNames[chosenList], ".");
    if (Unlocker::one().isOn() || second.confirms(question)) {
        if (isReady()) {
            Unlocker::one().start(chosenList, chosenList + 1, noLimit);
        }
    }
}

void unlockAll() {
    static SecondPress second;
    if (Unlocker::one().isOn() || second.confirms("This cannot be undone. Press again to unlock every list.")) {
        if (isReady()) {
            Unlocker::one().start(0, listCount, noLimit);
        }
    }
}

void writeCount(TextWriter &out) {
    if (listCount == 0) {
        out.append("-");
        return;
    }
    const FindCount count = countIn(*lists[chosenList]);
    out.append(count.found, " of ", count.all);
    if (count.sold > 0) {
        out.append(", ", count.sold, " sold");
    }
}

template <SaleKind kind> void give() {
    if (Unlocker::one().isOn()) {
        showHelp("Wait until the unlocking is done.");
        return;
    }
    giveSaleItems(kind);
}

void repair() {
    if (Unlocker::one().isOn()) {
        showHelp("Wait until the unlocking is done.");
        return;
    }
    repairFinds();
}

constexpr Setting settings[] = {{"unlock_shows_each", showsEach, true}};

constexpr Item items[] = {
    Section("Save your game in another slot first"),
    Choice("List", chosenList, listNames),
    Info("Found", writeCount).needs(needs<menu::addresses::discoverables>),
    Action("Unlock the next one", unlockNext)
        .icon(icons::lock)
        .about("Only the next one in this list. The game shows its own message.")
        .needs(needs<unlockNeeds>),
    Action("Unlock this whole list", unlockList)
        .about("One after the other. Press again to stop. May give trophies.")
        .needs(needs<unlockNeeds>),
    Action("Unlock every list", unlockAll)
        .about("All the lists, one after the other. Press again to stop. May give trophies.")
        .needs(needs<unlockNeeds>),
    Toggle("Show the game's message for each", showsEach).about("Off is six times as fast."),
    Section("Get what counts as found"),
    Action("Repair hoops, watches and clothes", repair)
        .about("The game then counts the hoops you unlocked. Watches and clothes go to whoever you play: do it as Jason and as Lucia.")
        .needs(needs<hoopNeeds>),
    Action("Give me Kenton's treasures", give<SaleKind::Treasure>)
        .about("Every one that counts as found and that you neither carry nor sold, so that you can sell it.")
        .needs(needs<saleNeeds>),
    Action("Give me the meteorites", give<SaleKind::Meteorite>)
        .about("As many as count as found. When there is no room for all, sell them and press again.")
        .needs(needs<saleNeeds>),
    Action("Give me the gold doubloons", give<SaleKind::Doubloon>)
        .about("As many as count as found. When there is no room for all, sell them and press again.")
        .needs(needs<saleNeeds>),
    Action("Give me the cards", give<SaleKind::Card>)
        .about("Every one that counts as found and you do not carry. This may take some minutes. Press again to stop.")
        .needs(needs<saleNeeds>),
};

} // namespace

void stopUnlocking() {
    Unlocker::one().reset();
    resetSaleItems();
    resetFindRepair();
}

/* The next save must not get the rest. */
constexpr Events unlockEvents = {.playEnded = stopUnlocking};

const Feature unlockFeature = {
    .settings = settings,
    .init =
        [] {
            listCount = 0;
            chosenList = 0;
            resetSaleItems();
            resetFindRepair();
        },
    .events = &unlockEvents,
    .stop = stopUnlocking,
};

const Page unlockPage = {
    .title = "Unlock collectibles",
    .items = items,
    .opened = [](const Page & /*page*/) { readLists(); },
    .hasFixedRows = true,
};
