#pragma once

#include "ol/ol.hpp"

/* Marks on people and vehicles, also behind walls. */
extern const ol::Page espPage;
extern const ol::Feature espFeature;

/* Only the main switch: what it shows stays as the player chose it. */
void stopEsp();

/* How it went in the last frame. */
struct EspCost {
    int32_t marked = 0;
    int32_t leftOut = 0; /* had no room in the game's list */
    int32_t glowing = 0; /* of those that are marked */
    int32_t bars = 0;
};
extern EspCost espCost;

/* The sums of some frames, for the log. */
struct EspUse {
    int32_t frames = 0;
    int32_t marks = 0;
    int32_t glowing = 0;
    int32_t bars = 0;
    int32_t texts = 0;
    int32_t time = 0; /* of our own work, in microseconds */

    void add(const EspCost &cost, int32_t lines, int32_t took) {
        frames++;
        marks += cost.marked;
        glowing += cost.glowing;
        bars += cost.bars;
        texts += lines;
        time += took;
    }
};
extern EspUse espUse;

/* 0 while it is off, and else another number for all that it can show. */
int32_t espLook();
const char *espStyle();
