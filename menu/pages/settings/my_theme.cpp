#include "settings/settings.hpp"

#include "common/second_press.hpp"

using namespace ol;

namespace {

int32_t place; /* of the theme that the page changes */

MadeTheme &edited() {
    return madeThemes[place];
}

/* What a new theme can start from: all others, and then those of the player's file. */
const char *sources[24];
int32_t source;

SecondPress copying;
SecondPress resetting;

/* The page of one color. */
MadeColor which;
Shade shade;

/* 0 would be the own color of the icon. */
uint32_t asIconColor(uint32_t color) {
    return color != 0 ? color : 0x010101;
}

/* A disc of the color. Its edge can be seen on the panel, whatever color both have. */
Item withDisc(const Item &item, uint32_t color) {
    const uint32_t panel = colorOf(config.theme, ColoredPart::Background);
    const bool isLight = contrastOf(0xFFFFFF, panel) < contrastOf(0, panel);
    return item.icon(icons::disc, asIconColor(color), isLight ? icons::discDark : icons::disc);
}

uint32_t shownColor(MadeColor color) {
    const Accent accent = edited().accent();
    return color == MadeColor::Text ? accent.text : colorOf(edited().color(color));
}

/* The text on the brightest end of a bar, over the panel. The game behind the menu is not counted. */
bool isWeakOnBars() {
    constexpr float enough = 3.0F;
    const Accent accent = edited().accent();
    const float bar = static_cast<float>(config.theme.barOpacity) / 100.0F;
    return contrastOf(accent.text, mixed(accent.background, accent.left, bar)) < enough ||
           contrastOf(accent.text, mixed(accent.background, accent.right, bar)) < enough;
}

void writeReadable(TextWriter &out) {
    if (edited().accent().text != colorOf(edited().color(MadeColor::Text))) {
        out.append("Text adjusted");
    } else {
        out.append(isWeakOnBars() ? "Weak on the bars" : "Good");
    }
}

constexpr IntRange hueRange = {.min = 0, .max = 359, .step = 5, .initial = 0};
constexpr IntRange percent = {.min = 0, .max = 100, .step = 2, .initial = 0};

void changeColor();

Item colorItems[] = {
    Number("Hue", shade.hue, hueRange).onChange(changeColor).about("Red, yellow, green, blue, purple, and red again. It does nothing to grey, white and black."),
    Number("Strength", shade.strength, percent, "%").onChange(changeColor).about("0 is grey or white, and 100 the full colour."),
    Number("Brightness", shade.brightness, percent, "%").onChange(changeColor).about("0 is black."),
    Info("Readable", writeReadable),
};

/* The first row shows the hue alone, and the others the color as the menu has it. */
void colorRows() {
    const uint32_t color = shownColor(which);
    colorItems[0] = withDisc(colorItems[0], colorOf(Shade{.hue = shade.hue, .strength = 100, .brightness = 100}));
    colorItems[1] = withDisc(colorItems[1], color);
    colorItems[2] = withDisc(colorItems[2], color);
}

void changeColor() {
    edited().setColor(which, shade);
    useMadeTheme(place);
    colorRows();
}

template <MadeColor color> void openColor(const Page & /*page*/) {
    which = color;
    shade = edited().color(color);
    colorRows();
}

template <MadeColor color> constexpr Page colorPage(const char *title) {
    return {.title = title, .items = colorItems, .opened = openColor<color>};
}

constexpr Page mainPage = colorPage<MadeColor::Main>("Main colour");
constexpr Page secondPage = colorPage<MadeColor::Second>("Second colour");
constexpr Page backgroundPage = colorPage<MadeColor::Background>("Background");
constexpr Page textPage = colorPage<MadeColor::Text>("Text");
constexpr Page highlightPage = colorPage<MadeColor::Highlight>("Highlight");

void update();

void use() {
    useMadeTheme(place);
    update(); /* the edges of the discs go with the background */
    showHelp("The menu shows it now. It is also in the list of themes.");
}

void copySource() {
    if (sources[source] == madeNames[place]) {
        showHelp("This is the theme that you are changing.");
        return;
    }
    if (!copying.confirms("Press again to replace the colours of this theme.")) {
        return;
    }
    const int32_t themes = Names(accentNames).size();
    if (source < themes) {
        edited().copyTheme(source);
    } else {
        edited().copyFileTheme(source - themes + 1);
    }
    useMadeTheme(place);
    update();
}

void typeName() {
    static int32_t named;
    named = place;
    const bool isOpen = typeText("Name of the theme (blank to reset)", madeNames[place], [](const char *text) {
        char name[sizeof MadeTheme::name];
        while (*text == ' ') {
            text++;
        }
        copyText(name, text);
        for (char &letter : name) {
            if (letter == '~' || letter == '<' || letter == '>') { /* they have a meaning in the texts of the game */
                letter = ' ';
            }
        }
        copyText(madeThemes[named].name, name);
    });
    if (!isOpen) {
        showHelp("The keyboard cannot open now.");
    }
}

void reset() {
    if (resetting.confirms("Press again to give this theme its first colours and name.")) {
        edited() = {};
        useMadeTheme(place);
        update();
    }
}

constexpr const char *places[] = {madeNames[0], madeNames[1], nullptr};
static_assert(count(places) == mostMade + 1);

enum : int32_t { firstColorRow = 5 };

Item items[] = {
    Choice("Theme to change", place, places).onChange([] { update(); }),
    Action("Use it", use).about("Any change on this page does that too."),
    Choice("Start from", source, sources).onConfirm(copySource).about("Cross copies the colours of that theme into yours."),
    Action("Name", typeName).needs(needs<typingNeeds>),
    Section("Colours"),
    Submenu("Main colour", mainPage).id("main_color").about("The left end of the bars, the controls, and the sky of the banner."),
    Submenu("Second colour", secondPage).id("second_color").about("The right end of the bars, and the dark parts of the banner."),
    Submenu("Background", backgroundPage).about("Behind the rows. How much the game shines through is not changed by this."),
    Submenu("Text", textPage).about("It is made lighter or darker by itself where it could not be read."),
    Submenu("Highlight", highlightPage).about("The sun and the name on the banners Wetlands and City."),
    Info("Readable", writeReadable).about("Of the text. If it is weak on the bars, change the brightness of the main or second colour."),
    Section("Reset"),
    Action("Reset this theme", reset),
};

void update() {
    for (int32_t i = 0; i < madeColorCount; i++) {
        Item &item = items[firstColorRow + i];
        item = withDisc(item, shownColor(static_cast<MadeColor>(i)));
    }
    int32_t found = 0;
    const auto add = [&found](const char *name) {
        if (found + 1 < count(sources)) {
            sources[found++] = name;
        }
    };
    for (int32_t i = 0; accentNames[i]; i++) {
        add(accentNames[i]);
    }
    for (int32_t i = 1; ownThemeNames[i]; i++) {
        add(ownThemeNames[i]);
    }
    sources[found] = nullptr;
    source = clamp(source, 0, found - 1);
}

void open(const Page & /*page*/) {
    const int32_t shown = config.theme.own == 0 ? madePlaceOf(config.theme.accent) : -1;
    place = shown >= 0 ? shown : place;
    source = 0;
    update();
}

} // namespace

const Page myThemePage = {.title = "My theme", .items = items, .opened = open};
