#pragma once

#include <cstddef>
#include <cstdint>

#include "ol_loader/errand.hpp"
#include "ol_loader/game.hpp"
#include "ol_loader/shared_memory.hpp"
#include "ol_loader/shared_trial.hpp"

/* The part of the shared memory that happens in the game, step by step from the harmless to the risky. */

namespace ol::loader {

class SharedGame {
  public:
    enum class Result : uint8_t {
        Ready,
        Refused, /* the log says why. The game is as before, so the old way can be used */
        Stuck,   /* something of it is still in the game, or the game is gone. Nothing else may be put in */
    };

    /* How far to go. The first two are for tests: afterwards everything is given back, and the menu goes in the old way. */
    enum Step : int32_t { Off = 0, OnlyMap = 1, OnlyTry = 2, Use = 3 };

    SharedGame(const Game &game, Room &room, uint64_t padSlot, uint64_t padRoutine, uint64_t systemCall)
        : game_(game), room_(room), padSlot_(padSlot), padRoutine_(padRoutine), systemCall_(systemCall) {}

    /* Lets the game open the memory, compares it, makes the first `codeSize` bytes runnable, and with `isRun` runs a routine of three
     * instructions on each page there. The code is not writable for the game then. */
    Result open(const SharedMemory &memory, size_t codeSize, bool isRun, const SharedTrial &trial);

    /* The game lets go of it. Nothing may lead there. */
    Result giveBack();

    [[nodiscard]] uint64_t region() const { return region_; }

  private:
    /* The way back from a step that was refused. */
    Result refuse(const char *problem);
    Errand run(const MachineCode &routine);

    const Game &game_;
    Room &room_;
    uint64_t padSlot_;
    uint64_t padRoutine_;
    uint64_t systemCall_;
    uint64_t region_ = 0;
    size_t size_ = 0;
    bool isStuck_ = false;
};

/* Says in the log how much memory is left for the game, and for the loader itself. It only asks. */
class MemoryWatch {
  public:
    MemoryWatch(const Game &game, Room &room, uint64_t padSlot, uint64_t padRoutine);

    /* Whether the game is as before. */
    [[nodiscard]] bool look(const char *when);

  private:
    const Game &game_;
    Room &room_;
    uint64_t padSlot_;
    uint64_t padRoutine_;
    MemoryFunctions functions_;
    uint64_t own_; /* the function for the loader itself */
    uint64_t flexible_ = 0;
    uint64_t direct_ = 0;
    uint64_t ownFlexible_ = 0;
    bool hasLooked_ = false;
};

} // namespace ol::loader
