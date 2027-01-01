/* The payloads that only look at the game, or that try one single thing in it. Each is a program of its own. */
#ifdef OL_CHECK_ONLY

#include <chrono>
#include <optional>

#include <unistd.h>

#ifdef OL_CODE_TEST
#include "ol_loader/code_test.hpp"
#endif
#ifdef OL_HOOK_TEST
#include "ol_loader/hook_test.hpp"
#endif
#ifdef OL_SLOT_TEST
#include "ol_loader/slot_test.hpp"
#endif
#ifdef OL_WRITE_TEST
#include "ol_loader/write_test.hpp"
#endif
#include "ol_loader/diagnose.hpp"
#include "ol_loader/files.hpp"
#include "ol_loader/loader_lock.hpp"
#include "ol_loader/log.hpp"
#include "ol_loader/verify.hpp"
#include "ol_loader/wait.hpp"
#include "ol_version.hpp"

using namespace ol;
using namespace ol::loader;

namespace {

/* From now until the process ends. */
bool isOnlyLoader() {
    constexpr std::chrono::seconds patience{1};
    gainDebuggerRights(); /* to look at the other loaders */
    static LoaderLock lock(files::folder, files::lock);
    return lock.begin() != LoaderLock::Turn::Busy && lock.waitUntilAlone(patience);
}

#if defined(OL_HOOK_TEST) || defined(OL_SLOT_TEST) || defined(OL_CODE_TEST) || defined(OL_WRITE_TEST)

/* What the tests do around their one step. `name` starts a notification, as in "Hook test". */
template <typename Result>
int runTest(const char *name, const char *about, const char *start, Result (*test)(const Game &), const char *(*textOf)(Result)) {
    log(name, " ", about, "; ", version::menuName, " ", version::menu);
    if (!isOnlyLoader()) {
        log(name, ": the menu or a check is already running; exiting");
        notify("Already running.");
        return 0;
    }
    if (!gainDebuggerRights()) {
        log(name, ": FAILED, no debugger rights; nothing was done");
        notify(name, " failed: no debugger rights.");
        return 1;
    }
    const Game game = checkGame().game;
    if (!game.build || game.base == 0 || !checkRoutines(game)) {
        log(name, ": NOT RUN, no known game version is running; nothing was done");
        notify(name, " not run: start the game first.");
        return 1;
    }
    log(name, ": ", game.title, " ", game.build->version, ", pid ", game.process.id(), ", base ", Hex{game.base});
    notify(name, start);
    const Result result = test(game);
    constexpr useconds_t after = 10'000'000;
    usleep(after); /* whether the game goes on */
    log(name, ": 10 seconds later the game is ", game.process.isGone() ? "GONE" : "still running");
    log(name, ": DONE. ", textOf(result));
    notify(textOf(result));
    return result == Result::Works ? 0 : 1;
}

#endif

} // namespace

#ifdef OL_HOOK_TEST

namespace {

const char *textOf(HookResult result) {
    switch (result) {
    case HookResult::Works:
        return "Hook test PASSED. Everything is put back.";
    case HookResult::Failed:
        return "Hook test FAILED. Everything is put back.";
    case HookResult::NotTried:
        return "Hook test NOT RUN. Be in story mode, cheats off. Game unchanged.";
    case HookResult::NotCalled:
        return "Hook test FAILED: the game did not use the hook. Put back.";
    case HookResult::NoAnswer:
        return "Hook test FAILED: no answer from the game. Put back.";
    case HookResult::Stuck:
        return "Hook test FAILED: it got stuck. Restart the game.";
    case HookResult::LeftOver:
        return "Hook test: some memory is left over. Restart the game later.";
    case HookResult::NotUnhooked:
        return "Hook test: the hook is still in place. Restart the game.";
    case HookResult::NotReleased:
        return "Hook test: the game is still paused. Close it.";
    case HookResult::NotRestored:
        break;
    }
    return "Hook test: could not put the game back. It will close.";
}

} // namespace

int main() {
    return runTest<HookResult>("Hook test", "4, a routine in the controller slot for 10 seconds",
                               " 1/3: pausing the game for a moment.", testHook, textOf);
}

#elif defined(OL_SLOT_TEST)

