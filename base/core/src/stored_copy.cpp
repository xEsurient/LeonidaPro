#include "ol/stored_copy.hpp"

#include "core/host.hpp"
#include "ol/game.hpp"
#include "ol/log.hpp"

namespace ol {

namespace {

bool ask(StoreBox::What what, bool keepsFile) {
    if (!host() || !host()->shared || isBusy(storedCopy().stage)) {
        return false;
    }
    StoreBox &box = host()->shared->store;
    box.askedAt = clockMicroseconds();
    box.wanted.what = what;
    box.wanted.keepsFile = keepsFile ? 1 : 0;
    __atomic_store_n(&box.wanted.number, box.wanted.number + 1, __ATOMIC_RELEASE);
    return true;
}

} // namespace

/* The loader can be closed at any time, and then nobody answers. It can also begin by itself, to finish what was asked
 * for before another version came. */
StoredCopy storedCopy() {
    constexpr uint64_t second = 1'000'000;
    constexpr uint64_t mostUntilSeen = 10 * second;
    constexpr uint64_t most = 900 * second; /* longer than the loader takes for all of it */
    if (!host() || !host()->shared) {
        return {};
    }
    const StoreBox &box = host()->shared->store;
    const uint64_t passed = clockMicroseconds() - box.askedAt;
    StoreBox::Stage stage = StoreBox::Stage::None;
    __atomic_load(&box.answer.stage, &stage, __ATOMIC_ACQUIRE);
    if (__atomic_load_n(&box.answer.number, __ATOMIC_ACQUIRE) != box.wanted.number) {
        return {.stage = passed > mostUntilSeen ? StoreStage::NoAnswer : StoreStage::Looking};
    }
    switch (stage) {
    case StoreBox::Stage::None:
        return {};
    case StoreBox::Stage::Known:
        return {.stage = StoreStage::Known,
                .row = box.texts.row,
                .text = box.texts.text,
                .places = box.texts.places,
                .canUpdate = box.texts.canUpdate != 0,
                .followers = box.texts.followers};
    case StoreBox::Stage::Looking:
    case StoreBox::Stage::Updating:
        break;
    }
    if (box.wanted.number != 0 && passed > most) {
        return {.stage = StoreStage::NoAnswer};
    }
    return {.stage = stage == StoreBox::Stage::Looking ? StoreStage::Looking : StoreStage::Updating};
}

bool lookForStoredCopy(bool keepsFile) {
    return ask(StoreBox::What::Look, keepsFile);
}

bool updateStoredCopy(bool keepsFile) {
    if (!ask(StoreBox::What::Update, keepsFile)) {
        return false;
    }
    log("[ol] store: asked the loader to update the stored copy");
    return true;
}

} // namespace ol
