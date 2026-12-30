#include "check.hpp"
#include "game.hpp"
#include "menu.hpp"

#include "core/own_look.hpp"
#include "core/store.hpp"

#include <cstring>
#include <string>

using namespace ol;

namespace {

const uint8_t picture[Picture::colors * 3 + 1] = {};

/* Starts with what the loader found, and then the settings. */
void startWith(int32_t themes, bool hasHeader, const std::string &settings = "") {
    Host &host = test::game.host;
    test::startWithoutHud();
    host.ownThemeCount = themes;
    for (int32_t i = 0; i < mostOwnThemes; i++) {
        host.ownThemes[i] = {.name = "Mine 1", .left = 0x111111U, .right = 0x222222U, .background = 0x333333U, .text = 0x444444U};
        host.ownThemes[i].name[5] = static_cast<char>('1' + i);
    }
    host.ownHeader = {};
    if (hasHeader) {
        host.ownHeader = {.data = picture, .size = sizeof picture, .width = 806, .height = 218};
    }
    std::memset(host.ownLookProblem, 0, sizeof host.ownLookProblem);
    startOwnLook();
    loadSettings(settings.data(), settings.size());
}

/* As the next tests expect it. */
void finish() {
    startWith(0, false);
}

std::string text() {
    char out[128];
    TextWriter writer(out);
    writeOwnLook(writer);
    return out;
}

} // namespace

TEST(anOwnThemeHasItsColorsAlsoInTheBanner) {
    startWith(2, false, "own_theme=2\naccent=1\n");
    CHECK_EQUAL(config.theme.own, 2);
    CHECK_EQUAL(std::string(ownThemeNames[0]) + ownThemeNames[1] + ownThemeNames[2], "NoneMine 1Mine 2");
    CHECK(!ownThemeNames[3]);
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::TitleBarLeft), 0x111111U);
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::SelectionRight), 0x222222U);
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::Background), 0x333333U);
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::RowText), 0x444444U);
    const LookParts look = partsOf(lookOf(config.theme));
    CHECK(look.accent == &accentOf(config.theme) && look.banner == Banner::MapLines && look.accent->light == 0x444445U && !look.hasOwnHeader);
    config.theme.colors[static_cast<int32_t>(ColoredPart::RowText)] = 0x55; /* a color of a part goes first */
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::RowText), 0x55U);
    config.theme.own = 0;
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::TitleBarLeft), accents[1].left);
    CHECK_EQUAL(text(), "2 themes");
    finish();
}

TEST(withoutTheFileTheMenuHasItsOwnLook) {
    startWith(0, false, "own_theme=2\nown_header=1\naccent=1\n");
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::TitleBarLeft), accents[1].left);
    CHECK_EQUAL(lookOf(config.theme), 1);
    CHECK(partsOf(1).accent == &accents[1]);
    CHECK_EQUAL(text(), "None found");
    std::strcpy(test::game.host.ownLookProblem, "themes.txt is too large");
    CHECK_EQUAL(text(), "themes.txt is too large");
    finish();
}

TEST(eachBannerAndThemeHasItsOwnNumber) {
    startWith(2, true, "own_theme=1\nbanner_scene=2\n");
    CHECK_EQUAL(config.theme.banner, 2);
    int32_t before = -1;
    for (const bool header : {false, true}) {
        config.theme.showsOwnHeader = header;
        for (int32_t banner = 0; banner < bannerCount; banner++) {
            config.theme.banner = banner;
            const int32_t themes = Names(accentNames).size();
            for (int32_t i = 0; i < themes + 2; i++) {
                config.theme.accent = i < themes ? i : 0;
                config.theme.own = i < themes ? 0 : i - themes + 1;
                const int32_t look = lookOf(config.theme);
                CHECK(look > before);
                before = look;
                const LookParts parts = partsOf(look);
                CHECK(parts.accent == &accentOf(config.theme) && static_cast<int32_t>(parts.banner) == banner && parts.hasOwnHeader == header);
            }
        }
    }
    for (const int32_t wrong : {-1, bannerCount, 1 << 30}) { /* as the first one */
        config.theme.banner = wrong;
        config.theme.own = config.theme.accent = 0;
        CHECK(partsOf(lookOf(config.theme)).banner == Banner::MapLines);
    }
    finish();
}

TEST(theOwnHeaderCanBeOff) {
    startWith(1, true);
    CHECK(config.theme.showsOwnHeader);
    const int32_t look = lookOf(config.theme);
    CHECK(partsOf(look).hasOwnHeader && partsOf(look).accent == &accents[0]);
    config.theme.own = 1;
    CHECK(partsOf(lookOf(config.theme)).hasOwnHeader && partsOf(lookOf(config.theme)).accent == &accentOf(config.theme));
    CHECK_EQUAL(text(), "1 theme, a header");
    config.theme.showsOwnHeader = false;
    CHECK(!partsOf(lookOf(config.theme)).hasOwnHeader);
    config.theme.own = 0;
    CHECK_EQUAL(lookOf(config.theme), 0);
    finish();
}

TEST(aNumberOfNoLookHasNoParts) {
    startWith(1, false);
    const int32_t own = Names(accentNames).size();
    CHECK(partsOf(own).accent);
    CHECK(partsOf(own + 200).accent && partsOf(own + 200).banner == Banner::City);
    for (const int32_t look : {-1, -100, own + 1, 99, 100 + own + 1, 199, bannerCount * 100, 4999, 5000, 5001, 9999, 10000, 10007, mostLooks - 1, mostLooks}) { /* there is no header of the player */
        CHECK(!partsOf(look).accent);
    }
    finish();
}
