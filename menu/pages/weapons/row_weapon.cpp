#include "weapons/row_weapon.hpp"

#include "common/double.hpp"
#include "teleport/look_at_weapon.hpp"
#include "weapons/special.hpp"

using namespace ol;

namespace {

const void *lastRow; /* what it stands for */
WeaponVariant weapon;

/* To look one up takes a while, so only when the player is on another row. */
void frame() {
    const Item *const item = selectedItem();
    const void *const now = item != nullptr && item->kind() == ItemKind::Action && areKnown(needs<weaponVariantNeeds,
                            Inventory::weaponNeeds, showing::needs>) ? item->target() : nullptr;
    if (now != lastRow) {
        lastRow = now;
        const auto *const entry = static_cast<const CatalogEntry *>(now);
        weapon = specialWeaponOf(entry);
        if (!weapon) {
            weapon = uniqueWeaponOf(entry);
        }
    }
    showing::ofRow(weapon);
}

void forget() {
    lastRow = nullptr;
    weapon = {};
}

constexpr Events events = {.playEnded = forget};

} // namespace

const Feature rowWeaponFeature = {.init = forget, .frame = frame, .events = &events, .stop = endsByItself};
