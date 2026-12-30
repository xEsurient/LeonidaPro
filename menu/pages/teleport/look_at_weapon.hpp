#pragma once

#include "ol/ol.hpp"

/* Test: somebody shows the real weapon. */
extern ol::Page lookAtWeaponPage;

/* The one that an entry of that page stands for, or that lies at a place of the lists of places. An empty one for every other
 * entry, which is only compared. */
ol::WeaponVariant uniqueWeaponOf(const ol::CatalogEntry *entry);

/* What gives it the look, also when this version of the game lacks it, or 0. */
uint32_t uniqueItemOf(const ol::CatalogEntry *entry);
