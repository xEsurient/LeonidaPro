/* Not in the test builds. */
#ifndef OL_CHECK_ONLY

#include "ol_loader/inject.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <sys/mman.h>
#include <unistd.h>

#include <ps5/kernel.h>

#include "core/host.hpp"
#include "core_image.hpp"
#include "ol_loader/banners.hpp"
#include "ol_loader/direct_memory.hpp"
#include "ol_loader/errand.hpp"
#include "ol_loader/files.hpp"
#include "ol_loader/log.hpp"
#include "ol_loader/own_look.hpp"
#include "ol_loader/relocations.hpp"
#include "ol_loader/shared_game.hpp"
#include "ol_loader/shared_memory.hpp"
#include "ol_loader/shared_trial.hpp"
#include "ol_loader/strays.hpp"
#include "ol_loader/stub.hpp"
#include "ol_loader/system_memory.hpp"
#include "ol_loader/verify.hpp"
#include "ol_version.hpp"

namespace ol::loader {

namespace {

#ifndef OL_SHARED_STEP /* how far to go with shared memory, see SharedGame::Step. `make SHARED_STEP=0` for memory of the game only */
#define OL_SHARED_STEP 3
#endif

/* The game has 3.4 to 4 MB left for this, depending on its version. Some of it stays free, for the settings file and
 * for the game. */
constexpr size_t mostMemory = 0x350000;

/* In shared memory. A loader of any version takes a menu out again only up to this size, see handover.cpp. */
constexpr size_t mostSharedMemory = 0x1000000;
static_assert(image::memorySize + sizeof(Host) + sizeof(SharedBlock) + bannerRoom < mostMemory,
              "the menu needs more memory than the game has: make its arrays or images smaller");

/* Gives out parts of the region one after the other. */
class RegionPlan {
  public:
    explicit constexpr RegionPlan(size_t used) : size_(used) {}

    constexpr size_t reserve(size_t size) {
        constexpr size_t alignment = 16;
        const size_t start = (size_ + alignment - 1) / alignment * alignment;
        size_ = start + size;
        return start;
    }

    [[nodiscard]] constexpr size_t pages() const {
        return (size_ + pageSize - 1) / pageSize * pageSize;
    }

  private:
    size_t size_;
};

/* Where each part goes in the region, after the core itself. */
struct Layout {
    size_t host;
    size_t version;
    size_t title;
    size_t shared;
    size_t pictures;
    size_t picturesSize;
    size_t size;

    static Layout of(const Game &game, size_t ownHeaderSize) {
        RegionPlan plan(image::memorySize);
        Layout at = {};
        at.host = plan.reserve(sizeof(Host));
        at.version = plan.reserve(std::strlen(game.build->version) + 1);
        at.title = plan.reserve(game.title.size() + 1);
        at.shared = plan.reserve(sizeof(SharedBlock));
        at.picturesSize = roomWith(ownHeaderSize);
        at.pictures = plan.reserve(at.picturesSize);
        at.size = plan.pages();
        return at;
    }

    /* What a header of the player may take. */
    static size_t mostInOwnHeader(const Game &game, size_t most) { return most - of(game, 0).pictures - footerRoom; }

