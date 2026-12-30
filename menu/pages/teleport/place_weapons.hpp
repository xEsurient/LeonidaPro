#pragma once

#include "ol/ol.hpp"

/* Which weapon lies at a place, for the lists Unique Weapons and Weapon Pickups. Nearly all unique ones are an ordinary weapon
 * with a look of its own, and the game only has a picture of the ordinary one. */
struct PlaceWeapon {
    uint16_t place; /* the id of the entry */
    bool isSpecial; /* it has such a look */
    ol::Weapon weapon;
};

/* Sorted by place. */
extern const ol::List<const PlaceWeapon> placeWeapons;

/* nullptr for all other places, and for the few pickups of which nobody says what they are. */
const PlaceWeapon *weaponAt(const ol::CatalogEntry &entry);
