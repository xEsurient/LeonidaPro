#include "check.hpp"
#include "fake_gfx.hpp"
#include "game.hpp"

#include "core/own_look.hpp"
#include "core/precise.hpp"
#include "ol/ol.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace ol;

namespace {

enum : int32_t { stock = 6, mine = 7, mine2 = 8 }; /* in accentNames */

void openWith(const char *settings) {
    test::start(settings);
    test::openMenu();
    CHECK(test::choose("Settings"));
    CHECK(test::choose("My theme"));
}

/* The page starts with the one that is shown, or else with the one that it had before: here the first. */
void open(const char *settings = "") {
    openWith("accent=7\n");
    openWith(settings);
}

void press(uint32_t button, int32_t times) {
    for (int32_t i = 0; i < times; i++) {
        test::press(button);
    }
}

/* A color as the settings file has it. */
std::string pack(int32_t hue, int32_t strength, int32_t brightness) {
    MadeTheme theme = {};
    theme.setColor(MadeColor::Main, {.hue = hue, .strength = strength, .brightness = brightness});
    char text[32];
    TextWriter out(text);
    Setting("x", List<uint32_t>(theme.colors, 1)).write(out);
    return text;
}

/* The discs of the rows, from above. */
std::vector<uint32_t> discs() {
    std::map<double, uint32_t> found;
    const std::string disc = std::to_string(static_cast<int32_t>(icons::disc));
    for (const auto &[number, object] : fakeGfx.objects) {
        if (object.isVisible && object.url.ends_with(disc) && object.numbers.contains("redMultiplier")) {
            const auto part = [&](const char *name) { return static_cast<uint32_t>(std::lround(object.numbers.at(name) * 255.0)); };
            found[object.numbers.at("y")] = (part("redMultiplier") << 16U) | (part("greenMultiplier") << 8U) | part("blueMultiplier");
        }
    }
    std::vector<uint32_t> colors;
    for (const auto &[y, color] : found) {
        colors.push_back(color);
    }
    return colors;
}

} // namespace

TEST(aThemeIsMadeWithSliders) {
    open("own_theme=0\naccent=1\n");
    CHECK_EQUAL(config.theme.accent, 1);
    CHECK(test::choose("Main colour"));
    CHECK_EQUAL(config.theme.accent, 1); /* only looking changes nothing */
    CHECK(test::select("Hue"));
    const int32_t before = lookOf(config.theme);
    press(buttons::padRight, 2);
    CHECK_EQUAL(config.theme.accent, mine);
    const uint32_t color = colorOf(config.theme, ColoredPart::TitleBarLeft);
    CHECK_EQUAL(shadeOf(color).hue, (shadeOf(0xE8486F).hue + 10) % 360);
    const int32_t look = lookOf(config.theme);
    CHECK(look != before && isMadeLook(look) && partsOf(look).accent->left == color);
    CHECK(test::select("Brightness"));
    press(buttons::padLeft, 5);
    CHECK_EQUAL(shadeOf(colorOf(config.theme, ColoredPart::ControlsLeft)).brightness, shadeOf(0xE8486F).brightness - 10);
    CHECK(lookOf(config.theme) != look);

    test::press(test::openCombo); /* which saves */
    const std::string saved = test::game.saved;
    CHECK(saved.find("accent=7\n") != std::string::npos);
    const uint32_t made = colorOf(config.theme, ColoredPart::TitleBarLeft);
    const int32_t madeLook = lookOf(config.theme);
    test::start(saved.c_str());
    test::frames(1);
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::TitleBarLeft), made);
    CHECK_EQUAL(lookOf(config.theme), madeLook); /* the same colors have the same pictures */
}

