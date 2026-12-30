#include "ol/ol.hpp"

/* The color themes to choose from. The first one is the default. A theme is saved by its place, so new ones go to the
 * end. Before version 1.52.0, the first one was what is Stock now. That was also saved for everyone who never chose a
 * theme, so place 0 is still the default. An older menu shows the look of Stock for the numbers it does not know.
 *
 * Every banner gets the left, right and light color of the theme. Only the city keeps its own colors with Stock. The two at
 * the end are those that the player makes. They have no place in the list of colors. */

namespace ol {

const char *const accentNames[] = {
    "LeonidaPro", "Ocean", "Crimson", "Lime", "Amber", "Violet", "Stock", madeNames[0], madeNames[1], nullptr,
};

/* What LeonidaPro chooses itself, instead of what the menu makes from its five colors. The banners keep to those. */
constexpr ThemeDetails leonidaPro = {
    .parts =
        {
            0x2C1B4C, 0x2C1B4C, /* title bar, left and right */
            0xF0447A, 0xF0447A, /* selected row, left and right */
            0xFF6B98, 0xFF6B98, /* controls, left and right */
            0x0B0814, /* background */
            0xFFFFFF, /* titles */
            0xCDB9FA, /* headings */
            0xF4F0FA, /* rows */
            0xD9D2E8, /* values */
            0xFFFFFF, /* icons */
        },
    .lineLeft = 0x3E3458,
    .lineRight = 0x8B73C6,
    .disabled = 0x95919F,
    .disabledSelected = 0xD8BFD0,
    .off = 0x2F2842,
    .offEdge = 0x9D94B6,
    .track = 0x453C5E,
    .titleOpacity = 80,
    .selectionOpacity = 38,
    .edgeOpacity = 100,
    .sheetOpacity = 68,
    .precise =
        {
            .background = 0x0B0912,
            .card = 0x15121F,
            .line = 0x272236,
            .edge = 0x2C263C,
            .outline = 0x3A3350,
            .off = 0x67617E,
            .offSelected = 0x777090,
            .knob = 0xC6C0D6,
            .faint = 0x8F88A6,
            .track = 0x211C30,
            .thumb = 0x7A7394,
            .title = 0xFFFFFF,
            .label = 0xE9E6F2,
            .value = 0xC6C0D6,
            .soft = 0xA29BB8,
            .heading = 0xC3AFF2,
            .disabled = 0x807C8C,
            .accent = 0xFF6B98,
            .selection = 0xFF6B98,
            .selectionShare = 22,
        },
};

const Accent accents[] = {
    {.left = 0xE8486F, .right = 0x3C1670, .background = 0x120A1E, .text = 0xFFF6EA, .light = 0xFFD896, .details = &leonidaPro},
    {.left = 0x1E5BFF, .right = 0x0A1A5E, .light = 0xFFDCA8},
    {.left = 0xE8283C, .right = 0x5A0C14, .light = 0xFFD08C},
    {.left = 0x58C832, .right = 0x16480E, .light = 0xFFEC98},
    {.left = 0xF5A01E, .right = 0x5E360A, .light = 0xFFF0BE},
    {.left = 0x8A48F0, .right = 0x2A125C, .light = 0xFFC6DC},
    {.left = 0xE8705A, .right = 0x3A1A3C, .light = 0xFFE0B8, .keepsCity = true}, /* the colors of OpenLeonidaMenu. Do not change them */
};

static_assert(count(accents) + mostMade == count(accentNames) - 1, "every theme needs a name and its colors");

} // namespace ol
