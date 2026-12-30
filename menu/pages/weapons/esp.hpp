#pragma once

#include "ol/ol.hpp"

/* Marks on people and vehicles, also behind walls. */
extern const ol::Page espPage;
extern const ol::Feature espFeature;

/* Only the main switch: what it shows stays as the player chose it. */
void stopEsp();

/* How it went in the last frame, for the tests. */
struct EspCost {
    int32_t marked = 0;
    int32_t leftOut = 0; /* had no room in the game's list */
};
extern EspCost espCost;
