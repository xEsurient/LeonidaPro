#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "ol_loader/game.hpp"
#include "ol_loader/shared_memory.hpp"

/* Puts the core into the game. */

namespace ol::loader {

enum class LoadResult : uint8_t {
    Loaded,
    NotTried,    /* the log says why; nothing was changed */
    Failed,      /* the log says where; everything is as before */
    LeftOver, /* some of it is still in the game */
};

/* A slot of the game, what it held before, and what leads to the menu. */
struct SlotPlace {
    uint64_t address;
    uint64_t routine;
    uint64_t trampoline;
};

/* Where a menu is, for a later loader that takes it out again. The blocks of another version may have another layout, so this says where
 * in them the parts are that it needs. */
struct MenuPlace {
    uint64_t region;
    uint64_t size;
    uint64_t shared;   /* the SharedBlock */
    uint64_t leave;    /* the LeaveBox */
    uint64_t settings; /* the sequence, the length and the text of the settings */
    uint64_t settingsCapacity;
    std::array<SlotPlace, 3> slots; /* image, render, controller */
};

struct LoadedMenu {
    LoadResult result = LoadResult::NotTried;
    uint64_t shared = 0; /* the SharedBlock */
    bool isInSharedMemory = false;
    std::optional<SharedMemory> memory; /* kept while the loader runs, so that it stays the loader's in the eyes of the system */
    MenuPlace place = {};
    std::vector<uint8_t> ownHeader; /* of the player, packed, or empty. Goes into the game when the menu asks for it */
};

/* While the game runs, and without attaching to it: lets the game's own thread ask for memory, copies the core there with
 * its host table and images, makes only its code executable, and points the game's controller, render and image slots at
 * it. The game's own code is not changed. If a step fails, the slots are as before; the new memory may stay.
 * With `isBesideAnother`, an earlier menu still has its memory. The game's own may not be enough for two, so then only memory of the
 * loader will do. */
LoadedMenu loadMenu(const Game &game, bool isBesideAnother);

} // namespace ol::loader
