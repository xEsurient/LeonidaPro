#pragma once

#include "ol/text.hpp"
#include "ol/types.hpp"

/* The look of the menu and the buttons that open it. Pages may change `config` directly: the menu
 * follows it every frame, and it is saved with the other settings. */

namespace ol {

/* The side of the screen the menu is on, in the order of anchorNames. */
enum class Anchor : int32_t { Right, Centre, Left };

/* How the menu is arranged, in the order of menuStyleNames. */
enum class MenuStyle : int32_t {
    Classic,    /* one panel, which starts with the first page */
    Categories, /* the first page stays beside the others, and L1 and R1 choose from it */
};

/* Where the line is that tells what the buttons do, in the order of hintPlaceNames. */
enum class HintPlace : int32_t { Off, UnderMenu, ScreenBottom };

/* What has a color. The bars and controls run from one color at their left edge to another at their right. */
enum class ColoredPart : int32_t {
    TitleBarLeft,
    TitleBarRight,
    SelectionLeft,
    SelectionRight,
    ControlsLeft,
    ControlsRight,
    Background,
    TitleText,
    HeadingText,
    RowText,
    ValueText,
    Icons, /* that have no color of their own */
};

/* How the menu is drawn. MenuStyle says where its pages are listed, which works with each of them. */
enum class MenuDesign : int32_t {
    Present,
    Precise, /* groups of rows on cards with thin lines, and what is on in the last line: see core/precise.hpp */
};

/* How it looks when a row was used with a hotkey or the quick wheel, in the order of noticeStyleNames. */
enum class NoticeStyle : int32_t {
    Default, /* the medallion in the precise design, and the pill in the present one */
    Pill,
    Card,
    Medallion,
    ColorBlock,
    SmallMenu,
    Countdown,
};

inline constexpr int32_t coloredPartCount = static_cast<int32_t>(ColoredPart::Icons) + 1;

/* What a theme can choose beyond its five colors, for each design. Without it, the menu makes all of this from them. What the
 * player chose under Colors comes first. A color of 0 is the one that is made from the theme. */
struct ThemeDetails {
    /* The present design, whose bars and controls run from left to right. */
    uint32_t parts[coloredPartCount] = {}; /* by ColoredPart */
    uint32_t lineLeft = 0;                 /* beside a heading, from the edge to the text */
    uint32_t lineRight = 0;
    uint32_t disabled = 0x8C8C8C;
    uint32_t disabledSelected = 0x8C8C8C;
    uint32_t off = 0x706F7B; /* of a switch */
    uint32_t offEdge = 0x29282F;
    uint32_t track = 0; /* the empty part of a slider */
    /* Percent, while the opacities have their initial values. */
    int32_t titleOpacity = 35;
    int32_t selectionOpacity = 35;
    int32_t edgeOpacity = 60; /* of the lines along the selected row */
    int32_t sheetOpacity = 40;

