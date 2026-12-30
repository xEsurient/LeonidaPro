#include "missions/story_watch.hpp"

#include "missions/mission_list.hpp"

using namespace ol;

namespace {

/* Those without a place or a person that starts them, in the lists of 01.003.001, and the four ways of Behind on
 * Payments. The numbers are the keys of their titles, which are the same in every version. */
constexpr uint32_t startedByStory[] = {
    0x62131f35, 0x98c85f2a,                         /* Prologue */
    0x03da4607,                                     /* Gone Fishing */
    0x7e930962,                                     /* Coming Home */
    0x1a05c1ab,                                     /* Home Sweet Home */
    0x69342474,                                     /* Building a Life */
    0xf59bc26a,                                     /* Discharge Time */
    0x3c9b93b4,                                     /* What's in the Bag? */
    0xbcb712d0,                                     /* Daily Driver */
    0x2c9251ad,                                     /* Coffee Break */
    0x9d45afc5,                                     /* Overnight Charges */
    0xcc9c15c2, 0x7d0390a1, 0xd87e30f8, 0x5c0b9ce8, /* Behind on Payments */
    0x44457a80,                                     /* Welcome to Vice City */
    0xde5b4ebf, 0x490f4e0d,                         /* Dubious Provenance */
    0x04914e8d,                                     /* Here, Kitty Kitty */
    0x5288aa0f,                                     /* Security Expert */
    0x32367abd,                                     /* Ocean Beach */
    0x2fad3b86,                                     /* Child's Play */
    0x0044803f,                                     /* Another Life */
    0x34a82283,                                     /* Starting From Zero */
    0x5f04e6e1,                                     /* Bird in the Hand */
    0x74367573,                                     /* Taking Liberties */
    0x050f6e37,                                     /* Operation Savage Glory */
    0xb55619a6,                                     /* Honest Abe */
    0x14108683, 0x9fd04b65, 0x9530ab91, 0xf8fb7acc, 0x96f9a142, /* The End of the Road */
};

enum State : uint8_t { Open = 1U << 0U, HeldBack = 1U << 1U, Done = 1U << 2U, IsMission = 1U << 3U, Moves = 1U << 4U };

/* Shops and places are marked as seen or robbed all the time, so for them it is only whether they are open. */
uint8_t stateOf(const RecordState &record) {
    uint32_t state = 0;
    state |= record.part.isOpen() ? Open : 0U;
    state |= record.part.isHeldBack() ? HeldBack : 0U;
    if (record.isMission) {
        state |= IsMission;
        state |= (record.part.flags & missionDoneBit) != 0 ? Done : 0U;
    }
    return static_cast<uint8_t>(state);
}

/* A number that differs with every bit, so that the sum of all says whether one changed. */
uint32_t mixed(uint32_t key, uint8_t state) {
    uint32_t value = (key ^ (state * 0x9e3779b9U)) * 0x85ebca6bU;
    value ^= value >> 13U;
    value *= 0xc2b2ae35U;
    return value ^ (value >> 16U);
}

int64_t moneyOf(Account account) {
    return areKnown(needs<Player::moneyNeeds>) ? Player::current().money(account) : 0;
}

void writeCount(TextWriter &out, int32_t count, const char *one, const char *several) {
    out.append(count, count == 1 ? one : several);
}

} // namespace

bool isStartedByPlayer(uint32_t record) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const uint32_t other : startedByStory) {
        if (other == record) {
            return false;
        }
    }
    return true;
}

bool StoryWatch::take(uint32_t mission) {
    drop();
    struct Taking {
        StoryWatch *watch;
        uint32_t mission;
        bool fits;
    } taking = {.watch = this, .mission = mission, .fits = true};
    visitRecords(
        [](const RecordState &record, void *context) {
            auto &into = *static_cast<Taking *>(context);
            StoryWatch &watch = *into.watch;
            if (record.part.record == into.mission) {
                return;
            }
            if (watch.size_ == most) {
                into.fits = false;
                return;
            }
            watch.keys_[watch.size_] = record.part.record;
            watch.states_[watch.size_++] = stateOf(record);
        },
        &taking);
    if (!taking.fits || size_ == 0) {
        size_ = 0;
        return false;
    }
    saved_[OnField] = 1;
    saved_[MissionField] = mission;
    const Sums sums = sum();
    saved_[MissionsField] = sums.missions;
    saved_[PlacesField] = sums.places;
    saved_[CashField] = static_cast<uint32_t>(moneyOf(Account::Cash));
    saved_[BankField] = static_cast<uint32_t>(moneyOf(Account::Bank));
    result_ = Result::None;
    isPast_ = false;
    return true;
}

void StoryWatch::drop() {
    for (uint32_t &field : saved_) {
        field = 0;
    }
    size_ = 0;
    checksLeft_ = 0;
}