TEST(aThemeStartsFromAnyOther) {
    open();
    CHECK(test::select("Start from"));
    press(buttons::padRight, 1);
    test::press(buttons::cross); /* asks */
    CHECK_EQUAL(config.theme.accent, 0);
    test::press(buttons::cross);
    CHECK_EQUAL(config.theme.accent, mine);
    for (int32_t i = 0; i < coloredPartCount; i++) { /* a shade is close to its color, and not always the same */
        const uint32_t color = colorOf(config.theme, static_cast<ColoredPart>(i));
        config.theme.accent = 1;
        const uint32_t from = colorOf(config.theme, static_cast<ColoredPart>(i));
        config.theme.accent = mine;
        for (const uint32_t shift : {0U, 8U, 16U}) {
            CHECK(std::abs(static_cast<int32_t>((color >> shift) & 0xFFU) - static_cast<int32_t>((from >> shift) & 0xFFU)) <= 3);
        }
    }
    CHECK(test::select("Theme to change"));
    press(buttons::padRight, 1);
    CHECK_EQUAL(config.theme.accent, mine);
    CHECK_EQUAL(madeThemes[1].colors[0], 0U);
    CHECK(test::select("Start from"));
    press(buttons::padRight, 6); /* the first theme of the player, after Stock */
    CHECK(test::shows(">My theme<"));
    press(buttons::cross, 2);
    CHECK_EQUAL(config.theme.accent, mine2);
    CHECK_EQUAL(std::memcmp(madeThemes[0].colors, madeThemes[1].colors, sizeof madeThemes[0].colors), 0);
    press(buttons::padRight, 1);
    press(buttons::cross, 2); /* itself */
    CHECK_EQUAL(std::memcmp(madeThemes[0].colors, madeThemes[1].colors, sizeof madeThemes[0].colors), 0);
}

/* Every color of the player is allowed, and the menu can still be read. */
TEST(textsOfAMadeThemeCanAlwaysBeRead) {
    int32_t adjusted = 0;
    for (int32_t hue = 0; hue < 360; hue += 60) {
        for (int32_t behind = 0; behind <= 100; behind += 10) {
            for (int32_t text = 0; text <= 100; text += 20) {
                for (const int32_t strength : {0, 100}) {
                    MadeTheme theme = {};
                    theme.setColor(MadeColor::Background, {.hue = hue, .strength = strength, .brightness = behind});
                    theme.setColor(MadeColor::Text, {.hue = 360 - 60 - hue, .strength = 100 - strength, .brightness = text});
                    const Accent accent = theme.accent();
                    CHECK(contrastOf(accent.text, accent.background) >= 4.5F);
                    adjusted += accent.text != colorOf(theme.color(MadeColor::Text)) ? 1 : 0;
                    config.theme.accent = mine;
                    config.theme.made = accent;
                    const PreciseColors colors = preciseColorsOf(config.theme);
                    CHECK(colors.background == accent.background && contrastOf(colors.title, colors.background) >= 4.5F);
                    CHECK(contrastOf(colors.accent, colors.card) >= 4.5F);
                }
            }
        }
    }
    CHECK(adjusted > 100);
    const std::string dark = "accent=7\nmy_theme_1=" + pack(0, 0, 50) + pack(0, 0, 50) + pack(0, 0, 10) + pack(0, 0, 12) + "\n";
    open(dark.c_str());
    CHECK(test::select("Readable"));
    CHECK(test::shows("Text adjusted"));
}

TEST(aWeakTextOnTheBarsIsTold) {
    const std::string white = "accent=7\nbar_opacity=100\nmy_theme_1=" + pack(50, 0, 100) + "\n";
    open(white.c_str());
    CHECK(test::shows("Weak on the bars"));
    open("accent=7\n");
    CHECK(test::shows(">Good"));
}

