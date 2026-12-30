#include "core/after_script.hpp"

#include "core/atomic.hpp"
#include "core/leaving.hpp"
#include "core/script_slot.hpp"
#include "ol/after_script.hpp"
#include "ol/game.hpp"
#include "ol/log.hpp"
#include "ol/memory.hpp"
#include "ol/native.hpp"
#include "ol/text.hpp"
#include "ol/visit.hpp"

namespace ol {

namespace {

/* Every object starts with a pointer to the functions of its class. The list of the class itself cannot be written to, so
 * one object, the main script, gets a copy of it with the core's function in one place. All else stays the game's. */
constexpr int32_t wordsBefore = 2; /* what the game's compiler puts before a list */
constexpr int32_t mostFunctions = 14;
constexpr int32_t runAt = 4; /* the function that runs a script for a frame */

uintptr_t table[wordsBefore + mostFunctions];

struct Wish {
    ScriptTask task;
    uint32_t askedAt; /* a paced frame */
};

constexpr int32_t mostWishes = 4;
Wish wishes[mostWishes];

Atomic<uintptr_t> hooked; /* the object, or 0 */
Atomic<uint32_t> runs;    /* how often the script ran since */
uint32_t seenRuns;
uint32_t ranAt;    /* a paced frame */
uint32_t lookedAt; /* the same */
bool isRunning;    /* the runs came until a moment ago */
bool isRefused;
int32_t lines;

void tell(const char *text, uint32_t number) {
    constexpr int32_t mostLines = 12;
    if (lines < mostLines) {
        lines++;
        char line[128];
        log(TextWriter(line).append(text, static_cast<int32_t>(number)).text());
    }
}

uintptr_t ownTable() {
    return reinterpret_cast<uintptr_t>(&table[wordsBefore]);
}

uint32_t numberOf(uintptr_t script) {
    constexpr uintptr_t numberAt = 0x350;
    return memory::read<uint32_t>(script + numberAt);
}

/* In place of the game's own function, which gets all that this one got. */
uint64_t runScript(uint64_t script, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, double g, double h, double i,
                   double j, double k, double l, double m, double n) {
    const Visit visit;
    const auto *const functions = reinterpret_cast<const uintptr_t *>(addresses::scriptThreadClass.get());
    const auto run = reinterpret_cast<decltype(&runScript)>(functions[runAt]);
    const uint64_t result = run(script, b, c, d, e, f, g, h, i, j, k, l, m, n);
    if (script == hooked.load()) {
        runs.store(runs.load() + 1);
        followScript();
    }
    return result;
}

/* Only when the game's list is as it was looked at. Another tool may have changed it. */
bool makeTable() {
    const uintptr_t functions = addresses::scriptThreadClass.get();
    memory::readBytes(functions - (wordsBefore * sizeof(uintptr_t)), table, sizeof table);
    uintptr_t &run = table[wordsBefore + runAt];
    if (run != addresses::scriptRoutine.get()) {
        char line[128];
        log(TextWriter(line).append("script: not as expected, holds ", Hex{run}, ", so nothing runs after it").text());
        return false;
    }
    run = reinterpret_cast<uintptr_t>(&runScript);
    return true;
}

void unhook() {
    const uintptr_t script = hooked.exchange(0);
    if (script != 0 && memory::read<uintptr_t>(script) == ownTable()) {
        memory::write<uintptr_t>(script, addresses::scriptThreadClass.get());
    }
    isRunning = false;
}

void hook(uintptr_t script) {
    if (table[wordsBefore + runAt] == 0 && !makeTable()) {
        isRefused = true;
        return;
    }
    hooked.store(script);
    seenRuns = runs.load();
    ranAt = pacedFrames();
    if (memory::read<uintptr_t>(script) == addresses::scriptThreadClass.get() && !memory::write<uintptr_t>(script, ownTable())) {
        hooked.store(0);
        isRefused = true;
        log("script: its object cannot be written to, so nothing runs after it");
    }
}

bool isAnyWished() {
    constexpr uint32_t lasts = 30; /* paced frames */
    bool isAny = false;
    for (Wish &wish : wishes) {
        if (wish.task && pacedFrames() - wish.askedAt > lasts) {
            wish.task = nullptr;
        }
        isAny = isAny || wish.task;
    }
    return isAny;
}

/* Whether the runs come, for those who ask and for the log. */
void watchRuns() {
    constexpr uint32_t patience = 15; /* paced frames */
    const uint32_t now = runs.load();
    if (now != seenRuns) {
        seenRuns = now;
        ranAt = pacedFrames();
        if (!isRunning) {
            isRunning = true;
            tell("script: tasks run after number ", numberOf(hooked.load()));
        }
    } else if (isRunning && pacedFrames() - ranAt > patience) {
        isRunning = false;
        tell("script: no run any more after number ", numberOf(hooked.load()));
    }
}

} // namespace

void resetAfterScript() {
    __builtin_memset(table, 0, sizeof table);
    __builtin_memset(wishes, 0, sizeof wishes);
    hooked.store(0);
    runs.store(0);
    seenRuns = ranAt = lookedAt = 0;
    isRunning = isRefused = false;
    lines = 0;
}

bool isOwnScriptTable(uintptr_t address) {
    return address == ownTable();
}

void updateAfterScript() {
    constexpr uint32_t framesBetween = 15; /* paced ones */
    if (isLeaving() || !isAnyWished()) {
        unhook();
        return;
    }
    if (isRefused || !addresses::scriptRoutine.isKnown() || !addresses::scriptThreads.isKnown() ||
        !addresses::scriptThreadClass.isKnown()) {
        return;
    }
    /* A script that ended leaves its object for the next one, so the oldest one is looked up now and then. */
    if (hooked.load() == 0 || pacedFrames() - lookedAt >= framesBetween) {
        lookedAt = pacedFrames();
        const uintptr_t script = mainScript();
        if (script != hooked.load() || (script != 0 && !isOwnScriptTable(memory::read<uintptr_t>(script)))) {
            unhook(); /* or the game made it anew at the same place */
            if (script != 0) {
                hook(script);
            }
        }
    }
    if (hooked.load() != 0) {
        watchRuns();
    }
}

void runScriptTasks() {
    for (const Wish &wish : wishes) {
        if (wish.task) {
            wish.task();
        }
    }
}

void runAfterScript(ScriptTask task) {
    Wish *free = nullptr;
    for (Wish &wish : wishes) {
        if (wish.task == task) {
            wish.askedAt = pacedFrames();
            return;
        }
        if (!wish.task) {
            free = &wish;
        }
    }
    if (free) {
        *free = {.task = task, .askedAt = pacedFrames()};
    }
}

bool doTasksFollowScript() {
    return isRunning;
}

} // namespace ol
