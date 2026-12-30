#pragma once

#include "ol/ol.hpp"

/* The weapons that the player had with them, to get them again. */
extern ol::Page loadoutsPage;
extern const ol::Feature loadoutsFeature;

/* Leaves the rest of a loadout away that is still being given. */
void stopLoadout();
