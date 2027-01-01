#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

/* The machine code that the loader puts into the game, between the game's own calls and the core. */

namespace ol::loader {

using MachineCode = std::vector<uint8_t>;

/* Each calls the routine that the game had there, and the core. `inside` is where to count the threads that are in it. */
MachineCode padTrampoline(uint64_t previous, uint64_t corePad, uint64_t inside);
MachineCode renderTrampoline(uint64_t previous, uint64_t coreRender, uint64_t inside);
MachineCode imageTrampoline(uint64_t previous, uint64_t coreImage, uint64_t inside);
MachineCode soundTrampoline(uint64_t previous, uint64_t coreSound);

/* What the routine that sets memory aside keeps. All zero at first. */
struct MemoryRequest {
    enum Stage : uint32_t { NotStarted, Asks, Fills, Protects, Done };

    uint32_t inside;  /* calls that have not returned */
    uint32_t isTaken; /* only one call does the work */
    uint32_t stage;
    int32_t protectResult;
    uint64_t region; /* what mmap returned */
    uint64_t second; /* only for the routines that say so */
};

/* For the controller slot: calls the previous routine, and the first time also asks the system for `size` bytes, fills them
 * with their own address so that they are really there, and makes the first `codeSize` of them read-only, which gives these
 * an entry of their own in the system's list. `systemCall` is a `syscall` instruction of the system's library with a
 * return after it. The memory is at `wanted`, or where the system puts it when that is 0 or in use. */
MachineCode memoryStub(uint64_t previous, uint64_t request, uint64_t systemCall, uint64_t size, uint64_t codeSize, uint64_t wanted);

/* No number of the game looks like an address in there. The system's own choice is close to 0x200000000, where any two
 * small numbers side by side do, so nobody could tell whether something still leads to the menu. */
inline constexpr uint64_t oddRegion = 0x5a9b5f4000;

/* The next such place where a process has nothing yet. The memory of an earlier menu may still be at the first ones. */
template <typename Mappings> constexpr uint64_t freeOddRegion(const Mappings &mappings, uint64_t size) {
    constexpr uint64_t step = 0x1000000; /* no menu takes more */
    uint64_t place = oddRegion;
    for (bool isFree = false; !isFree;) {
        isFree = true;
        for (const auto &mapping : mappings) {
            if (mapping.start < place + size && mapping.end > place) {
                place += step;
                isFree = false;
                break;
            }
        }
    }
    return place;
}

/* The same for giving memory back. What the system says is in `protectResult`. */
MachineCode releaseStub(uint64_t previous, uint64_t request, uint64_t systemCall, uint64_t region, uint64_t size);

/* With the zero at its end. */
using SharedMemoryName = std::array<char, 8>;

/* How far the next two came, in `second`. */
struct ShareStep {
    enum : uint32_t { Opens = 1, Maps = 2, Mapped = 3 };
};
struct TryStep {
    enum : uint32_t { Runs = 1, Reads = 2, Finished = 3 };
};

/* The same for memory that the loader shares: opens it by its name, maps it at `wanted` or where the system likes, and closes
 * the file again. It touches none of it. When a step is refused, `region` is not the start of a page and `protectResult` has the
 * error. `errorPlace` is the system's function that says where the last error is, or 0 when the system call itself returns it. */
MachineCode shareStub(uint64_t previous, uint64_t request, uint64_t systemCall, uint64_t errorPlace, const SharedMemoryName &name,
                      uint64_t size, uint64_t wanted);

/* The same for making memory read-only, which gives it an entry of its own in the system's list. */
MachineCode protectStub(uint64_t previous, uint64_t request, uint64_t systemCall, uint64_t region, uint64_t size);

/* Calls the start of each large page from `region` on as void(uint32_t *), and then reads from each small page up to the end.
 * What is called counts itself in `protectResult`. */
MachineCode tryStub(uint64_t previous, uint64_t request, uint64_t region, uint64_t codeSize, uint64_t size);

/* The system's functions that say how much memory is left, or 0. */
struct MemoryFunctions {
    uint64_t flexible;
    uint64_t directSize;
    uint64_t direct;
};

/* Asks them once. `region` gets the flexible memory, `second` the largest free piece of direct memory, and `protectResult` what the
 * first function returned. */
MachineCode measureStub(uint64_t previous, uint64_t request, const MemoryFunctions &functions);

/* What the test routine for the controller slot keeps, and what it needs. All zero at first but for the context. */
struct PadProbe {
    uint32_t inside;    /* calls that have not returned */
    uint32_t calls;
    uint32_t isBusy;    /* one call at a time asks the game */
    uint32_t rounds;    /* how often it asked */
    uint32_t stage;     /* 1 waits for the lock, 2 asks, 3 gives the lock back, 0 none of it */
    uint32_t unused[3];
    uint64_t result[4]; /* of the native */
    uint64_t last[4];   /* the first two are the last whole result */
    uint64_t context[10]; /* a NativeContext, which has 0x48 bytes */
};

/* Calls the previous routine, and then a native without arguments while it has the lock. */
MachineCode padProbe(uint64_t previous, uint64_t probe, uint64_t lock, uint64_t lockEnter, uint64_t native, uint64_t lockLeave);

} // namespace ol::loader
