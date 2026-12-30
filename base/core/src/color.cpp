#include "ol/color.hpp"

namespace ol {

namespace {

constexpr uint32_t white = 0xFFFFFF;

int32_t partOf(uint32_t color, uint32_t shift) {
    return static_cast<int32_t>((color >> shift) & 0xFFU);
}

/* With a curve that is close to the one of the guidelines. */
float brightnessOf(uint32_t color) {
    constexpr float weights[] = {0.0722F, 0.7152F, 0.2126F}; /* blue is in the lowest bits */
    float sum = 0.0F;
    for (uint32_t i = 0; i < 3; i++) {
        const float part = static_cast<float>(partOf(color, i * 8)) / 255.0F;
        sum += weights[i] * part * ((part * ((part * 0.305306011F) + 0.682171111F)) + 0.012522878F);
    }
    return sum;
}

} // namespace

uint32_t mixed(uint32_t from, uint32_t to, float amount) {
    uint32_t color = 0;
    for (uint32_t shift = 0; shift < 24; shift += 8) {
        const auto a = static_cast<float>(partOf(from, shift));
        const auto b = static_cast<float>(partOf(to, shift));
        color |= static_cast<uint32_t>(a + ((b - a) * amount) + 0.5F) << shift;
    }
    return color;
}

float contrastOf(uint32_t color, uint32_t other) {
    const float a = brightnessOf(color) + 0.05F;
    const float b = brightnessOf(other) + 0.05F;
    return a > b ? a / b : b / a;
}

uint32_t readable(uint32_t color, uint32_t behind, float enough) {
    constexpr int32_t mostSteps = 40;
    const bool isDark = contrastOf(white, behind) >= contrastOf(0, behind);
    const uint32_t end = isDark ? white : 0;
    const auto isReadable = [&] { /* a light text on a dark ground, and not the other way around */
        return (brightnessOf(color) > brightnessOf(behind)) == isDark && contrastOf(color, behind) > enough;
    };
    for (int32_t i = 0; i < mostSteps && !isReadable(); i++) {
        color = mixed(color, end, 0.06F);
    }
    return isReadable() ? color : end;
}

uint32_t colorOf(const Shade &shade) {
    constexpr int32_t full = 60 * 100 * 100; /* what a sum of the products below is divided by */
    const int32_t hue = ((shade.hue % 360) + 360) % 360;
    const int32_t strength = clamp(shade.strength, 0, 100);
    const int32_t brightness = clamp(shade.brightness, 0, 100);
    /* How far each part is from its largest value: 0 for none of it, and 60 for all of the strength. */
    const auto away = [hue](int32_t middle) {
        int32_t turn = hue - middle;
        turn = turn < 0 ? -turn : turn;
        turn = turn > 180 ? 360 - turn : turn;
        return clamp(turn - 60, 0, 60);
    };
    constexpr int32_t middles[] = {0, 120, 240}; /* of red, green and blue */
    uint32_t color = 0;
    for (const int32_t middle : middles) {
        const int32_t part = brightness * ((60 * 100) - (strength * away(middle)));
        color = (color << 8U) | static_cast<uint32_t>(((part * 255) + (full / 2)) / full);
    }
    return color;
}

Shade shadeOf(uint32_t color) {
    const int32_t red = partOf(color, 16);
    const int32_t green = partOf(color, 8);
    const int32_t blue = partOf(color, 0);
    const int32_t most = red > green ? (red > blue ? red : blue) : (green > blue ? green : blue);
    const int32_t least = red < green ? (red < blue ? red : blue) : (green < blue ? green : blue);
    const int32_t span = most - least;
    Shade shade = {.brightness = ((most * 100) + 127) / 255};
    if (span == 0) {
        return shade;
    }
    shade.strength = ((span * 100) + (most / 2)) / most;
    const auto turn = [span](int32_t start, int32_t part) { return (((start * span) + (60 * part) + (360 * span) + (span / 2)) / span) % 360; };
    if (most == red) {
        shade.hue = turn(0, green - blue);
    } else if (most == green) {
        shade.hue = turn(120, blue - red);
    } else {
        shade.hue = turn(240, red - green);
    }
    return shade;
}

} // namespace ol