namespace {

const char *textOf(SlotResult result) {
    switch (result) {
    case SlotResult::Works:
        return "Slot test PASSED. Everything is put back.";
    case SlotResult::Unproven:
        return "Slot test: write accepted, but not proven. Game unchanged.";
    case SlotResult::Refused:
        return "Slot test FAILED: write refused. Game unchanged.";
    case SlotResult::NoEffect:
        return "Slot test FAILED: writes have no effect. Game unchanged.";
    case SlotResult::NotTried:
        return "Slot test NOT RUN. Game unchanged.";
    case SlotResult::NotAttached:
        return "Slot test FAILED: could not attach. Game unchanged.";
    case SlotResult::NotReleased:
        return "Slot test: the game is still paused. Close it.";
    case SlotResult::NotRestored:
        break;
    }
    return "Slot test: could not clean up. Restart the game.";
}

} // namespace

int main() {
    return runTest<SlotResult>("Slot test", "3b, the render slot in read-only data of the game", ": pausing the game for a moment.", testSlot, textOf);
}

#elif defined(OL_CODE_TEST)

namespace {

const char *textOf(CodeResult result) {
    switch (result) {
    case CodeResult::Works:
        return "Code test PASSED. Everything is put back.";
    case CodeResult::Failed:
        return "Code test FAILED. Everything is put back.";
    case CodeResult::NotTried:
        return "Code test NOT RUN. Game unchanged.";
    case CodeResult::NotCleaned:
        return "Code test: some memory is left over. Restart the game.";
    case CodeResult::NotReleased:
        return "Code test: the game is still paused. Close it.";
    case CodeResult::NotRestored:
        break;
    }
    return "Code test: could not put the game back. It will close.";
}

} // namespace

int main() {
    return runTest<CodeResult>("Code test", "2, two instructions in new memory of the game", " starts.", testCode, textOf);
}

#elif defined(OL_WRITE_TEST)

namespace {

const char *textOf(WriteResult result) {
    switch (result) {
    case WriteResult::Works:
        return "Write test PASSED. Everything is put back.";
    case WriteResult::NoEffect:
        return "Write test FAILED: writes have no effect. Game unchanged.";
    case WriteResult::NotTried:
        return "Write test NOT RUN: no safe place. Game unchanged.";
    case WriteResult::NotAttached:
        return "Write test FAILED: could not attach. Game unchanged.";
    case WriteResult::NotReleased:
        return "Write test: the game is still paused. Close it.";
    case WriteResult::NotRestored:
        break;
    }
    return "Write test: could not clean up. Restart the game.";
}

} // namespace

int main() {
    return runTest<WriteResult>("Write test", "1b, attached, a few bytes in unused data of the game", " starts.", testWrite, textOf);
}

#else

/* Goes through what the menu needs before it writes anything. Each step is in the log before it starts. */
int main() {
    log("check: ", version::menuName, " ", version::menu, ", check only: the game is not changed");
    if (!isOnlyLoader()) {
        log("check: the menu or another check is already running; exiting");
        notify("Already running.");
        return 0;
    }
    log("check 1/5: debugger rights");
    if (!gainDebuggerRights()) {
        log("check: FAILED, no debugger rights");
        notify("Check failed: no debugger rights.");
        return 1;
    }
    log("check: a first look at the game's memory");
    const Game seen = checkGame().game;
    diagnose(seen);
    if (seen.build && seen.base != 0 && !isCodeReadable(seen)) {
        log("check: the game's code cannot be read, so this goes by its data");
        const bool isListRight = checkRoutines(seen);
        notify("Checking the game's data. Go to story mode if you are not there.");
        const bool isInStory = waitForStoryMode(seen) == StoryWait::Ready;
        log("check: DONE BY DATA, list ", isListRight ? "right" : "WRONG", ", story mode ", isInStory ? "found" : "NOT FOUND");
        notify(isListRight && isInStory ? "Data check passed. Nothing was changed." : "Data check failed. Nothing was changed.");
        return 0;
    }
    log("check 2/5: the game, its version and its known code");
    std::optional<Game> game = waitForGame();
    if (!game) {
        log("check: FAILED at the game");
        return 1;
    }
    log("check 3/5: the clock function");
    log("check: sceKernelGetProcessTime at ", Hex{game->process.systemFunction("sceKernelGetProcessTime")});
    log("check 4/5: the code with the natives");
    settleNatives(*game);
    log("check 5/5: story mode");
    if (waitForStoryMode(*game) != StoryWait::Ready) {
        log("check: FAILED, no story mode");
        notify("Check failed: story mode was not found.");
        return 1;
    }
    log("check: ALL PASSED, nothing was changed");
    notify("Check passed. Nothing was changed.");
    return 0;
}

#endif

#endif
