#include "check.hpp"

#include "ol/color.hpp"
#include "ol/made_theme.hpp"

#include <cstdlib>

using namespace ol;

TEST(aShadeIsItsColor) {
    CHECK_EQUAL(colorOf(Shade{.hue = 0, .strength = 100, .brightness = 100}), 0xFF0000U);
    CHECK_EQUAL(colorOf(Shade{.hue = 60, .strength = 100, .brightness = 100}), 0xFFFF00U);
    CHECK_EQUAL(colorOf(Shade{.hue = 120, .strength = 100, .brightness = 100}), 0x00FF00U);
    CHECK_EQUAL(colorOf(Shade{.hue = 180, .strength = 100, .brightness = 100}), 0x00FFFFU);
    CHECK_EQUAL(colorOf(Shade{.hue = 240, .strength = 100, .brightness = 100}), 0x0000FFU);
    CHECK_EQUAL(colorOf(Shade{.hue = 300, .strength = 100, .brightness = 100}), 0xFF00FFU);
    CHECK_EQUAL(colorOf(Shade{.hue = 30, .strength = 100, .brightness = 100}), 0xFF8000U);
    CHECK_EQUAL(colorOf(Shade{.hue = 200, .strength = 0, .brightness = 100}), 0xFFFFFFU);
    CHECK_EQUAL(colorOf(Shade{.hue = 200, .strength = 70, .brightness = 0}), 0U);
    CHECK_EQUAL(colorOf(Shade{.hue = -60, .strength = 200, .brightness = 200}), 0xFF00FFU);
    CHECK(shadeOf(0) == Shade{} && shadeOf(0xFFFFFF) == (Shade{.brightness = 100}));
}

/* Percents are not as fine as bytes, so a color comes back a little changed at most. */
TEST(aColorComesBackFromItsShade) {
    int32_t most = 0;
    for (uint32_t color = 0; color <= 0xFFFFFF; color += 997) {
        const Shade shade = shadeOf(color);
        CHECK(shade.hue >= 0 && shade.hue < 360 && shade.strength >= 0 && shade.strength <= 100 && shade.brightness >= 0 && shade.brightness <= 100);
        const uint32_t back = colorOf(shade);
        for (uint32_t shift = 0; shift < 24; shift += 8) {
            const int32_t away = std::abs(static_cast<int32_t>((color >> shift) & 0xFFU) - static_cast<int32_t>((back >> shift) & 0xFFU));
            most = away > most ? away : most;
        }
    }
    CHECK(most <= 4);
}

TEST(readableColorsAreReadable) {
    CHECK_EQUAL(readable(0xFFFFFF, 0, 4.5F), 0xFFFFFFU);
    CHECK_EQUAL(readable(0xE8486F, 0x0A0A0A, 4.5F), 0xE8486FU);
    CHECK(contrastOf(0xFFFFFF, 0) > 20.9F && contrastOf(0x123456, 0x123456) == 1.0F);
    for (uint32_t behind = 0; behind <= 0xFFFFFF; behind += 0x030507) {
        for (const uint32_t color : {0U, 0x808080U, 0xFF0000U, 0x0000FFU, 0xFFFFFFU}) {
            CHECK(contrastOf(readable(color, behind, readableText), behind) >= readableText);
        }
    }
}

TEST(aMadeThemeStartsWithTheFirstOne) {
    MadeTheme theme = {};
    CHECK_EQUAL(theme.accent().left, accents[0].left);
    CHECK_EQUAL(theme.accent().right, accents[0].right);
    theme.setColor(MadeColor::Second, {.hue = 359, .strength = 100, .brightness = 99});
    CHECK(theme.color(MadeColor::Second) == (Shade{.hue = 359, .strength = 100, .brightness = 99}));
    CHECK_EQUAL(theme.accent().left, accents[0].left);
    CHECK_EQUAL(madePlaceOf(0), -1); /* the menu of these tests has none */
}