    [[nodiscard]] size_t ownRoom() const { return picturesSize - footerRoom; }
};

/* The routines that the menu's hooks lead to first, and the slots that get their addresses. */
struct Slot {
    const char *name;
    uint64_t address;
    uint64_t routine; /* in it before */
    uint64_t trampoline = 0;
};

struct Slots {
    Slot pad;
    Slot render;
    Slot image;
};

/* Everything that needs no look at the game while it stands still. */
struct Plan {
    Layout at;
    Slots slots;
    std::string settings;
    OwnLook own;
    uint64_t clock;
    uint64_t queryMemory;    /* or 0 */
    uint64_t describeMemory; /* or 0 */
};

std::optional<Slots> readSlots(const Game &game) {
    const auto read = [&game](const char *name, AddressId place) {
        const uint64_t address = game.address(place);
        return Slot{.name = name, .address = address, .routine = game.process.readPointer(address)};
    };
    const Slots slots = {.pad = read("controller", addresses::padSlot),
                         .render = read("render", addresses::acquireSlot),
                         .image = read("image", addresses::imageSlot)};
    log("hooks: the slots hold: controller ", Hex{slots.pad.routine}, ", render ", Hex{slots.render.routine}, ", image ",
        Hex{slots.image.routine});
    /* An own routine that is left from an earlier start would run the menu twice. */
    if (hasMenu(game)) {
        log("hooks: a menu is in the game already. Restart the game");
        return std::nullopt;
    }
    if (!isExpectedIn(game, slots.render.routine, addresses::acquireRoutine) ||
        !isExpectedIn(game, slots.image.routine, addresses::imageRoutine)) {
        log("hooks: the render or the image slot leads to something else in the game");
        return std::nullopt;
    }
    if (isInImage(game.base, slots.pad.routine) ||
        !isImportLoaded(slots.pad.routine, game.base, game.address(addresses::padStub))) {
        log("hooks: the controller slot holds ", Hex{slots.pad.routine}, ", which is not a routine of the system");
        return std::nullopt;
    }
    return slots;
}

/* Puts trampolines one after the other in the room that the core has for them. */
class TrampolineWriter {
  public:
    TrampolineWriter(std::span<uint8_t> core, uint64_t region) : core_(core), region_(region) {}

    void add(Slot &slot, const MachineCode &trampoline) {
        constexpr size_t alignment = 16;
        slot.trampoline = region_ + next_;
        isFull_ = isFull_ || next_ + trampoline.size() > image::writableStart;
        if (!isFull_) {
            std::ranges::copy(trampoline, core_.begin() + static_cast<ptrdiff_t>(next_));
        }
        next_ = (next_ + trampoline.size() + alignment - 1) / alignment * alignment;
    }

    [[nodiscard]] bool isFull() const { return isFull_; }

