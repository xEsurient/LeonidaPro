#include "items/ground.hpp"

#include "common/common.hpp"
#include "common/fixed_list.hpp"
#include "items/giving.hpp"

using namespace ol;

namespace ground {

namespace {

constexpr uint64_t duffelBag = 0xcc8b2ec5037e818d; /* for items that have no model */

struct Lying {
    Entity prop;
    ItemId item = {};
    int32_t amount = 0;
    bool isRefused = false; /* until the player has walked away from it */
};

FixedList<Lying, 8> lying;
bool isCleared;
Lying next; /* the one that still loads */
Entity taken; /* the one the player is getting */

void appeared(const Entity &prop) {
    if (isCleared) {
        if (prop) {
            prop.remove();
        }
        return;
    }
    if (!prop) {
        showHelp("It did not appear. Try again, or somewhere else.");
        log("ground: the object did not appear");
        return;
    }
    natives::entityKeep.call(prop, true, 0);
    next.prop = prop;
    lying.add(next);
    showHelp("Walk up to it to pick it up.");
}

/* The place of a person is at the hips, and the item lies on the ground. */
bool isAtFeet(const Vec3 &way) {
    constexpr float highest = 2.0F;
    return way.horizontalLength() < reach && way.z < highest && way.z > -highest;
}

/* The others stay on the ground, until there is room. */
void pickedSome(int32_t arrived) {
    static char text[80];
    for (int32_t i = 0; i < lying.size(); i++) {
        if (lying[i].prop == taken) {
            lying[i].amount -= arrived;
            showHelp(TextWriter(text).append("Picked up ", arrived, ". No room for the other ", lying[i].amount, ".").text());
        }
    }
}

void picked(ItemId /*item*/, giving::Outcome outcome, int32_t arrived) {
    const bool isTheirs = outcome == giving::Outcome::Given || outcome == giving::Outcome::InBag;
    if (!isTheirs) {
        if (outcome == giving::Outcome::Some) {
            pickedSome(arrived);
        } else {
            showHelp(giving::explain(outcome));
        }
        return;
    }
    for (int32_t i = lying.size() - 1; i >= 0; i--) {
        if (lying[i].prop == taken) {
            lying.remove(i);
        }
    }
    (void)taken.remove();
    showHelp(outcome == giving::Outcome::Given ? "Picked up." : giving::explain(outcome));
}

/* Returns whether that is enough for now. */
bool pickUp(int32_t index, const Player &player) {
    Lying &one = lying[index];
    if (!one.prop) {
        lying.remove(index); /* the game took it away */
        return true;
    }
    if (!isAtFeet(one.prop.position() - player.position())) {
        one.isRefused = false;
        return false;
    }
    if (one.isRefused) {
        return false;
    }
    const Entity before = taken;
    const Lying wanted = one;
    one.isRefused = true; /* until it is known; when it is given, it goes from the list */
    taken = wanted.prop;
    if (!giving::start(wanted.item, wanted.amount, picked)) {
        taken = before;
        one.isRefused = false;
    }
    return true;
}

void update() {
    constexpr uint32_t checkFrames = 6;
    const Player player = Player::current();
    if (lying.size() == 0 || !isEvery(checkFrames) || player.vehicle()) {
        return;
    }
    for (int32_t i = lying.size() - 1; i >= 0; i--) {
        if (pickUp(i, player)) {
            return; /* one at a time */
        }
    }
}

} // namespace

void put(ItemId item, int32_t amount) {
    constexpr float distance = 2.5F; /* metres */
    constexpr float below = 0.8F;
    if (lying.isFull()) {
        showHelp("Pick up some of the others first, or take them away.");
        return;
    }
    const Player player = Player::current();
    if (player.vehicle()) {
        showHelp("Get out of the vehicle first.");
        return;
    }
    const Vec3 forward = player.forward().horizontal();
    if (!player.canMoveBy(forward * distance)) {
        showHelp("There is no room in front of you.");
        return;
    }
    const uint64_t own = modelOf(item);
    const Vec3 step = {.x = forward.x * distance, .y = forward.y * distance, .z = -below};
    if (!requestProp({.model = own != 0 ? own : duffelBag, .position = player.position() + step, .forward = forward},
                     appeared)) {
        showHelp("Wait for the last one to appear.");
        return;
    }
    isCleared = false;
    next = {.item = item, .amount = amount};
}

void clear() {
    isCleared = true;
    for (int32_t i = lying.size() - 1; i >= 0; i--) {
        if (lying[i].prop) {
            (void)lying[i].prop.remove();
        }
        lying.remove(i);
    }
}

void forgetItems() {
    lying.clear();
    next = {};
    taken = {};
    isCleared = false;
    giving::reset();
}

/* The next save must not get what was on its way or on the ground. After a death that is still there, and it is taken
 * away in the first frame of play. */
bool areLeftBehind;

constexpr Events events = {.playEnded = [] {
    areLeftBehind = true;
    next = {};
    taken = {};
    giving::reset();
}};

void frame() {
    if (areLeftBehind) {
        areLeftBehind = false;
        clear();
        isCleared = false;
    }
    update();
}

const Feature feature = {.init =
                             [] {
                                 areLeftBehind = false;
                                 forgetItems();
                             },
                         .frame = frame, .events = &events, .stop = endsByItself};

} // namespace ground
