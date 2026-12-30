#include "people/people.hpp"

#include "common/common.hpp"

using namespace ol;

/* A mark at the place of each bodyguard, moved along. The game refuses one on the person itself (seen on a console). */

bool showsGuards;
int32_t guardColour;

/* The colour belongs to the style, and these are the game's own. The first three have the picture of a friend, purple that of
 * a mission and the rest that of an enemy. Giving a mark another picture (native 0xf812ada38b08b2cd) made it invisible on a
 * console. */
const char *const guardColours[] = {"Teal", "Light blue", "White", "Green", "Yellow", "Pink", "Red", "Blue", "Purple", nullptr};

namespace {

constexpr uint32_t often = 15;     /* paced frames */
constexpr uint32_t moveFrames = 3; /* the same, to move them along */

constexpr uint32_t companion = textKeyOf("blip_style_companion");
constexpr uint32_t styles[] = {
    companion,  textKeyOf("blip_style_friendly"),
    0xe78b6193, /* blip_style_npc_racer */
    0xa68c5f42, 0x20eafa0,
    0x9a7fb0bf, 0x47c4bd84,
    0x29bd62ed, textKeyOf("blip_style_picker_mission_side"),
};
static_assert(count(styles) == count(guardColours) - 1);

/* One after the other, until the game makes a mark. The last is what the menu uses for places too. */
constexpr int32_t ways = 3;
uint32_t styleOf(int32_t way) {
    constexpr uint32_t dot = 0xac3a2a2b;
    if (way == 0) {
        return styles[guardColour >= 0 && guardColour < count(styles) ? guardColour : 0];
    }
    return way == 1 ? companion : dot;
}

struct Mark {
    Person guard;
    uint32_t number = 0; /* the game's, or 0 */
    int32_t way = 0; /* the next one, or that of the mark */

    [[nodiscard]] bool isUsed() const { return guard != Person(); }
};

constexpr int32_t mostMarks = 8;
Mark marks[mostMarks];

/* The native for this only takes away what the same script made, and that is not always the one that runs. */
void takeAway(Mark &mark) {
    constexpr int32_t kind = 16;
    using Lock = void(uintptr_t lock);
    if (mark.number != 0) {
        const uintptr_t lock = addresses::inventoryLock.get();
        addresses::lockEnter.function<Lock>()(lock);
        menu::addresses::mapMarkRemove.function<void(int32_t kind, uint32_t number)>()(kind, mark.number);
        addresses::lockLeave.function<Lock>()(lock);
    }
    mark = {};
}

void add(Mark &mark) {
    const ScriptScope script; /* a mark is a script's, and without one this crashes the game */
    if (!script) {
        return;
    }
    const uint32_t style = styleOf(mark.way);
    char text[96];
    TextWriter(text).append("bodyguard mark: about to add ", mark.way == 0 ? guardColours[guardColour] : "another");
    log(text);
    natives::entityKeep.call(mark.guard, true, 0); /* the game marks only what belongs to a script */
    mark.number = menu::natives::mapMarkAdd.call<uint32_t>(style, mark.guard.position());
    if (mark.number != 0 && gameText(companion) != nullptr) {
        menu::natives::markName.call(mark.number, companion);
    }
    log(mark.number != 0 ? "bodyguard mark: it is there" : "bodyguard mark: the game made none");
    if (mark.number == 0) {
        mark.way++;
    }
}

/* They do not follow by themselves. When the game has lost it, the next way is tried, so that it never fills the
 * map with new ones. */
void moveAlong() {
    const ScriptScope script;
    if (!script) {
        return;
    }
    for (Mark &mark : marks) {
        if (mark.number != 0 && mark.guard &&
            !menu::natives::mapMarkMove.call<bool>(mark.number, mark.guard.position())) {
            mark.number = 0;
            mark.way++;
        }
    }
}

bool hasAny() {
    for (const Mark &mark : marks) {
        if (mark.number != 0) {
            return true;
        }
    }
    return false;
}

bool isWanted(const Person &guard, List<const Person> guards) {
    for (const Person &other : guards) {
        if (other == guard) {
            return showsGuards && guard && guard.isAlive();
        }
    }
    return false;
}

/* The one of a bodyguard, a free one, or nullptr. */
Mark *markFor(const Person &guard) {
    Mark *found = nullptr;
    for (Mark &mark : marks) {
        if (mark.guard == guard) {
            return &mark;
        }
        if (!mark.isUsed() && found == nullptr) {
            found = &mark;
        }
    }
    return found;
}

} // namespace

bool isAnyGuardMarked() {
    return hasAny();
}

void forgetGuardMarks() {
    for (Mark &mark : marks) {
        mark = {};
    }
}

void removeGuardMarks() {
    for (Mark &mark : marks) {
        if (mark.guard) {
            takeAway(mark);
        }
    }
    forgetGuardMarks();
}

void recolourGuards() {
    for (Mark &mark : marks) {
        if (mark.isUsed()) {
            takeAway(mark); /* the next look makes a new one */
        }
    }
}

void updateGuardMarks(List<const Person> guards) {
    if (!areKnown(needs<guardMarkNeeds>)) {
        return;
    }
    if (isEvery(moveFrames) && hasAny()) {
        moveAlong();
    }
    if (!isEvery(often)) {
        return;
    }
    for (Mark &mark : marks) {
        if (mark.isUsed() && !isWanted(mark.guard, guards)) {
            takeAway(mark);
        }
    }
    for (const Person &guard : guards) {
        if (!isWanted(guard, guards)) {
            continue;
        }
        Mark *const mark = markFor(guard);
        if (mark != nullptr && mark->number == 0 && mark->way < ways) {
            mark->guard = guard;
            add(*mark);
        }
    }
}
