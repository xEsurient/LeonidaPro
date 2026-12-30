#include "check.hpp"
#include "fake_gfx.hpp"
#include "game.hpp"

#include "core/images.hpp"
#include "core/own_look.hpp"
#include "core/precise.hpp"
#include "core/unpack.hpp"
#include "ol/color.hpp"
#include "ol/ol.hpp"
#include "ui_images.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

using namespace ol;

namespace {

/* Two themes that a player made: teal and orange, and dark letters on a light ground. Each number is 1 << 23, the hue << 14, the
 * strength << 7 and the brightness. */
constexpr const char *exampleThemes = "my_theme_1=00G-x600xCGJ00HVg800z8ly00ydVA\nmy_theme_2=00QFVl00MhKY00ywhw00MhAk00QGcO\n";

enum : int32_t { leonidaPro, ocean, crimson, lime, amber, violet, stock };

/* The pixels that the menu shows of a picture, when it is not mixed from the colors of a theme. */
std::vector<uint8_t> pixelsOf(const Picture &picture) {
    std::vector<uint8_t> numbers;
    CHECK(unpack(picture.data + (Picture::colors * 3), picture.size - (Picture::colors * 3),
                 [](void *context, uint8_t color) {
                     static_cast<std::vector<uint8_t> *>(context)->push_back(color);
                     return true;
                 },
                 &numbers));
    CHECK_EQUAL(numbers.size(), static_cast<size_t>(picture.width) * static_cast<size_t>(picture.height));
    std::vector<uint8_t> pixels;
    for (const uint8_t number : numbers) {
        pixels.insert(pixels.end(), picture.data + (number * 3), picture.data + (number * 3) + 3);
    }
    return pixels;
}

struct Texture {
    uint32_t width;
    uint32_t height;
    uint64_t pitch;
    uint64_t size;
    uint8_t *data;
};
uint8_t textureData[806 * 218 * 4];
Texture texture;
alignas(8) uint8_t image[0x40]; /* the game's object, with its texture at 0x38 */

void *createGameImage(uint64_t /*a*/, uint64_t /*b*/, const uint32_t *size, uint64_t /*c*/, uint64_t /*d*/, uint64_t /*e*/) {
    texture = {.width = size[0], .height = size[1], .pitch = uint64_t{size[0]} * 4, .size = sizeof textureData, .data = textureData};
    const Texture *const place = &texture;
    std::memcpy(image + 0x38, &place, sizeof place);
    return image;
}

/* The pixels of the header or the footer as the game gets them with the theme of now. */
std::vector<uint8_t> shownNow(bool isHeader) {
    Host &host = test::game.host;
    const int32_t look = lookOf(config.theme);
    for (int32_t i = 0; i < bannerCount; i++) {
        host.headers[i] = artwork::headers[i];
        host.footers[i] = artwork::footers[i];
    }
    host.shared->banner.there = static_cast<int32_t>(partsOf(look).banner);
    test::put(addresses::gfxCreateImage, createGameImage);
    const NumberedUrl url = isHeader ? headerUrl(look) : footerUrl(look);
    alignas(8) char string[0x80] = {};
    std::strcpy(string + 0xc, url.text());
    const uintptr_t tagged = reinterpret_cast<uintptr_t>(string) | 1U;
    std::vector<uint8_t> pixels;
    if (createImage(nullptr, nullptr, &tagged)) {
        for (size_t i = 0; i < size_t{texture.width} * texture.height; i++) {
            pixels.insert(pixels.end(), textureData + (i * 4), textureData + (i * 4) + 3);
        }
    }
    return pixels;
}

/* As in the guidelines for web pages: 1 for the same color, and 21 for black and white. */
double brightnessOf(const double (&color)[3]) {
    constexpr double weights[] = {0.2126, 0.7152, 0.0722};
    double sum = 0.0;
    for (int32_t i = 0; i < 3; i++) {
        const double part = color[i] / 255.0;
        sum += weights[i] * (part <= 0.04045 ? part / 12.92 : std::pow((part + 0.055) / 1.055, 2.4));
    }
    return sum;
}

double contrast(const double (&one)[3], const double (&other)[3]) {
    const double a = brightnessOf(one) + 0.05;
    const double b = brightnessOf(other) + 0.05;
    return std::max(a, b) / std::min(a, b);
}

double partOf(uint32_t color, int32_t part) {
    return (color >> static_cast<uint32_t>(16 - (part * 8))) & 0xFFU;
}

/* Of the text on the left end of a bar, where it is brightest, over a scene that is all white. render.cpp shows the scene
 * at 45 percent, and the panel and the bar over it with the opacity that they have at first. */
double worstContrast(const Accent &accent) {
    double behind[3];
    double text[3];
    for (int32_t i = 0; i < 3; i++) {
        const double panel = std::lerp(255.0 * 0.45, partOf(accent.background, i), layout::backgroundOpacity.initial / 100.0);
        behind[i] = std::lerp(panel, partOf(accent.left, i), layout::barOpacity.initial / 100.0);
        text[i] = partOf(accent.text, i);
    }
    return contrast(text, behind);
}

void openSettings() {
    test::openMenu();
    CHECK(test::choose("Settings"));
    CHECK(test::select("Theme"));
}

} // namespace

