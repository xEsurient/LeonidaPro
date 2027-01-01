/* Not in the test builds. */
#ifndef OL_CHECK_ONLY

#include "ol_loader/shared_game.hpp"

#include <algorithm>
#include <vector>

#include <sys/mman.h>
#include <unistd.h>

#include <ps5/kernel.h>

#include "ol_loader/log.hpp"
#include "ol_loader/system_memory.hpp"

namespace ol::loader {

namespace {

/* Where the system keeps the last error of a thread, or 0 when the system call itself returns it. */
uint64_t errorPlaceOf(const Game &game, uint64_t systemCall) {
    constexpr uint64_t instructionSize = 2;
    constexpr uint8_t ret = 0xc3;
    const auto next = game.process.read<uint8_t>(systemCall + instructionSize);
    return next == ret ? 0 : game.process.systemFunction("__error");
}

} // namespace

Errand SharedGame::run(const MachineCode &routine) {
    const Errand errand = runInGame(game_, room_, padSlot_, padRoutine_, routine);
    isStuck_ = isStuck_ || !errand.isRoomClean || game_.process.isGone();
    return errand;
}

SharedGame::Result SharedGame::refuse(const char *problem) {
    log("shared: refused, ", problem);
    return giveBack() == Result::Stuck ? Result::Stuck : Result::Refused;
}

SharedGame::Result SharedGame::open(const SharedMemory &memory, size_t codeSize, bool isRun, const SharedTrial &trial) {
    const pid_t id = game_.process.id();
    const size_t size = memory.bytes().size();
    const uint64_t wanted = freeOddRegion(mappingsOf(id), size);
    const Errand share = run(shareStub(padRoutine_, room_.requestAddress(), systemCall_, errorPlaceOf(game_, systemCall_),
                                       SharedMemory::name, size, wanted));
    SharedMemory::removeName();
    const MemoryRequest &shared = share.request;
    if (shared.region != 0 && shared.region % pageSize == 0) {
        region_ = shared.region;
        size_ = size;
    }
    if (isStuck_ || region_ == 0 || shared.stage != MemoryRequest::Done) {
        log("shared: the game got to step ", static_cast<uint32_t>(shared.second), " of 3, error ", shared.protectResult);
        return refuse(shared.second == ShareStep::Opens  ? "the game could not open it"
                      : shared.second == ShareStep::Maps ? "the game could not map it"
                                                         : "the game did not do it");
    }
    log("shared: the game has it at ", Hex{region_});

    /* The system reads for the loader here, so memory that is not there is an error and no crash. */
    std::vector<uint8_t> now(size);
    if (!game_.process.readBytes(region_, now) || !memory.isAsMade(now)) {
        return refuse("the game does not see what the loader wrote");
    }
    const Errand protect = run(protectStub(padRoutine_, room_.requestAddress(), systemCall_, region_, codeSize));
    if (isStuck_ || protect.request.stage != MemoryRequest::Done || protect.request.protectResult != 0 ||
        !isOwnEntry(id, region_, codeSize, PROT_READ) ||
        !isOwnEntry(id, region_ + codeSize, size - codeSize, PROT_READ | PROT_WRITE)) {
        return refuse("its code gets no entry of its own");
    }
    if (kernel_mprotect(id, region_, codeSize, PROT_READ | PROT_EXEC) != 0 ||
        !isOwnEntry(id, region_, codeSize, PROT_READ | PROT_EXEC)) {
        return refuse("its code does not get the right to run");
    }
    log("shared: the game sees all of it, and the code may run");
    if (!isRun) {
        return Result::Ready;
    }

    /* From here on a crash of the game cannot be caught, only remembered. */
    if (!trial.begin("running code in the game")) {
        return refuse("the trial could not be written down");
    }
    log("shared: about to run three instructions on each page of the code");
    const Errand attempt = run(tryStub(padRoutine_, room_.requestAddress(), region_, codeSize, size));
    const auto pages = static_cast<int32_t>(codeSize / pageSize);
    if (isStuck_ || attempt.request.stage != MemoryRequest::Done || attempt.request.second != TryStep::Finished ||
        attempt.request.protectResult != pages) {
        return refuse("code in it did not run");
    }
    log("shared: code runs on all ", pages, " pages");
    return Result::Ready;
}

SharedGame::Result SharedGame::giveBack() {
    if (isStuck_) {
        log("shared: something of it is still in the game");
        return Result::Stuck;
    }
    if (region_ == 0) {
        return Result::Ready;
    }
    const Errand errand = run(releaseStub(padRoutine_, room_.requestAddress(), systemCall_, region_, size_));
    const std::vector<Mapping> mappings = mappingsOf(game_.process.id());
    const bool isThere = mappings.empty() || std::ranges::any_of(mappings, [this](const Mapping &mapping) {
        return mapping.start < region_ + size_ && mapping.end > region_;
    });
    if (isStuck_ || errand.request.stage != MemoryRequest::Done || errand.request.protectResult != 0 || isThere) {
        isStuck_ = true;
        log("shared: the game could NOT give it back");
        return Result::Stuck;
    }
    log("shared: given back");
    region_ = 0;
    return Result::Ready;
}

MemoryWatch::MemoryWatch(const Game &game, Room &room, uint64_t padSlot, uint64_t padRoutine)
    : game_(game), room_(room), padSlot_(padSlot), padRoutine_(padRoutine),
      functions_({.flexible = game.process.systemFunction("sceKernelAvailableFlexibleMemorySize"),
                  .directSize = game.process.systemFunction("sceKernelGetDirectMemorySize"),
                  .direct = game.process.systemFunction("sceKernelAvailableDirectMemorySize")}),
      own_(Process(getpid()).systemFunction("sceKernelAvailableFlexibleMemorySize")) {}

bool MemoryWatch::look(const char *when) {
    if (functions_.flexible == 0) {
        log("left: the system has no function that says it");
        return true;
    }
    const Errand errand = runInGame(game_, room_, padSlot_, padRoutine_, measureStub(padRoutine_, room_.requestAddress(), functions_));
    const MemoryRequest &now = errand.request;
    uint64_t own = 0;
    if (own_ != 0) {
        static_cast<void>(reinterpret_cast<int32_t (*)(uint64_t *)>(own_)(&own));
    }
    if (now.stage != MemoryRequest::Done || now.protectResult != 0) {
        log("left ", when, ": no answer, stage ", now.stage, ", error ", now.protectResult);
    } else if (hasLooked_) {
        log("left ", when, ": free flexible ", Hex{flexible_}, " -> ", Hex{now.region}, ", direct ", Hex{direct_}, " -> ", Hex{now.second},
            "; flexible of the loader ", Hex{ownFlexible_}, " -> ", Hex{own});
    } else {
        log("left ", when, ": free flexible ", Hex{now.region}, ", direct ", Hex{now.second}, "; flexible of the loader ", Hex{own});
    }
    flexible_ = now.region;
    direct_ = now.second;
    ownFlexible_ = own;
    hasLooked_ = true;
    return errand.isRoomClean;
}

} // namespace ol::loader

#endif