/* A light background is not there for the most part at first, and a dark scene behind it would hide dark texts. */
TEST(aLightThemeHidesTheScene) {
    const auto shown = [](const std::string &settings, uint32_t color) {
        fakeGfx.isRecording = true;
        test::start(settings.c_str());
        test::openMenu();
        test::frames(20);
        double most = 0.0;
        for (const auto &[number, object] : fakeGfx.objects) {
            for (const FakeCall &call : object.calls) {
                if (call.name == "beginFill" && call.numbers.at(0) == color && call.numbers.at(1) < 0.999 && call.numbers.at(1) != 0.88) { /* neither a mask nor a strip */
                    most = std::max(most, call.numbers.at(1));
                }
            }
        }
        fakeGfx.isRecording = false;
        return most;
    };
    const std::string light = "accent=7\nmy_theme_1=" + pack(0, 0, 50) + pack(0, 0, 50) + pack(0, 0, 100) + pack(0, 0, 0) + "\n";
    CHECK(std::abs(shown(light, 0xFFFFFF) - 0.85) < 0.001);
    CHECK(std::abs(shown(light + "background_opacity=95\n", 0xFFFFFF) - 0.95) < 0.001);
    test::start("");
    const uint32_t ground = colorOf(config.theme, ColoredPart::Background);
    CHECK(std::abs(shown("", ground) - (detailsOf(config.theme).sheetOpacity * 0.01)) < 0.001);
    CHECK(std::abs(shown("accent=1\n", accents[1].background) - 0.4) < 0.001);
}

TEST(aMadeThemeGoesOverOneOfAFile) {
    open();
    config.theme.own = 1;
    CHECK(test::choose("Use it"));
    CHECK_EQUAL(config.theme.own, 0);
    CHECK_EQUAL(config.theme.accent, mine);
}

TEST(aMadeThemeCanBeReset) {
    open(("accent=8\nmy_theme_2=" + pack(200, 50, 50) + "\nmy_theme_2_name=Night\n").c_str());
    CHECK_EQUAL(std::string(accentNames[mine2]), "Night");
    CHECK(test::shows(">Night")); /* the page opens with the one that is shown */
    CHECK(test::choose("Reset this theme"));
    CHECK_EQUAL(std::string(accentNames[mine2]), "Night");
    CHECK(test::choose("Reset this theme"));
    test::frames(1);
    CHECK_EQUAL(std::string(accentNames[mine2]), "My theme 2");
    CHECK_EQUAL(madeThemes[1].colors[0], 0U);
}

TEST(brokenColorsInTheFileDoNoHarm) {
    for (const char *const saved : {"accent=7\nmy_theme_1=zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz\n", "accent=7\nmy_theme_1=x,,\n",
                                    "accent=8\nmy_theme_2=012345678\nmy_theme_2_name=A name that is much longer than any name can be\n"}) {
        open(saved);
        test::frames(20);
        CHECK(isMadeLook(lookOf(config.theme)) && partsOf(lookOf(config.theme)).accent);
        CHECK(std::strlen(accentNames[config.theme.accent]) < sizeof MadeTheme::name);
    }
}

/* The city of Stock has its own colors only there: a copy of it takes on what the player changes. */
TEST(theCityTakesTheColorsOfAMadeTheme) {
    open("banner_scene=2\naccent=6\n");
    CHECK(partsOf(lookOf(config.theme)).accent->keepsCity);
    CHECK(test::select("Start from"));
    press(buttons::padRight, stock);
    press(buttons::cross, 2);
    CHECK_EQUAL(config.theme.accent, mine);
    const LookParts parts = partsOf(lookOf(config.theme));
    CHECK(!parts.accent->keepsCity && parts.banner == Banner::City);
}

/* The game asks for the pictures of a color a little later, when the next one may be chosen already. */
TEST(theLastColorsKeepTheirPictures) {
    test::start("accent=7\n");
    std::set<int32_t> looks;
    int32_t before = 0;
    for (int32_t hue = 0; hue < 360; hue++) {
        madeThemes[0].setColor(MadeColor::Main, {.hue = hue, .strength = 90, .brightness = 80});
        test::frames(1);
        const int32_t look = lookOf(config.theme);
        looks.insert(look);
        CHECK(partsOf(look).accent && partsOf(look).accent->left == colorOf(config.theme, ColoredPart::TitleBarLeft));
        CHECK(before == 0 || partsOf(before).accent);
        before = look;
    }
    CHECK_EQUAL(looks.size(), 360U);
}

