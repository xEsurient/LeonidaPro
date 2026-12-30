#pragma once

#include "ol/types.hpp"

/* Working with colors, which are 0xRRGGBB. */

namespace ol {

/* From one color to another: 0 is the first one, and 1 the second. */
uint32_t mixed(uint32_t from, uint32_t to, float amount);

/* As the guidelines for web pages count it: 1 for the same color, and 21 for black and white. */
float contrastOf(uint32_t color, uint32_t other);

/* What they ask for between a text and what is behind it. */
inline constexpr float readableText = 4.5F;

/* The color, made lighter or darker until it has this much contrast to what is behind it. */
uint32_t readable(uint32_t color, uint32_t behind, float enough);

/* A color as a player thinks of it. */
struct Shade {
    int32_t hue = 0;        /* 0 to 359: red, yellow, green, blue, purple and back to red */
    int32_t strength = 0;   /* 0 for gray to 100 */
    int32_t brightness = 0; /* 0 for black to 100 */

    friend constexpr bool operator==(const Shade &a, const Shade &b) = default;
};

uint32_t colorOf(const Shade &shade);

/* The nearest one. A gray has no hue, and gets 0. */
Shade shadeOf(uint32_t color);

} // namespace ol
