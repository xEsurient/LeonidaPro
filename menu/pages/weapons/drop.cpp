#include "weapons/drop.hpp"

#include "common/common.hpp"

using namespace ol;

namespace {

Weapon falling = Weapon::None;
uint32_t startedAt;
constexpr uint32_t stepFrames = 30;
uint32_t nextStep; /* since the start */
bool isDropped; /* at least once */

void finish(const char *message) {
    falling = Weapon::None;
    showHelp(message);
}

void start(Weapon weapon) {
    nextStep = stepFrames;
    falling = weapon;
    startedAt = pacedFrames();
    isDropped = false;
}

/* It has to be in the hands first, which takes a moment. */
void update() {
    constexpr uint32_t mostFrames = 240;
    const uint32_t waited = pacedFrames() - startedAt;
    if (falling == Weapon::None || waited < nextStep) {
        return;
    }
    nextStep = waited + stepFrames;
    const Player player = Player::current();
    const Inventory inventory = player.inventory();
    const bool isCarried = inventory.hasWeapon(falling);
    if (isDropped && !isCarried) {
        finish("It lies on the ground.");
    } else if (player.vehicle()) {
        finish("Get out of the vehicle first.");
    } else if (waited > mostFrames) {
        finish(isCarried ? "You cannot drop it here, so you keep it." : "The weapon did not arrive.");
    } else if (isCarried && inventory.currentWeapon() == falling) {
        menu::natives::pedDropWeapon.call(player, true, 0, 0, 0);
        isDropped = true;
    } else if (isCarried) {
        inventory.equip(falling);
    }
}

} // namespace

void dropWeapon(Weapon weapon, int32_t amount) {
    const Player player = Player::current();
    if (falling != Weapon::None) {
        showHelp("Wait until the last one is on the ground.");
    } else if (player.vehicle()) {
        showHelp("Get out of the vehicle first.");
    } else if (!player.inventory().hasWeapon(weapon) && !player.inventory().giveWeapon(weapon, amount)) {
        showHelp("The game refused it. There may be no room for it.");
    } else {
        start(weapon);
    }
}

void dropWeaponInHands() {
    const Weapon weapon = Player::current().inventory().currentWeapon();
    if (weapon == Weapon::None) {
        showHelp("Take a weapon in your hands first.");
        return;
    }
    dropWeapon(weapon, 0);
}

namespace {

/* Also at a loading screen: another save may be loaded. */
void forgetDrop() {
    falling = Weapon::None;
}
constexpr Events dropEvents = {.playEnded = forgetDrop};

} // namespace

const Feature dropFeature = {.init = forgetDrop, .frame = update, .events = &dropEvents, .stop = endsByItself};