/* While a slider moves, the bars follow at once. The pictures wait until it rests. */
TEST(picturesWaitUntilTheSliderRests) {
    test::start("accent=7\n");
    test::openMenu();
    test::frames(20);
    const int32_t loads = fakeGfx.loads;
    for (int32_t hue = 10; hue < 300; hue += 10) {
        madeThemes[0].setColor(MadeColor::Main, {.hue = hue, .strength = 90, .brightness = 80});
        test::frames(5);
    }
    CHECK_EQUAL(fakeGfx.loads, loads);
    test::frames(20);
    CHECK_EQUAL(fakeGfx.loads, loads + 2 * (fakeGfx.loads - loads > 2 ? 2 : 1)); /* one header and one footer for each panel */
}

TEST(theRowsShowTheirColors) {
    for (const char *const design : {"", "menu_design=1\n"}) {
        fakeGfx.isRecording = true;
        open((std::string(design) + "my_theme_1=" + pack(120, 100, 100) + pack(240, 100, 100) + pack(0, 0, 0) + pack(0, 0, 20) + "\n").c_str());
        test::frames(3);
        const Accent accent = madeThemes[0].accent();
        CHECK(discs() == (std::vector<uint32_t>{0x00FF00, 0x0000FF, 0x010101, accent.text, colorOf(madeThemes[0].color(MadeColor::Highlight))}));
        CHECK(accent.text != 0x333333);
        CHECK(test::choose("Second colour"));
        CHECK(test::select("Brightness"));
        press(buttons::padLeft, 25);
        test::frames(3);
        CHECK(discs() == (std::vector<uint32_t>{0x0000FF, 0x000080, 0x000080}));
        fakeGfx.isRecording = false;
    }
}

/* Dark colors on a dark panel, and light ones on a light panel: something of the other brightness is around them. */
TEST(theDiscsHaveAnEdge) {
    for (const char *const design : {"", "menu_design=1\n"}) {
        for (const bool isLight : {false, true}) {
            fakeGfx.isRecording = true;
            const int32_t brightness = isLight ? 100 : 0;
            open((std::string(design) + "accent=7\nmy_theme_1=" + pack(0, 0, brightness) + pack(0, 0, brightness) + pack(0, 0, brightness) + pack(0, 0, 50) + "\n").c_str());
            test::frames(3);
            const std::string disc = std::to_string(static_cast<int32_t>(icons::disc));
            const std::string edge = isLight ? std::to_string(static_cast<int32_t>(icons::discDark)) : disc;
            int32_t rings = 0;
            for (const auto &[number, front] : fakeGfx.objects) {
                if (!front.isVisible || !front.url.ends_with(disc) || !front.numbers.contains("redMultiplier") || !front.numbers.contains("width")) {
                    continue;
                }
                const auto middleOf = [](const auto &object, const char *at) { return object.numbers.at(at) + (object.numbers.at("width") * 0.5); };
                for (const auto &[other, back] : fakeGfx.objects) {
                    if (other == number || !back.isVisible || !back.url.ends_with(edge) || back.numbers.contains("redMultiplier") || !back.numbers.contains("width")) {
                        continue;
                    }
                    const double wider = back.numbers.at("width") - front.numbers.at("width");
                    rings += std::abs(middleOf(back, "x") - middleOf(front, "x")) < 0.01 && std::abs(middleOf(back, "y") - middleOf(front, "y")) < 0.01 && wider > 3.0 && wider < 9.0;
                }
            }
            CHECK_EQUAL(rings, 5);
            fakeGfx.isRecording = false;
        }
    }
}

TEST(theNameIsTyped) {
    open("accent=7\nmy_theme_1_name=Sunrise\n");
    CHECK(test::shows(">Sunrise"));
    CHECK(test::game.saved.empty() || test::game.saved.find("my_theme_1_name=Sunrise") != std::string::npos);
}