TEST(ourOwnLookIsTheDefault) {
    test::start();
    CHECK_EQUAL(config.theme.accent, leonidaPro);
    CHECK_EQUAL(std::string(accentNames[config.theme.accent]), "LeonidaPro");
    CHECK_EQUAL(config.theme.banner, static_cast<int32_t>(Banner::MapLines));
    openSettings();
    CHECK(test::shows(">LeonidaPro") && test::shows(">Map lines"));
}

/* The first theme was also saved for everyone who never chose one, so that is no choice. */
TEST(aSavedThemeStaysTheSame) {
    static constexpr struct {
        const char *saved;
        const char *name;
        uint32_t left;
    } themes[] = {
        {"accent=0\n", "LeonidaPro", 0xE8486F}, {"accent=1\n", "Ocean", 0x1E5BFF},  {"accent=2\n", "Crimson", 0xE8283C},
        {"accent=3\n", "Lime", 0x58C832},       {"accent=4\n", "Amber", 0xF5A01E},  {"accent=5\n", "Violet", 0x8A48F0},
        {"accent=6\n", "Stock", 0xE8705A},      {"accent=9\n", "LeonidaPro", 0xE8486F},
    };
    for (const auto &[saved, name, left] : themes) {
        test::start(saved);
        CHECK_EQUAL(std::string(accentNames[config.theme.accent]), name);
        CHECK_EQUAL(accentOf(config.theme).left, left);
    }
}

TEST(stockHasTheColorsFromBefore) {
    test::start("accent=6\n");
    const Accent &accent = accents[config.theme.accent];
    CHECK(accent.keepsCity);
    for (int32_t i = 0; i < coloredPartCount; i++) {
        const auto part = static_cast<ColoredPart>(i);
        const bool isLeft = part == ColoredPart::TitleBarLeft || part == ColoredPart::SelectionLeft || part == ColoredPart::ControlsLeft;
        const bool isRight = part == ColoredPart::TitleBarRight || part == ColoredPart::SelectionRight || part == ColoredPart::ControlsRight;
        const uint32_t expected = isLeft ? 0xE8705A : isRight ? 0x3A1A3C : part == ColoredPart::Background ? 0x0A0A0A : 0xFFFFFF;
        CHECK_EQUAL(colorOf(config.theme, part), expected);
    }
}

TEST(onlyStockShowsTheCityInItsOwnColors) {
    for (int32_t theme = 0; theme <= stock; theme++) {
        CHECK_EQUAL(accents[theme].keepsCity, theme == stock);
        CHECK(accents[theme].light != 0); /* so that every banner can take on its colors */
        test::start(("accent=" + std::to_string(theme) + "\nbanner_scene=2\n").c_str());
        const auto city = static_cast<int32_t>(Banner::City);
        CHECK_EQUAL(shownNow(true) == pixelsOf(artwork::headers[city]), theme == stock);
        CHECK_EQUAL(shownNow(false) == pixelsOf(artwork::footers[city]), theme == stock);
    }
}

