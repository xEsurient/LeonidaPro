#pragma once

#include "ol/ol.hpp"

/* How the vehicle that the player drives behaves. The game has these numbers once for all vehicles of a model, so they
 * get their own values back as soon as the player leaves it. */
extern const ol::Page handlingPage;
extern const ol::Feature handlingFeature;

/* At once, and not in the next frame. */
void stopHandling();

/* Flags followed by the seven sliders and top speed. No flags is a slot from before this. */
struct HandlingPreset {
    uint32_t data[9] = {};
};

HandlingPreset captureHandling(const ol::Vehicle &vehicle);
void useHandling(const ol::Vehicle &vehicle, const HandlingPreset &preset);