  private:
    std::span<uint8_t> core_;
    uint64_t region_;
    size_t next_ = image::trampolines;
    bool isFull_ = false;
};

template <typename T> void put(std::vector<uint8_t> &region, size_t place, const T &value) {
    const Bytes bytes = bytesOf(value);
    std::ranges::copy(bytes, region.begin() + static_cast<ptrdiff_t>(place));
}

void put(std::vector<uint8_t> &region, size_t place, const std::string &text) {
    std::ranges::copy(text, region.begin() + static_cast<ptrdiff_t>(place)); /* zeros follow */
}

/* The core is linked at 0. This is a copy for the region that it goes to. */
std::vector<uint8_t> coreFor(uint64_t region, size_t size) {
    std::vector<uint8_t> core(size);
    std::ranges::copy(image::bytes, core.begin());
    std::vector<uint64_t> places((image::relocationsEnd - image::relocationsStart) / sizeof(uint64_t));
    std::memcpy(places.data(), image::bytes + image::relocationsStart, places.size() * sizeof(uint64_t));
    moveAddresses(core, places, region);
    return core;
}

/* The table that starts the core, with addresses in the game. */
std::unique_ptr<Host> hostFor(const Game &game, const Plan &plan, uint64_t region) {
    const Layout &at = plan.at;
    auto host = std::make_unique<Host>();
    for (uint32_t i = 0; i < offsetCount; i++) {
        const bool isNative = offsetEntries[static_cast<int32_t>(i)].kind == OffsetKind::Native;
        const uint64_t native = isNative && i < game.natives.size() ? game.natives[i] : 0;
        host->offsets[i] = isNative ? (native != 0 ? native : unknownOffset) : game.build->entry(i, game.base);
    }
    host->imageBase = game.base;
    host->clock = reinterpret_cast<uint64_t (*)()>(plan.clock);
    host->queryMemory = reinterpret_cast<decltype(host->queryMemory)>(plan.queryMemory);
    host->describeMemory = reinterpret_cast<decltype(host->describeMemory)>(plan.describeMemory);
    for (int32_t i = 0; i < bannerCount; i++) {
        host->headers[i] = artwork::headers[i];
        host->footers[i] = artwork::footers[i];
        host->headers[i].data = reinterpret_cast<const uint8_t *>(region + at.pictures);
        host->footers[i].data = reinterpret_cast<const uint8_t *>(footerPlace(region + at.pictures, at.picturesSize, i));
    }
    host->ownThemeCount = static_cast<int32_t>(std::min(plan.own.themes.size(), std::size(host->ownThemes)));
    std::copy_n(plan.own.themes.begin(), host->ownThemeCount, host->ownThemes);
    if (!plan.own.header.empty()) {
        host->ownHeader = {.data = reinterpret_cast<const uint8_t *>(region + at.pictures),
                           .size = static_cast<uint32_t>(at.ownRoom()),
                           .width = OwnLook::headerWidth,
                           .height = OwnLook::headerHeight};
    }
    plan.own.problem.copy(host->ownLookProblem, sizeof host->ownLookProblem - 1);
    host->gameVersion = reinterpret_cast<const char *>(region + at.version);
    host->gameTitle = reinterpret_cast<const char *>(region + at.title);
    host->shared = reinterpret_cast<SharedBlock *>(region + at.shared);
    if (!plan.settings.empty()) {
        host->settings = reinterpret_cast<const char *>(region + at.shared + offsetof(SharedBlock, settings));
        host->settingsLength = plan.settings.size();
    }
    return host;
}

/* The whole new memory as it has to be, and the trampolines of the slots. Empty when they do not fit. */
std::vector<uint8_t> regionFor(const Game &game, Plan &plan, uint64_t region) {
    const Layout &at = plan.at;
    std::vector<uint8_t> bytes = coreFor(region, at.size);
    TrampolineWriter trampolines(bytes, region);
    const uint64_t inside = region + at.shared + offsetof(SharedBlock, leave) + offsetof(LeaveBox, inside);
    trampolines.add(plan.slots.pad, padTrampoline(plan.slots.pad.routine, region + image::controller, inside));
    trampolines.add(plan.slots.render, renderTrampoline(plan.slots.render.routine, region + image::render, inside));
    trampolines.add(plan.slots.image, imageTrampoline(plan.slots.image.routine, region + image::image, inside));
    if (trampolines.isFull()) {
        return {};
    }
    const auto shared = std::make_unique<SharedBlock>();
    shared->magic = SharedBlock::expectedMagic;
    shared->leave.region = region;
    shared->leave.size = at.size;
    constexpr int32_t firstBanner = 0; /* until the core asks for another one */
    shared->banner = {.room = region + at.pictures,
                      .size = static_cast<uint32_t>(at.picturesSize),
                      .wanted = firstBanner,
                      .there = firstBanner,
                      .ownRoom = plan.own.header.empty() ? 0 : static_cast<uint32_t>(at.ownRoom()),
                      .isOwnGone = 0};
    /* The core reads them once, before it saves its own there. */
    std::ranges::copy(plan.settings, shared->settings);
    put(bytes, at.host, *hostFor(game, plan, region));
    put(bytes, at.version, std::string(game.build->version));
    put(bytes, at.title, game.title);
    put(bytes, at.shared, *shared);
    std::ranges::copy(pictureBytes(artwork::headers[firstBanner]), bytes.begin() + static_cast<ptrdiff_t>(at.pictures));
    std::ranges::copy(pictureBytes(artwork::footers[firstBanner]),
                      bytes.begin() + static_cast<ptrdiff_t>(footerPlace(at.pictures, at.picturesSize, firstBanner)));
    put(bytes, image::bootHost, region + at.host); /* with this, the core starts on the first call */
    return bytes;
}

/* Changes them one by one while the game runs. The controller slot is last, as the menu does nothing without it. */
bool setSlots(const Game &game, const std::array<const Slot *, 3> &slots) {
    return std::ranges::all_of(slots, [&](const Slot *slot) {
        const bool isSet = replaceDirectly(game.process, slot->address, slot->routine, slot->trampoline);
        if (!isSet) {
            log("hooks: the ", slot->name, " slot could not be changed");
        }
        return isSet;
    });
}

/* What the game's own thread got from the system. */
struct Memory {
    uint64_t region = 0;
    bool isRefused = false; /* the system said no */
    bool isTaken = false;   /* the game has it, also when it is of no use */
    bool isRoomClean = true;
};

/* Lets the game ask for its new memory itself, the next time that it reads the controller. */
Memory takeMemoryAt(uint64_t wanted, const Game &game, Room &room, const Slot &pad, uint64_t systemCall, size_t size) {
    const Errand errand = runInGame(game, room, pad.address, pad.routine,
                                    memoryStub(pad.routine, room.requestAddress(), systemCall, size, image::writableStart, wanted));
    const MemoryRequest &last = errand.request;
    Memory memory = {.isTaken = last.stage >= MemoryRequest::Fills && last.region % pageSize == 0, .isRoomClean = errand.isRoomClean};
    if (last.stage == MemoryRequest::Done && last.region != 0 && last.region % pageSize == 0 && last.protectResult == 0) {
        memory.region = last.region;
    }
    memory.isRefused = last.stage == MemoryRequest::Done && !memory.isTaken;
    return memory;
}

/* Some systems may not give memory at a place that was asked for. */
Memory takeMemory(const Game &game, Room &room, const Slot &pad, uint64_t systemCall, size_t size) {
    const Memory memory = takeMemoryAt(oddRegion, game, room, pad, systemCall, size);
    if (!memory.isRefused || !memory.isRoomClean) {
        return memory;
    }
    log("memory: not at the place that was asked for, so the system chooses one");
    return takeMemoryAt(0, game, room, pad, systemCall, size);
}

/* Puts the whole menu into the new memory and makes its code executable. Returns what went wrong, or nullptr. */
const char *fillMemory(const Game &game, Plan &plan, uint64_t region) {
    const pid_t id = game.process.id();
    if (!isOwnEntry(id, region, image::writableStart, PROT_READ)) {
        return "the new code has no entry of its own";
    }
    const std::vector<uint8_t> bytes = regionFor(game, plan, region);
    log("map: about to write ", Hex{plan.at.size}, " bytes, ", Hex{image::writableStart}, " of them code");
    /* Nothing uses this memory, so each word of it still has to hold its address. */
    std::vector<uint64_t> now(plan.at.size / sizeof(uint64_t));
    if (bytes.empty() || !game.process.readBytes(region, {reinterpret_cast<uint8_t *>(now.data()), plan.at.size}) ||
        !std::ranges::all_of(now, [region](uint64_t word) { return word == region; })) {
        return "the new memory is not as the routine left it";
    }
    if (!writeDirectly(game.process, region, bytes)) {
        return "the menu could not be written";
    }
    log("map: about to make the code executable");
    if (kernel_mprotect(id, region, image::writableStart, PROT_READ | PROT_EXEC) != 0 ||
        !isOwnEntry(id, region, image::writableStart, PROT_READ | PROT_EXEC)) {
        return "the new code could not be made executable";
    }
    return nullptr;
}

/* A menu that is in shared memory, but not in use yet. */
struct SharedMenu {
    Plan plan;
    uint64_t region = 0;
    std::optional<SharedMemory> memory;
};

/* Tries to put the menu into shared memory. When nothing comes back and `isStuck` is not set, the game is as before. */
std::optional<SharedMenu> loadShared(const Game &game, const Plan &old, Room &room, uint64_t systemCall, SharedGame::Step step,
                                     MemoryWatch &watch, bool &isStuck) {
    using Result = SharedGame::Result;
    const SharedTrial trial(files::folder);
    SharedMemory::removeName(); /* from a loader that was stopped halfway */
    if (const std::optional<std::string> failed = trial.failed()) {
        log("shared: not used by this version, as its tries did not come to their end: ", *failed, ". Remove ", trial.path(), " for another try");
        return std::nullopt;
    }
    SharedMenu menu = {.plan = old};
    menu.plan.own = readOwnLook(files::folder, Layout::mostInOwnHeader(game, mostSharedMemory));
    menu.plan.at = Layout::of(game, menu.plan.own.header.size());
    const size_t size = menu.plan.at.size;
    log("shared: about to make ", Hex{size}, " bytes, up to step ", static_cast<int32_t>(step));
    if (!trial.begin("running code in the loader")) {
        log("shared: not used, as ", trial.path(), " cannot be written");
        return std::nullopt;
    }
    std::optional<SharedMemory> memory = SharedMemory::create(size, image::writableStart);
    const char *const problem = memory ? memory->tryHere() : "there is none";
    if (problem) {
        log("shared: refused, ", problem);
        SharedMemory::removeName();
        trial.end();
        return std::nullopt;
    }
    log("shared: code in it runs in the loader");

    SharedGame inGame(game, room, menu.plan.slots.pad.address, menu.plan.slots.pad.routine, systemCall);
    Result result = trial.begin("opening it in the game") ? inGame.open(*memory, image::writableStart, step >= SharedGame::OnlyTry, trial)
                                                          : Result::Refused;
    SharedMemory::removeName();
    if (result == Result::Ready) {
        result = watch.look("with shared memory") ? Result::Ready : Result::Stuck;
    }
    if (result == Result::Ready && step >= SharedGame::Use) {
        menu.region = inGame.region();
        const std::vector<uint8_t> bytes = regionFor(game, menu.plan, menu.region);
        std::vector<uint8_t> data(size - image::writableStart);
        const bool isMade = bytes.size() == size;
        if (isMade) {
            log("map: about to write ", Hex{size}, " bytes, ", Hex{image::writableStart}, " of them code");
            std::ranges::copy(bytes, memory->bytes().begin());
        }
        /* The code went into the same memory in the same way, so a look at the data is enough. */
        if (isMade && game.process.readBytes(menu.region + image::writableStart, data) &&
            std::equal(data.begin(), data.end(), bytes.begin() + static_cast<ptrdiff_t>(image::writableStart)) &&
            trial.begin("starting the menu")) {
            menu.memory = std::move(memory);
            return menu;
        }
        log("shared: refused, the menu could not be written");
    }
    if (result == Result::Ready) {
        result = inGame.giveBack();
    }
    if (result != Result::Stuck && !watch.look("after giving it back")) {
        result = Result::Stuck;
    }
    isStuck = result == Result::Stuck;
    if (!isStuck) {
        trial.end();
        log("shared: ", step >= SharedGame::Use ? "not possible" : "this test build stops here", ", so the menu goes into memory of the game");
    }
    return std::nullopt;
}

} // namespace

LoadedMenu loadMenu(const Game &game, bool isBesideAnother) {
    static_assert(image::trampolines % 16 == 0 && image::writableStart % pageSize == 0 && image::bootHost >= image::writableStart);
    const uint64_t systemCall = findSystemCall(game);
    const std::optional<Slots> slots = readSlots(game);
    if (systemCall == 0 || !doesReturnAfter(game, systemCall) || !slots) {
        log("map: something the loader needs is missing; nothing was changed");
        return {.result = LoadResult::NotTried};
    }
    Plan plan = {.at = {}, .slots = *slots, .settings = readFile(files::settings).value_or(""), .own = readOwnLook(files::folder, Layout::mostInOwnHeader(game, mostMemory)),
                 .clock = game.process.systemFunction("sceKernelGetProcessTime"),
                 .queryMemory = game.process.systemFunction("sceKernelQueryMemoryProtection"),
                 .describeMemory = game.process.systemFunction("sceKernelVirtualQuery")};
    plan.settings.resize(std::min(plan.settings.size(), size_t{SharedBlock::settingsCapacity}));
    plan.at = Layout::of(game, plan.own.header.size());
    if (plan.clock == 0) {
        log("map: sceKernelGetProcessTime not found, and without a clock the menu cannot tell a pause");
        return {.result = LoadResult::NotTried};
    }
    const std::array<const Slot *, 3> all = {&plan.slots.image, &plan.slots.render, &plan.slots.pad};
    log("map: about to look up the pages of the slots");
    if (!std::ranges::all_of(all, [&](const Slot *slot) { return isPlaceRight(game.process, slot->address); })) {
        log("map: the page tables of the game are not as expected; nothing was changed");
        return {.result = LoadResult::NotTried};
    }
    Room room(game);
    if (!room.find()) {
        return {.result = LoadResult::NotTried};
    }

    const auto step = static_cast<SharedGame::Step>(OL_SHARED_STEP);
    if (isBesideAnother && step < SharedGame::Use) {
        log("map: this build cannot put a menu beside an earlier one; nothing was changed");
        return {.result = LoadResult::LeftOver};
    }
    std::optional<MemoryWatch> watch;
    std::optional<SharedMenu> shared;
    if (step != SharedGame::Off) {
        watch.emplace(game, room, plan.slots.pad.address, plan.slots.pad.routine);
        bool isStuck = !watch->look("before");
        if (!isStuck) {
            shared = loadShared(game, plan, room, systemCall, step, *watch, isStuck);
        }
        if (isStuck) {
            return {.result = LoadResult::LeftOver};
        }
    }
    if (shared) {
        plan = std::move(shared->plan);
    } else if (isBesideAnother) {
        log("map: the game may not have the memory for two menus, so this one stays out");
        return {.result = LoadResult::LeftOver};
    }
    const Memory memory = shared ? Memory{.region = shared->region, .isTaken = true}
                                 : takeMemory(game, room, plan.slots.pad, systemCall, plan.at.size);
    if (memory.region == 0 || !memory.isRoomClean) {
        return {.result = memory.isTaken || !memory.isRoomClean ? LoadResult::LeftOver : LoadResult::Failed};
    }
    if (watch && !shared && !watch->look("with memory of the game")) {
        return {.result = LoadResult::LeftOver};
    }
    const std::optional<std::vector<Stray>> strays = findStrays(game, memory.region, plan.at.size);
    if (!strays || !writeStraysBefore(files::folder, game, memory.region, *strays)) {
        log("map: could not write down what looks like the menu's memory, so a later version may not get in without a restart");
    }
    const char *problem = shared ? nullptr : fillMemory(game, plan, memory.region);
    if (!problem) {
        log("hooks: about to change the slots");
        problem = setSlots(game, all) ? nullptr : "the hooks could not be placed";
    }
    if (problem) {
        bool isReset = true;
        for (const Slot *slot : all) {
            isReset = (slot->trampoline == 0 || resetSlot(game.process, slot->address, slot->trampoline, slot->routine)) && isReset;
        }
        log("map: ", problem, ". Hooks gone ", isReset ? "yes" : "NO", "; its memory stays until the game ends");
        return {.result = LoadResult::LeftOver};
    }
    log("map: core at ", Hex{memory.region}, ", settings ", plan.settings.size(), " bytes; controller, render and image hooks in place");
    if (step != SharedGame::Off) {
        log("map: the menu uses ", shared ? "shared memory of the loader" : "memory of the game");
    }
    LoadedMenu menu = {.result = LoadResult::Loaded, .shared = memory.region + plan.at.shared, .isInSharedMemory = shared.has_value()};
    if (shared) {
        menu.memory = std::move(shared->memory);
    }
    menu.ownHeader = std::move(plan.own.header);
    menu.place = {.region = memory.region, .size = plan.at.size, .shared = menu.shared,
                  .leave = menu.shared + offsetof(SharedBlock, leave), .settings = menu.shared + offsetof(SharedBlock, settingsSequence),
                  .settingsCapacity = SharedBlock::settingsCapacity, .slots = {}};
    std::ranges::transform(all, menu.place.slots.begin(), [](const Slot *slot) {
        return SlotPlace{.address = slot->address, .routine = slot->routine, .trampoline = slot->trampoline};
    });
    return menu;
}

} // namespace ol::loader

#endif
