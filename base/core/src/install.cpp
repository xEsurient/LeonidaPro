#include "ol/install.hpp"

#include "core/host.hpp"
#include "ol/game.hpp"
#include "ol/log.hpp"

namespace ol {

/* The loader can be closed at any time, and then nobody writes how it ends. */
InstallState installState() {
    constexpr uint64_t second = 1'000'000;
    constexpr uint64_t mostUntilSeen = 10 * second;
    constexpr uint64_t most = 480 * second; /* longer than the loader takes for all of it */
    if (!host() || !host()->shared) {
        return {};
    }
    const InstallBox &box = host()->shared->install;
    if (box.wanted.number == 0) {
        return {};
    }
    const uint64_t passed = clockMicroseconds() - box.askedAt;
    if (__atomic_load_n(&box.answer.number, __ATOMIC_ACQUIRE) != box.wanted.number) {
        return {.stage = passed > mostUntilSeen ? InstallStage::NoAnswer : InstallStage::Asked};
    }
    InstallStage stage = InstallStage::None;
    __atomic_load(&box.answer.stage, &stage, __ATOMIC_ACQUIRE);
    if (isBusy(stage) && passed > most) {
        return {.stage = InstallStage::NoAnswer};
    }
    return {.stage = stage, .percent = __atomic_load_n(&box.answer.percent, __ATOMIC_RELAXED)};
}

bool installVersion(int32_t version, bool keepsFile) {
    if (!host() || !host()->shared || isBusy(installState().stage)) {
        return false;
    }
    InstallBox &box = host()->shared->install;
    box.askedAt = clockMicroseconds();
    box.wanted.version = version;
    box.wanted.isKept = keepsFile ? 1 : 0;
    __atomic_store_n(&box.wanted.number, box.wanted.number + 1, __ATOMIC_RELEASE);
    log("[ol] install: asked the loader for a newer version");
    return true;
}

} // namespace ol
