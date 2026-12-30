#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "ol_loader/stub.hpp"

/* Memory that the loader makes and the game opens, instead of memory that the game asks for itself. So the system should count it as the
 * loader's. The idea is from OpenLeonidaMenu 0.7. */

namespace ol::loader {

class SharedMemory {
  public:
    static constexpr SharedMemoryName name = {"/lp_mem"};

    /* Makes it and fills it for the tests, so that all of it is really there. The first `codeSize` bytes begin a small routine on each
     * page. Nothing when the system refuses; the log says why. */
    static std::optional<SharedMemory> create(size_t size, size_t codeSize);

    SharedMemory(SharedMemory &&other) noexcept : bytes_(std::exchange(other.bytes_, {})), codeSize_(other.codeSize_) {}
    SharedMemory(const SharedMemory &) = delete;
    SharedMemory &operator=(const SharedMemory &) = delete;
    SharedMemory &operator=(SharedMemory &&other) noexcept {
        std::swap(bytes_, other.bytes_);
        std::swap(codeSize_, other.codeSize_);
        return *this;
    }

    /* It lives on for as long as the game has it. */
    ~SharedMemory();

    [[nodiscard]] std::span<uint8_t> bytes() const { return bytes_; }

    /* Nobody can open it from now on. */
    static void removeName();

    /* Whether these bytes are what `create` put there. */
    [[nodiscard]] bool isAsMade(std::span<const uint8_t> now) const;

    /* Opens it a second time in the loader itself, makes the code executable there and runs the small routines, as the game will do later.
     * A crash in there is caught. Returns what went wrong, or nullptr. */
    [[nodiscard]] const char *tryHere() const;

  private:
    SharedMemory(std::span<uint8_t> bytes, size_t codeSize) : bytes_(bytes), codeSize_(codeSize) {}

    std::span<uint8_t> bytes_;
    size_t codeSize_;
};

/* Does the work and returns true, or false when it would have crashed. Only while the loader has one thread. The work may not own
 * anything, as it is left in the middle. */
bool survives(void (*work)(void *), void *what);

} // namespace ol::loader
