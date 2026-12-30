#pragma once

#include "ol/ol.hpp"

/* Weapons with a look of their own, such as those of characters and those that are found or won. */
void openSpecialWeapons(ol::Page &page);

/* The one that an entry of that page stands for. An empty one for every other entry, which is only compared. */
ol::WeaponVariant specialWeaponOf(const ol::CatalogEntry *entry);