    /* The precise design. */
    struct Precise {
        uint32_t background = 0x0B0A0F;
        uint32_t card = 0x17151D;
        uint32_t line = 0x2A2733;
        uint32_t edge = 0x302D3A;
        uint32_t outline = 0x3A3742;
        uint32_t off = 0x3A3746;
        uint32_t offSelected = 0x4C4859;
        uint32_t knob = 0xA09DAC; /* of a switch that is off */
        uint32_t faint = 0x8A8799;
        uint32_t track = 0x25222D;
        uint32_t thumb = 0x77748A;
        uint32_t title = 0xF7F7FA;
        uint32_t label = 0xECEAF2;
        uint32_t value = 0xC9C7D4;
        uint32_t soft = 0xA09DAC;
        uint32_t heading = 0xA09DAC;
        uint32_t disabled = 0x8A8799;
        uint32_t accent = 0;
        uint32_t selection = 0;
        int32_t selectionShare = 16; /* percent of it in the fill of the selected row */
    } precise;
};

/* The colors of a theme (0xRRGGBB): of the bars and controls at their left and right edges, of the background, and of
 * all texts. */
struct Accent {
    uint32_t left = 0;
    uint32_t right = 0;
    uint32_t background = 0x0A0A0A;
    uint32_t text = 0xFFFFFF;
    uint32_t light = 0; /* of the sun and the lettering in a banner. 0 to show each banner as it is */
    bool keepsCity = false; /* the banner City shows its own colors with this theme */
    const ThemeDetails *details = nullptr;
};

/* Sizes are on a stage of 3840 by 2160, at a scale of 100%. */
struct Theme {
    int32_t style; /* index into menuStyleNames */
    int32_t scale; /* percent */
    int32_t width;
    int32_t rows; /* most rows shown at once */
    int32_t header;
    int32_t row;
    int32_t radius;
    int32_t anchor; /* index into anchorNames */
    int32_t offsetX;
    int32_t offsetY;
    int32_t accent;                    /* index into accentNames */
    int32_t own;                       /* index into ownThemeNames; 0 for the accent */
    int32_t banner;                    /* index into bannerNames */
    uint32_t colors[coloredPartCount]; /* by ColoredPart, or noColor for the one of the accent */
    int32_t barOpacity;                /* percent, like the other */
    int32_t backgroundOpacity;
    int32_t titleFont; /* index into fontNames */
    int32_t rowFont;
    int32_t hints; /* index into hintPlaceNames */
    bool showsHeader;
    bool showsOwnHeader; /* instead of the one of the theme, when the player has one */
    bool showsFooter;
    bool showsScrollbar;
    bool showsIcons;        /* on the rows */
    bool showsPictures;     /* beside the menu */
    bool showsExplanations; /* of the selected row, under the menu */
    int32_t design;         /* index into menuDesignNames */
    int32_t notice;         /* index into noticeStyleNames */
    Accent made;            /* the colors of the player's own theme while that is chosen, see made_theme.hpp */
};

struct Config {
    int32_t openLeft;  /* index into openLeftNames */
    int32_t openRight; /* index into openRightNames */
    bool search;       /* on the shown page, with R3 */
    Theme theme;
};

extern Config config;

inline constexpr int32_t mostRows = 19;

/* The ranges of the numbers in Theme, with the normal look as initial values. */
namespace layout {

inline constexpr IntRange scale = {.min = 80, .max = 150, .step = 5, .initial = 115};
inline constexpr IntRange width = {.min = 560, .max = 1000, .step = 20, .initial = 700};
inline constexpr IntRange rows = {.min = 6, .max = mostRows, .step = 1, .initial = mostRows};
inline constexpr IntRange header = {.min = 70, .max = 300, .step = 10, .initial = 190};
inline constexpr IntRange row = {.min = 44, .max = 80, .step = 2, .initial = 56};
inline constexpr IntRange radius = {.min = 0, .max = 40, .step = 2, .initial = 15};
inline constexpr IntRange offsetX = {.min = -1600, .max = 1600, .step = 20, .initial = 0};
inline constexpr IntRange offsetY = {.min = -260, .max = 1200, .step = 10, .initial = 0};
inline constexpr IntRange barOpacity = {.min = 0, .max = 100, .step = 5, .initial = 35};
inline constexpr IntRange backgroundOpacity = {.min = 0, .max = 100, .step = 5, .initial = 40};

} // namespace layout

/* For choice items. */
extern const char *const menuStyleNames[];
extern const char *const menuDesignNames[];
extern const char *const noticeStyleNames[];
extern const char *const anchorNames[];
extern const char *const hintPlaceNames[];
extern const char *const coloredPartNames[];
extern const char *const fontNames[];
extern const char *const bannerNames[]; /* by Banner */
extern const char *const openLeftNames[];
extern const char *const openRightNames[];

/* Sizes, position and what is shown, without the colors and buttons. */
void resetLayout();

/* Back to the colors of the accent. */
void resetColorsAndFonts();

/* What is not one of the parts: those of the theme, or the usual ones. */
const ThemeDetails &detailsOf(const Theme &theme);

/* The color a part has now. */
uint32_t colorOf(const Theme &theme, ColoredPart part);

/* The pictures above and below the rows. It decides how they take the colors of a theme. The settings file has their numbers,
 * so new ones go to the end. */
enum class Banner : int32_t {
    MapLines, /* holds shares of the left and right color, and of the one of the texts */
    Wetlands, /* the same with the light color in place of the one of the texts */
    City,     /* has colors of its own. Other themes than its own give it theirs, by its brightness */
};

inline constexpr int32_t bannerCount = static_cast<int32_t>(Banner::City) + 1;

/* The middle of the name in the picture, as a part of its width. A panel that is narrower than the picture shows what is
 * around it. The names are at most half as wide as their pictures. */
constexpr float nameMiddleOf(Banner banner) {
    constexpr float middles[] = {230.0F, 440.0F, 412.0F};
    static_assert(count(middles) == bannerCount);
    return middles[static_cast<int32_t>(banner)] / 806.0F;
}

/* Provided by menu/theme.cpp: the color themes to choose from, in the same order. The names end with nullptr. Before that
 * they can have those of made_theme.hpp, which are not in accents. */
extern const Accent accents[];
extern const char *const accentNames[];

/* Themes of the player, from a file on the console. The first name stands for none of them. */
inline constexpr int32_t mostOwnThemes = 4;
extern const char *ownThemeNames[mostOwnThemes + 2];

/* What was found, or what is wrong with it. */
void writeOwnLook(TextWriter &out);

} // namespace ol
