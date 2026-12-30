#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

/* Checks and encodings that need neither the game nor the console, so the tests can run them. */

namespace ol::loader {

/* "jmp [rip + distance]": how the game calls a function of a system library, through a slot. */
using ImportStub = std::array<uint8_t, 6>;

/* Whether the code at `address` jumps to what is in `slot`. */
bool isImportStub(const ImportStub &code, uint64_t address, uint64_t slot);

/* Whether a slot has its function. Until the game's libraries are loaded, it leads back into the stub at `address`.
 * Another tool may have put a function of its own there, also inside the game. */
bool isImportLoaded(uint64_t slotValue, uint64_t base, uint64_t address);

/* Whether the eight bytes of a native's uid are somewhere in its code. */
bool containsUid(std::span<const uint8_t> code, uint64_t uid);

/* A native that was recognized by its code. */
struct FoundNative {
    uint64_t uid = 0;
    size_t start = 0; /* of its handler, in the code that was searched */
};

/* Every native in a piece of the game's code. A handler starts on 16 bytes and soon tests the sign of its argument
 * count; when that is negative, it goes to code that writes the uid. */
std::vector<FoundNative> findNatives(std::span<const uint8_t> code);

/* Whether an address is within the game's own image. Backports and other tools map their code right behind it, which does
 * not count. */
bool isInImage(uint64_t base, uint64_t address);

/* Whether two of these slots lead to the same small part of memory outside the game, as those of a menu do. */
bool areFromOneMenu(uint64_t base, std::span<const uint64_t> slotValues);

/* What was read from the shared block for one save, in this order. */
struct SettingsCopy {
    uint32_t sequence = 0;
    std::string_view text;
    uint32_t sequenceAfter = 0;
    uint32_t magic = 0;

    /* The memory of a game that is closing can still be read but is all zeros, which must not
     * replace the user's settings. */
    [[nodiscard]] bool isWhole() const;
};

} // namespace ol::loader