StoryWatch::Sums StoryWatch::sum() const {
    struct Adding {
        Sums sums;
        uint32_t mission;
    } adding = {.sums = {}, .mission = saved_[MissionField]};
    visitRecords(
        [](const RecordState &record, void *context) {
            auto &into = *static_cast<Adding *>(context);
            if (record.part.record != into.mission) {
                (record.isMission ? into.sums.missions : into.sums.places) +=
                    mixed(record.part.record, stateOf(record));
            }
        },
        &adding);
    return adding.sums;
}

bool StoryWatch::hasOtherChanged() {
    const Sums now = sum();
    return now.missions != saved_[MissionsField] || now.places != saved_[PlacesField];
}

void StoryWatch::learnOwnChanges() {
    struct Learning {
        StoryWatch *watch;
        int32_t next;
    } learning = {.watch = this, .next = 0};
    if (size_ == 0 || isComparing()) {
        return;
    }
    visitRecords(
        [](const RecordState &record, void *context) {
            auto &at = *static_cast<Learning *>(context);
            StoryWatch &watch = *at.watch;
            /* In the same order, and one that is not found where it was is left as it is. */
            if (record.part.record == watch.saved_[MissionField]) {
                return;
            }
            const int32_t index = at.next++;
            if (record.isMission || index >= watch.size_ || watch.keys_[index] != record.part.record) {
                return;
            }
            uint8_t &state = watch.states_[index];
            if ((state & Moves) == 0 && state != stateOf(record)) {
                state |= Moves;
            }
        },
        &learning);
}

void StoryWatch::giveUp() {
    drop();
    result_ = Result::NotCompared;
}

void StoryWatch::compareSoon(bool tell) {
    constexpr int32_t checks = 8;
    checksLeft_ = checks;
    tells_ = tell;
}

/* The game keeps them in the same order, so the next one is nearly always the one that is looked for. */
void StoryWatch::compareEach() {
    struct Comparing {
        StoryWatch *watch;
        int32_t next;
    } comparing = {.watch = this, .next = 0};
    visitRecords(
        [](const RecordState &record, void *context) {
            auto &at = *static_cast<Comparing *>(context);
            StoryWatch &watch = *at.watch;
            const uint32_t key = record.part.record;
            if (key == watch.saved_[MissionField]) {
                return;
            }
            uint8_t before = record.isMission ? IsMission : 0; /* a new one counts when it is open or done */
            for (int32_t i = 0; i < watch.size_; i++) {
                const int32_t index = (at.next + i) % watch.size_;
                if (watch.keys_[index] == key) {
                    before = watch.states_[index];
                    at.next = index + 1;
                    break;
                }
            }
            if (before == stateOf(record) || (before & Moves) != 0) {
                return;
            }
            if (!record.isMission) {
                watch.places_++;
                return;
            }
            if (watch.missions_ < mostNames) {
                watch.names_[watch.missions_] = key;
            }
            watch.missions_++;
        },
        &comparing);
}

void StoryWatch::compare() {
    missions_ = 0;
    places_ = 0;
    /* The lower halves are enough for the difference. */
    money_ = static_cast<int32_t>(static_cast<uint32_t>(moneyOf(Account::Cash)) - saved_[CashField]);
    money_ += static_cast<int32_t>(static_cast<uint32_t>(moneyOf(Account::Bank)) - saved_[BankField]);
    result_ = Result::Known;
    isPast_ = false;
    compareEach();
}

void StoryWatch::update() {
    if (!isComparing() || --checksLeft_ > 0) {
        return;
    }
    compare();
    drop();
    char line[120];
    log(TextWriter(line).append("mission: compared the story, missions ", missions_, ", places ", places_).text());
    if (tells_) {
        char text[240];
        TextWriter out(text);
        out.append("After the replay: ");
        writeResult(out);
        out.append(". Now load the manual save you made before it.");
        showHelp(text);
    }
}

void StoryWatch::playEnded() {
    if (isComparing()) {
        giveUp();
    }
    isPast_ = true;
}

void StoryWatch::writeResult(TextWriter &out) const {
    if (isComparing()) {
        out.append("comparing");
        return;
    }
    if (result_ == Result::None) {
        out.append("nothing compared yet");
        return;
    }
    if (result_ == Result::NotCompared) {
        out.append("not compared, as a save was loaded or the menu started since");
        return;
    }
    if (isPast_) {
        out.append("before the last load: ");
    }
    if (missions_ == 0) {
        out.append("no other mission changed");
    } else {
        writeCount(out, missions_, " other mission", " other missions");
        out.append(" changed");
        const char *before = " (";
        for (int32_t i = 0; i < missions_ && i < mostNames; i++) {
            if (const char *const name = gameText(names_[i])) {
                out.append(before, name);
                before = ", ";
            }
        }
        out.append(before[0] == ',' ? ")" : "");
    }
    if (places_ > 0) {
        out.append(", ");
        writeCount(out, places_, " place", " places");
        out.append(" opened or closed");
    }
    if (money_ != 0) {
        out.append(", money ", money_ > 0 ? "+$" : "-$", money_ > 0 ? money_ : -money_);
    }
}