TEST(theLoaderIsAskedForTheChosenBanner) {
    for (int32_t banner = 0; banner < bannerCount; banner++) {
        test::start(("banner_scene=" + std::to_string(banner) + "\n").c_str());
        test::frames(15); /* until it stays chosen */
        CHECK_EQUAL(test::game.host.shared->banner.wanted, banner);
    }
}

TEST(everyBannerGoesWithEveryTheme) {
    std::vector<std::vector<uint8_t>> all;
    for (int32_t theme = 0; theme <= stock; theme++) {
        for (int32_t banner = 0; banner < bannerCount; banner++) {
            test::start(("accent=" + std::to_string(theme) + "\nbanner_scene=" + std::to_string(banner) + "\n").c_str());
            CHECK_EQUAL(config.theme.accent, theme);
            CHECK_EQUAL(config.theme.banner, banner);
            CHECK(!shownNow(false).empty());
            all.push_back(shownNow(true));
        }
    }
    for (const std::vector<uint8_t> &one : all) {
        CHECK(!one.empty() && std::ranges::count(all, one) == 1);
    }
}

/* For the drawings of test_design.cpp: each picture in the colors of each theme, by the number in its URL. */
TEST(picturesOfTheBanners) {
    const char *const folder = std::getenv("MENU_PICTURES");
    for (int32_t i = 0; folder && i < bannerCount * (stock + 3); i++) {
        test::start((std::string(exampleThemes) + "accent=" + std::to_string(i % (stock + 3)) + "\nbanner_scene=" + std::to_string(i / (stock + 3)) + "\n").c_str());
        for (const bool isHeader : {true, false}) {
            const std::vector<uint8_t> pixels = shownNow(isHeader);
            const int32_t look = lookOf(config.theme);
            const std::string url = isHeader ? headerUrl(look).text() : footerUrl(look).text();
            std::ofstream file(std::string(folder) + url.substr(url.rfind('/')) + ".ppm", std::ios::binary);
            file << "P6 806 " << pixels.size() / 3 / 806 << " 255\n";
            file.write(reinterpret_cast<const char *>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
        }
    }
}

/* Of what the menu shows: the pixels of the letters, against those around them. */
TEST(theLetteringOnEveryBannerCanBeReadInEveryTheme) {
    static constexpr struct {
        Banner banner;
        bool isHeader;
        int32_t left, top, right, bottom;
    } boxes[] = {
        {Banner::MapLines, true, 26, 62, 436, 120},   {Banner::MapLines, true, 78, 128, 384, 158},   {Banner::MapLines, false, 276, 20, 530, 56},
        {Banner::Wetlands, true, 240, 18, 640, 84},   {Banner::Wetlands, true, 287, 90, 593, 120},   {Banner::Wetlands, false, 276, 20, 530, 56},
        {Banner::City, true, 212, 60, 612, 122},      {Banner::City, true, 259, 130, 566, 160},      {Banner::City, false, 276, 20, 530, 56},
    };
    for (const auto &box : boxes) {
        const auto banner = static_cast<int32_t>(box.banner);
        const std::vector<uint8_t> drawn = pixelsOf(box.isHeader ? artwork::headers[banner] : artwork::footers[banner]);
        for (int32_t theme = 0; accentNames[theme]; theme++) {
            test::start((std::string(exampleThemes) + "accent=" + std::to_string(theme) + "\nbanner_scene=" + std::to_string(banner) + "\n").c_str());
            const std::vector<uint8_t> shown = shownNow(box.isHeader);
            CHECK_EQUAL(shown.size(), drawn.size());
            double sums[2][3] = {};
            int32_t counts[2] = {};
            for (int32_t y = box.top; y < box.bottom; y++) {
                for (int32_t x = box.left; x < box.right; x++) {
                    const size_t at = static_cast<size_t>((y * 806) + x) * 3;
                    /* the letters are where the third share is large, else where it is bright */
                    const int32_t bright = box.banner != Banner::City ? drawn[at + 2] : (drawn[at] + drawn[at + 1] + drawn[at + 2]) / 3;
                    const int32_t side = bright > 200 ? 0 : 1;
                    counts[side]++;
                    for (size_t i = 0; i < 3; i++) {
                        sums[side][i] += shown[at + i];
                    }
                }
            }
            CHECK(counts[0] > 800 && counts[1] > 2000);
            for (int32_t i = 0; i < 3; i++) {
                sums[0][i] /= counts[0];
                sums[1][i] /= counts[1];
            }
            const double found = contrast(sums[0], sums[1]);
            if (found < 4.5) {
                std::printf("banner %d, box at %d, in theme %d: %.2f\n", banner, box.top, theme, found);
            }
            CHECK(found >= 4.5);
        }
    }
}

/* The small line has its middle below the one of the name, to half a pixel. Its two ends stop where the name does. */
TEST(theSmallLineIsInTheMiddleUnderTheName) {
    for (int32_t banner = 0; banner < bannerCount; banner++) {
        const std::vector<uint8_t> drawn = pixelsOf(artwork::headers[banner]);
        const auto letters = [&](int32_t top, int32_t bottom, int32_t left, int32_t right) {
            std::pair<int32_t, int32_t> found = {right, left};
            for (int32_t y = top; y < bottom; y++) {
                for (int32_t x = left; x < right; x++) {
                    const size_t at = static_cast<size_t>((y * 806) + x) * 3;
                    const int32_t bright = banner != 2 ? drawn[at + 2] : (drawn[at] + drawn[at + 1] + drawn[at + 2]) / 3;
                    if (bright > 185) {
                        found = {std::min(found.first, x), std::max(found.second, x)};
                    }
                }
            }
            return (found.first + found.second) * 0.5;
        };
        constexpr int32_t middles[] = {230, 440, 412};
        constexpr int32_t tops[] = {76, 36, 76};
        constexpr int32_t lines[] = {130, 91, 132};
        const int32_t middle = middles[banner];
        const double name = letters(tops[banner], tops[banner] + 39, middle - 200, middle + 200);
        const double line = letters(lines[banner], lines[banner] + 26, middle - 155, middle + 155);
        CHECK(std::abs(name - line) <= 1.0 && std::abs(name - middle) <= 1.5);
    }
}

TEST(aBannerIsChosenAndSaved) {
    test::start("accent=1\n");
    test::openMenu();
    CHECK(test::choose("Settings"));
    CHECK(test::select("Banner"));
    CHECK(test::shows(">Map lines") && !test::shows("From the theme"));
    test::press(buttons::padRight);
    CHECK(test::shows(">Wetlands"));
    test::press(buttons::padRight);
    CHECK(test::shows(">City"));
    CHECK_EQUAL(config.theme.accent, ocean);
    test::press(test::openCombo);
    CHECK(test::game.saved.find("banner_scene=2\n") != std::string::npos);
    const std::string saved = test::game.saved;
    test::start(saved.c_str());
    CHECK_EQUAL(config.theme.banner, 2);
    test::openMenu();
    CHECK(test::choose("Settings"));
    CHECK(test::select("Banner"));
    test::press(buttons::square);
    CHECK_EQUAL(config.theme.banner, 0);
}

/* The test builds 2 to 7 of 1.52.0 had up to eight banners, and saved them under another name. */
TEST(aSavedBannerOfAnotherVersionDoesNoHarm) {
    for (const char *const saved : {"", "banner=0\n", "banner=2\n", "banner=8\n", "banner=99999\n", "banner_scene=-1\n", "banner_scene=3\n", "banner_scene=x\n", "banner_scene=\n"}) {
        test::start(saved);
        CHECK_EQUAL(config.theme.banner, static_cast<int32_t>(Banner::MapLines));
        test::frames(15);
        CHECK(!shownNow(true).empty());
    }
}

TEST(allBannersHaveTheSameShape) {
    for (int32_t i = 0; i < bannerCount; i++) {
        CHECK_EQUAL(artwork::headers[i].width, 806);
        CHECK_EQUAL(artwork::headers[i].height, 218);
        CHECK_EQUAL(artwork::footers[i].width, 806);
        CHECK_EQUAL(artwork::footers[i].height, 76);
        CHECK(!pixelsOf(artwork::headers[i]).empty());
        CHECK(!pixelsOf(artwork::footers[i]).empty());
    }
}

TEST(aThemeIsChosenAndSaved) {
    test::start("accent=3\n");
    openSettings();
    test::press(buttons::padRight);
    CHECK_EQUAL(config.theme.accent, amber);
    test::press(buttons::padRight);
    test::press(buttons::padRight);
    CHECK_EQUAL(config.theme.accent, stock);
    CHECK(test::shows(">Stock"));
    test::press(test::openCombo);
    CHECK(test::game.saved.find("accent=6\n") != std::string::npos);
}

TEST(resettingTheThemeRowGivesOurLook) {
    test::start("accent=6\n");
    openSettings();
    test::press(buttons::square);
    CHECK_EQUAL(config.theme.accent, leonidaPro);
}

/* Own colors, which older versions could save, go over those of the theme. */
TEST(resetsKeepTheTheme) {
    test::start("accent=6\nbanner_scene=2\ncolor_background=#102030\nmenu_scale=140\n");
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::Background), 0x102030U);
    resetColorsAndFonts();
    CHECK_EQUAL(config.theme.accent, stock);
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::Background), 0x0A0A0AU);
    test::openMenu();
    CHECK(test::choose("Settings"));
    CHECK(test::choose("Layout"));
    CHECK(test::choose("Reset layout"));
    CHECK_EQUAL(config.theme.accent, stock);
    CHECK_EQUAL(config.theme.banner, 2);
    CHECK_EQUAL(config.theme.scale, 115);
}

