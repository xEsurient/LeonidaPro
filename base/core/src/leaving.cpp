#include "core/leaving.hpp"

#include "core/atomic.hpp"
#include "core/host.hpp"
#include "core/music.hpp"
#include "core/render.hpp"
#include "core/spawn.hpp"
#include "core/teleport.hpp"
#include "ol/clothes.hpp"
#include "ol/feature.hpp"
#include "ol/game.hpp"
#include "ol/log.hpp"
#include "ol/memory.hpp"
#include "ol/player.hpp"
#include "ol/visit.hpp"

namespace ol {

namespace {

using Stage = LeaveBox::Stage;

enum class Step : uint8_t { None, TurningOff, LeavingHud, Settling };

Step step;
uint32_t waited;  /* paced frames of play in this step. A loading screen in between does not count */
uint32_t quiet;   /* the last ones of them without anything to wait for */
bool isUnfinished; /* something of the menu stays in the game */

/* A pointer to the core that the game holds, and what was there before. */
struct Place {
    uintptr_t address;
    uintptr_t before; /* 0 when it is not known */
};

/* Only the script thread writes to the game. */
constexpr int32_t mostPlaces = 64;
Place places[mostPlaces];
int32_t placeCount;
bool areTooMany;

LeaveBox &box() {
    return host()->shared->leave;
}

/* The loader writes one of the two fields and reads the other, and the core the other way round. Without this order,
 * both could miss what the other one wrote. */
bool isAsked() {
    return __atomic_load_n(&box().isAsked, __ATOMIC_SEQ_CST) != 0;
}

void tell(Stage stage) {
    __atomic_store(&box().stage, &stage, __ATOMIC_SEQ_CST);
}

void goTo(Step next) {
    step = next;
    waited = 0;
    quiet = 0;
}

void switchOff(List<const Setting> settings) {
    for (const Setting &setting : settings) {
        if (setting.toggle() && !setting.isOnAtFirst()) {
            *setting.toggle() = false;
        }
    }
}

bool isAnyBusy() {
    if (Clothes::isChanging() || Player::isTeleporting()) {
        return true;
    }
    for (const Feature *feature : menuDefinition.features) {
        if (feature->isBusy && feature->isBusy()) {
            return true;
        }
    }
    return false;
}

/* Whether the features had their time to undo what they did. */
bool haveFeaturesStopped() {
    constexpr uint32_t enough = 60; /* paced frames, for what a feature does only now and then */
    constexpr uint32_t most = 900;
    if (isAnyBusy()) {
        quiet = 0;
    }
    if (quiet < enough && waited >= most) {
        log("[ol] leaving: something did not end in time");
        isUnfinished = true;
        return true;
    }
    return quiet >= enough;
}

/* What is on its way for a feature. */
void stopWork() {
    stopPersonSpawning();
    stopPropSpawning();
    stopVehicleSpawning();
    stopClothes();
    stopTeleport();
    stopMusic();
}

/* What still leads to the core, such as in an object that the game does not use at the moment. */
void restorePlaces() {
    int32_t restored = 0;
    for (int32_t i = 0; i < placeCount; i++) {
        const Place place = places[i];
        if (place.before != 0 && isOwnMemory(memory::read<uintptr_t>(place.address))) {
            memory::write<uintptr_t>(place.address, place.before);
            restored++;
        }
    }
    if (restored > 0) {
        log("[ol] leaving: put back pointers that no feature did");
    }
}

uint32_t countPlacesLeft() {
    uint32_t left = (areTooMany ? 1 : 0) + (isUnfinished ? 1 : 0);
    for (int32_t i = 0; i < placeCount; i++) {
        left += isOwnMemory(memory::read<uintptr_t>(places[i].address)) ? 1 : 0;
    }
    return left;
}

} // namespace

bool isOwnMemory(uintptr_t address) {
    return host() && host()->shared && address >= box().region && address - box().region < box().size;
}

void resetLeaving() {
    step = Step::None;
    placeCount = 0;
    areTooMany = false;
    isUnfinished = false;
}

bool isLeaving() {
    return step != Step::None;
}

bool agreeToLeave() {
    if (isLeaving() || !isAsked()) {
        return false;
    }
    tell(Stage::Leaving);
    if (!isAsked()) { /* it was taken back in this moment */
        tell(Stage::Here);
        return false;
    }
    goTo(Step::TurningOff);
    return true;
}

void startLeaving() {
    log("[ol] leaving, another version takes over");
    turnFeaturesOff();
    if (menuDefinition.turnOff) {
        menuDefinition.turnOff();
    }
    for (const Feature *feature : menuDefinition.features) {
        switchOff(feature->settings);
    }
}

bool continueLeaving() {
    constexpr uint32_t hudPatience = 300; /* paced frames */
    constexpr uint32_t settle = 30;       /* for a thread of the game that is on its way through the core */
    if (!isInPlay()) {                    /* a save is loaded meanwhile */
        return false;
    }
    if (hasPaceAdvanced()) {
        waited++;
        quiet++;
    }
    switch (step) {
    case Step::TurningOff:
        if (haveFeaturesStopped()) {
            goTo(Step::LeavingHud);
            leaveHud();
        }
        return false;
    case Step::LeavingHud:
        /* The game may not draw its HUD now. Then the objects of the menu stay in it, unseen. */
        if (!hasLeftHud() && waited < hudPatience) {
            return false;
        }
        /* The engine of the HUD has the addresses of its values, so then the memory must not go. */
        if (!hasLeftHud() || isStillInHud()) {
            log("[ol] leaving: the HUD still has something of the menu");
            isUnfinished = true;
        }
        stopWork();
        restorePlaces();
        goTo(Step::Settling);
        return false;
    case Step::Settling:
        if (waited < settle) {
            return false;
        }
        stopWork(); /* a feature may have begun something since */
        return true;
    case Step::None:
        break;
    }
    return false;
}

void tellGone() {
    __atomic_store_n(&box().pointersLeft, countPlacesLeft(), __ATOMIC_SEQ_CST);
    log("[ol] left the game");
    tell(Stage::Gone);
}

void noteWrite(uintptr_t place, const void *data, size_t size) {
    uintptr_t next = 0;
    if (size != sizeof next || !host() || !host()->shared || isOwnMemory(place)) {
        return;
    }
    __builtin_memcpy(&next, data, sizeof next);
    if (!isOwnMemory(next)) {
        return;
    }
    const auto now = memory::read<uintptr_t>(place);
    if (isOwnMemory(now)) {
        return; /* it is known already */
    }
    int32_t at = 0;
    while (at < placeCount && places[at].address != place) {
        at++;
    }
    if (at == mostPlaces) { /* the first ones may have been given back long ago */
        at = 0;
        while (at < placeCount && isOwnMemory(memory::read<uintptr_t>(places[at].address))) {
            at++;
        }
    }
    if (at == mostPlaces) {
        areTooMany = true;
        return;
    }
    places[at] = {.address = place, .before = now};
    placeCount = at == placeCount ? placeCount + 1 : placeCount;
}

Visit::Visit() {
    if (host() && host()->shared) {
        __atomic_fetch_add(&box().inside, 1U, __ATOMIC_SEQ_CST);
    }
}

Visit::~Visit() {
    if (host() && host()->shared) {
        __atomic_fetch_sub(&box().inside, 1U, __ATOMIC_SEQ_CST);
    }
}

} // namespace ol
