#include "vehicle/manual_gears.hpp"

#include "common/common.hpp"
#include "common/tasks.hpp"

using namespace ol;

namespace manualGears {

bool isOn;
bool startsInFirst;
int32_t shiftButtons;
const char *const shiftButtonNames[] = {"D-pad Left and Right", "L1 and R1", nullptr};

namespace {

/* The lowest and the highest gear, one after the other as in the game, so that both change at once. */
struct Limits {
    int32_t highest;
    int32_t lowest;

    bool operator==(const Limits &) const = default;
};

static_assert(offsetof(GearboxData, lowest) == offsetof(GearboxData, highest) + sizeof(int32_t));

uintptr_t place;  /* of the gearbox that the menu changes, or 0 */
uintptr_t object; /* its vehicle */
Limits own;       /* what the game had there */
Limits set;       /* what the menu wrote there last */
int32_t gear;     /* that the player wants */
bool isSettled;   /* the vehicle has it */
uint32_t shiftedAt; /* a paced frame */
bool isLogged;      /* the log has the result of that */

Limits limitsAt(uintptr_t box) {
    return memory::read<Limits>(box + offsetof(GearboxData, highest));
}

void write(const Limits &limits) {
    if (limitsAt(place) != limits) {
        memory::write<Limits>(place + offsetof(GearboxData, highest), limits);
    }
    set = limits;
}

/* --- The buttons ------------------------------------------------------------------------------- */

struct Pair {
    uint32_t down;
    uint32_t up;
};

constexpr Pair pairs[] = {{buttons::padLeft, buttons::padRight}, {buttons::l1, buttons::r1}}; /* as in shiftButtonNames */
static_assert(count(pairs) == count(shiftButtonNames) - 1);

uint32_t armed; /* the button of a press that is still short, or 0 */
uint32_t since;

/* 1 for up, -1 for down. Only a short press counts, when it ends: a longer one is for the game, and with R3 it opens the menu.
 * While the phone is open, all of them are for the phone. */
int32_t readButtons() {
    constexpr uint32_t shortPress = 10; /* frames, a third of a second */
    constexpr uint32_t combinations = buttons::r3 | buttons::l3 | buttons::padUp | buttons::padDown | buttons::padLeft | buttons::padRight |
                                      buttons::touchpad; /* not L1 and R1, which are held to drive */
    const Pair &pair = pairs[shiftButtons];
    const uint32_t both = pair.down | pair.up;
    const uint32_t others = combinations & ~both;
    const Input &pad = padInput();
    if (isMenuOpen() || isQuickWheelOpen() || isUsingPhone(Player::current())) {
        armed = 0;
        return 0;
    }
    const uint32_t pressed = pad.pressed & both;
    if (pad.isHeld(others) || pressed == both) {
        armed = 0;
        return 0;
    }
    if (pressed != 0) {
        armed = pressed;
        since = pacedFrames();
    }
    const bool isShort = pacedFrames() - since <= shortPress;
    if (!pad.isHeld(both) || (armed != 0 && isShort)) {
        hideButtons(both); /* before one is pressed too, or the game sees its first frame */
    } else if (armed != 0) {
        returnButtons(armed);
    }
    if (armed == 0 || pad.isHeld(armed)) {
        return 0;
    }
    const bool isLetGo = ((pad.released | pad.pressed) & armed) != 0;
    const int32_t way = armed == pair.up ? 1 : -1;
    armed = 0;
    return isLetGo && isShort ? way : 0;
}

/* --- The gears --------------------------------------------------------------------------------- */

/* A lower gear makes the engine faster. The menu does not do what would break a real one. */
bool isTooFast(const Vehicle &vehicle, const Gearbox &box, int32_t lower) {
    constexpr float most = 1.02F;
    const float revs = revsOf(vehicle);
    return revs > 0.0F && revs * box.between(lower, box.data.gear) > most;
}

void shift(const Vehicle &vehicle, const Gearbox &box, int32_t way) {
    const int32_t next = clamp(gear + way, box.data.firstForwards, own.highest);
    if (next == gear) {
        return;
    }
    const bool isRefused = way < 0 && box.data.gear >= box.data.firstForwards && isTooFast(vehicle, box, next);
    char text[96];
    log(TextWriter(text)
            .append("gears: ", gear, " to ", next, " of ", own.highest, isRefused ? ", too fast" : "", ", has ", box.data.gear)
            .append(", revs ", static_cast<int32_t>(revsOf(vehicle) * 100.0F), "%")
            .text());
    if (!isRefused) {
        gear = next;
        isSettled = false;
        shiftedAt = pacedFrames();
        isLogged = false;
    }
}

/* Whether the game did it, and how long that took. */
void logResult(const Gearbox &box) {
    constexpr uint32_t patience = 90; /* frames */
    const uint32_t passed = pacedFrames() - shiftedAt;
    if (isLogged || (!isSettled && passed < patience)) {
        return;
    }
    char text[96];
    log(TextWriter(text).append("gears: ", isSettled ? "has " : "not done, has ", box.data.gear, " after ", passed, " frames").text());
    isLogged = true;
}

bool take(const Vehicle &vehicle, const Gearbox &box) {
    const Limits now = limitsAt(box.place);
    if (now.lowest < 0 || now.lowest > box.data.firstForwards || now.highest <= box.data.firstForwards || now.highest >= box.data.gears) {
        return false;
    }
    place = box.place;
    object = vehicle.object();
    own = set = now;
    gear = clamp(box.data.gear, box.data.firstForwards, own.highest);
    isSettled = false;
    isLogged = true;
    armed = 0;
    return true;
}

bool isStillThere() {
    return place != 0 && memory::read<uintptr_t>(place + offsetof(GearboxData, vehicle)) == object;
}

} // namespace

void forget() {
    place = object = 0;
    armed = 0;
}

void letGo() {
    /* The place may belong to another vehicle by now, which then has limits of its own. */
    if (isStillThere() && limitsAt(place) == set) {
        write(own);
    }
    forget();
}

void update(const Vehicle &vehicle) {
    constexpr float standing = 0.7F; /* metres per second */
    constexpr float slow = 3.0F;
    const Gearbox box = isOn && vehicle ? gearboxOf(vehicle) : Gearbox();
    if (isOn && vehicle && !box.place && vehicle.object() == object && isStillThere()) {
        return; /* the game is in the middle of changing it */
    }
    if (place && (box.place != place || vehicle.object() != object)) {
        letGo();
    }
    if (!box.place || box.isElectric || (!place && !take(vehicle, box))) {
        letGo();
        return;
    }
    const int32_t first = box.data.firstForwards;
    const bool isBackwards = box.data.gear < first;
    /* A good start puts the vehicle into the next gear by itself. */
    if (isSettled && !isBackwards && box.data.gear == box.data.wanted && box.data.gear > gear && box.data.gear <= own.highest) {
        gear = box.data.gear;
    }
    const int32_t way = readButtons();
    const Input &pad = padInput();
    const float speed = vehicle.speed();
    const bool isGas = pad.isHeld(buttons::r2);
    if (isBackwards || (startsInFirst && speed < standing && !isGas)) {
        gear = first;
    }
    if (way != 0 && !isBackwards) {
        shift(vehicle, box, way);
    }
    isSettled = box.data.gear == gear;
    logResult(box);
    /* L2 goes backwards once the vehicle stands, and R2 forwards again. The game changes to that gear itself. */
    const bool mayGoBack = isBackwards || (pad.isHeld(buttons::l2) && !isGas && speed < slow);
    write({.highest = gear, .lowest = mayGoBack ? own.lowest : gear});
}

} // namespace manualGears