/* Over a white scene in the present design, at both ends of each bar. A graphic part needs 3 to 1, and so does a greyed-out
 * row. */
TEST(theDetailsOfOurThemeCanBeSeen) {
    test::start("");
    const Theme &theme = config.theme;
    const ThemeDetails &details = detailsOf(theme);
    const auto part = [&](ColoredPart which) { return colorOf(theme, which); };
    const uint32_t panel = mixed(0x737373, part(ColoredPart::Background), static_cast<float>(details.sheetOpacity) * 0.01F);
    const auto over = [&](ColoredPart which, int32_t opacity) { return mixed(panel, part(which), static_cast<float>(opacity) * 0.01F); };
    for (const ColoredPart text : {ColoredPart::RowText, ColoredPart::ValueText, ColoredPart::HeadingText}) {
        CHECK(contrastOf(part(text), panel) >= readableText);
    }
    CHECK(contrastOf(details.disabled, panel) >= 3.0F);
    CHECK(contrastOf(details.offEdge, panel) >= 3.0F);
    for (const ColoredPart end : {ColoredPart::TitleBarLeft, ColoredPart::TitleBarRight}) {
        CHECK(contrastOf(part(ColoredPart::TitleText), over(end, details.titleOpacity)) >= readableText);
    }
    for (const ColoredPart end : {ColoredPart::SelectionLeft, ColoredPart::SelectionRight}) {
        CHECK(contrastOf(part(ColoredPart::RowText), over(end, details.selectionOpacity)) >= readableText);
        CHECK(contrastOf(details.disabledSelected, over(end, details.selectionOpacity)) >= 3.0F);
    }
    for (const ColoredPart end : {ColoredPart::ControlsLeft, ColoredPart::ControlsRight}) {
        CHECK(contrastOf(part(end), panel) >= 3.0F);
        CHECK(contrastOf(part(end), details.off) >= 3.0F); /* on and off without telling colors apart */
        CHECK(contrastOf(part(end), details.track) >= 3.0F);
    }
    const PreciseColors colors = preciseColorsOf(theme);
    for (const uint32_t text : {colors.title, colors.label, colors.value, colors.soft, colors.heading}) {
        CHECK(contrastOf(text, colors.card) >= readableText);
    }
    CHECK(contrastOf(colors.title, colors.selected) >= readableText && contrastOf(colors.disabled, colors.selected) >= 3.0F);
    CHECK(contrastOf(colors.off, colors.card) >= 3.0F && contrastOf(colors.knob, colors.off) >= 3.0F);
}

TEST(textsCanBeReadInEveryTheme) {
    for (int32_t i = 0; i <= stock; i++) {
        CHECK(worstContrast(accents[i]) >= 4.5);
    }
    CHECK(worstContrast(accents[leonidaPro]) >= worstContrast(accents[stock]));
}
