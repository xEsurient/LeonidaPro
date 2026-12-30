#include "check.hpp"
#include "game.hpp"

#include "core/after_script.hpp"
#include "core/leaving.hpp"
#include "core/script_slot.hpp"
#include "ol/ol.hpp"

#include <cstring>

using namespace ol;

/* Small tasks right after a run of the game's main script. */

namespace {

using Run = uint64_t(void *script, uint32_t steps, uint64_t third, double fourth);

struct Script {
    const uintptr_t *functions;
    uint8_t rest[0x400];
};

uintptr_t words[2 + 14]; /* as in the game: two words, then the functions */
Script first;
Script second;
const void *scripts[16];
const void *list = scripts;
int32_t runs;
int32_t tasks;
void *lastScript;

uint64_t run(void *script, uint32_t steps, uint64_t third, double fourth) {
    runs++;
    lastScript = script;
    return steps + third + static_cast<uint64_t>(fourth);
}

void task() {
    tasks++;
}

const uintptr_t *classTable() {
    return &words[2];
}

void fill(Script &script, uint32_t id) {
    script.functions = classTable();
    auto *const bytes = reinterpret_cast<uint8_t *>(&script);
    std::memcpy(bytes + 0x350, &id, sizeof id);
    bytes[0x34c] = 2;
    std::memcpy(bytes + 0x380, &list, sizeof list);
}

void start() {
    test::start();
    runs = tasks = 0;
    for (uintptr_t &word : words) {
        word = 0x1234;
    }
    words[2 + 4] = reinterpret_cast<uintptr_t>(&run);
    fill(first, 7);
    fill(second, 25);
    std::memset(scripts, 0, sizeof scripts);
    scripts[0] = &second;
    scripts[1] = &first;
    test::put(addresses::scriptThreads, &list);
    test::put(addresses::scriptThreadClass, classTable());
    test::put(addresses::scriptRoutine, &run);
}

/* As the game runs it. */
uint64_t runInGame(Script &script) {
    return reinterpret_cast<Run *>(script.functions[4])(&script, 100, 20, 3.0);
}

void wish(int32_t frames = 20) {
    for (int32_t i = 0; i < frames; i++) {
        runAfterScript(task);
        test::frame();
        runInGame(first);
    }
}

} // namespace

TEST(aTaskRunsAfterTheMainScript) {
    start();
    test::frames(5);
    CHECK(first.functions == classTable()); /* nobody asks */
    wish();
    CHECK(first.functions != classTable());
    CHECK(second.functions == classTable());
    CHECK(tasks > 10);
    CHECK(doTasksFollowScript());
    runs = tasks = 0;
    CHECK_EQUAL(runInGame(first), 123U); /* the script gets and gives back what it always did */
    CHECK_EQUAL(runs, 1);
    CHECK_EQUAL(tasks, 1);
    CHECK(lastScript == &first);
    CHECK_EQUAL(first.functions[0], 0x1234U); /* all else is the game's */
    CHECK_EQUAL(first.functions[13], 0x1234U);
    CHECK_EQUAL(mainScript(), reinterpret_cast<uintptr_t>(&first));
}

TEST(theScriptGetsItsOwnTableBackWhenNobodyAsks) {
    start();
    wish();
    for (int32_t i = 0; i < 60; i++) {
        test::frame();
        runInGame(first);
    }
    CHECK(first.functions == classTable());
    CHECK(!doTasksFollowScript());
    tasks = 0;
    runInGame(first);
    CHECK_EQUAL(tasks, 0);
}

TEST(aChangedTableIsLeftAlone) {
    start();
    words[2 + 4] = reinterpret_cast<uintptr_t>(&task); /* of another tool */
    for (int32_t i = 0; i < 40; i++) {
        runAfterScript(task);
        test::frame();
    }
    CHECK(first.functions == classTable());
    CHECK(!doTasksFollowScript());
}

TEST(tasksWaitWhileASaveLoads) {
    start();
    wish();
    tasks = 0;
    test::game.loading = 1;
    runInGame(first);
    CHECK_EQUAL(tasks, 0);
    test::game.loading = 0;
}

TEST(aStandingScriptIsNoticed) {
    start();
    wish();
    CHECK(doTasksFollowScript());
    for (int32_t i = 0; i < 40; i++) {
        runAfterScript(task);
        test::frame();
    }
    CHECK(!doTasksFollowScript());
    wish(3);
    CHECK(doTasksFollowScript());
}

TEST(theNextMainScriptIsFound) {
    start();
    wish();
    scripts[1] = nullptr; /* it ended, and its object stays for another one */
    wish();
    CHECK(first.functions == classTable());
    CHECK(second.functions != classTable());
    tasks = 0;
    runInGame(second);
    CHECK_EQUAL(tasks, 1);
    second.functions = classTable(); /* made anew at the same place */
    wish();
    CHECK(second.functions != classTable());
}

TEST(aTaskNeverRunsInsideATick) {
    static int32_t inside;
    start();
    wish();
    tasks = inside = 0;
    /* A task that goes into the core again must not start a tick, and a script that runs in one no task. */
    runAfterScript([] {
        inside++;
        const int32_t before = test::game.frameIndex;
        test::game.frameIndex++;
        ol_core_tick();
        runInGame(first);
        test::game.frameIndex = before;
    });
    runInGame(first);
    CHECK_EQUAL(inside, 1);
    CHECK_EQUAL(tasks, 1);
}

TEST(leavingPutsTheTableBack) {
    start();
    wish();
    LeaveBox &box = test::game.host.shared->leave;
    box.region = reinterpret_cast<uintptr_t>(first.functions);
    box.size = 14 * sizeof(uintptr_t);
    box.isAsked = 1;
    for (int32_t i = 0; i < 200; i++) {
        runAfterScript(task);
        test::frame();
        runInGame(first);
    }
    CHECK(box.stage == LeaveBox::Stage::Gone);
    CHECK(first.functions == classTable());
    CHECK_EQUAL(box.pointersLeft, 0U);
    CHECK_EQUAL(box.inside, 0U);
    tasks = 0;
    runInGame(first);
    CHECK_EQUAL(tasks, 0);
}
