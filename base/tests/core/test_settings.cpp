#include "check.hpp"
#include "game.hpp"
#include "menu.hpp"

#include "core/controls.hpp"
#include "core/shared.hpp"
#include "core/store.hpp"

#include <algorithm>
#include <optional>
#include <random>
#include <string>
#include <vector>

using namespace ol;

namespace {

void load(std::string_view text) {
    loadSettings(text.data(), text.size());
}

std::optional<std::string> changes() {
    static char text[SharedBlock::settingsCapacity];
    if (!haveSettingsChanged()) {
        return std::nullopt;
    }
    TextWriter writer(text);
    return std::string(text, writeSettings(writer));
}

} // namespace

TEST(startsWithInitialValues) {
    test::startWithoutHud();
    test::flag = false;
    test::speed = 9;
    loadSettings(nullptr, 0);
    CHECK(test::flag);
    CHECK_EQUAL(test::speed, 3);
    CHECK_EQUAL(test::size, 1.0F);
    CHECK_EQUAL(test::color, 1);
    CHECK_EQUAL(config.theme.scale, 115);
}

TEST(readsWhatItWrote) {
    test::startWithoutHud();
    load("");
    CHECK(!changes());

    test::flag = false;
    test::size = 1.75F;
    test::color = 2;
    const std::string text = changes().value_or("");
    CHECK(text.find("flag=0\n") != std::string::npos);
    CHECK(!changes());

    load("");
    CHECK(test::flag);
    load(text);
    CHECK(!test::flag);
    CHECK_EQUAL(test::size, 1.75F);
    CHECK_EQUAL(test::color, 2);
}

TEST(ignoresWhatItDoesNotUnderstand) {
    test::startWithoutHud();
    load("# note\n\nunknown=5\nspeed\n speed = 7 \r\nflag=yes\ncolor=9\nsize=big\n");
    CHECK_EQUAL(test::speed, 7);
    CHECK(test::flag);
    CHECK_EQUAL(test::color, 1);
    CHECK_EQUAL(test::size, 1.0F);
}

TEST(bringsValuesIntoRange) {
    test::startWithoutHud();
    load("max_options=999\naccent=-4\nmenu_scale=1\nanchor=77\nopen_left=6\nsize=9.5\nspeed=99999999999\n");
    CHECK_EQUAL(config.theme.rows, mostRows);
    CHECK_EQUAL(config.theme.accent, 0);
    CHECK_EQUAL(config.theme.scale, 80);
    CHECK_EQUAL(config.theme.anchor, static_cast<int32_t>(Anchor::Right));
    CHECK_EQUAL(openComboButtons(), buttons::l3 | buttons::r3);
    CHECK_EQUAL(test::size, 2.0F);
    CHECK_EQUAL(test::speed, 10);
}

TEST(theLastLineNeedsNoEnd) {
    test::startWithoutHud();
    load("speed=8");
    CHECK_EQUAL(test::speed, 8);
}

TEST(keepsNumbers) {
    test::startWithoutHud();
    load("numbers=00000a0000003_____\n");
    CHECK_EQUAL(test::numbers[0], 10U);
    CHECK_EQUAL(test::numbers[1], 0U);
    CHECK_EQUAL(test::numbers[2], 0xffffffffU);
    CHECK_EQUAL(test::numbers[3], 0U);

    test::numbers[2] = 0x12345678;
    const std::string text = changes().value_or("");
    CHECK(text.find("numbers=00000a0000000id5pU\n") != std::string::npos);
    load("");
    CHECK_EQUAL(test::numbers[0], 0U);
    load(text);
    CHECK_EQUAL(test::numbers[2], 0x12345678U);
}

TEST(stopsAtWhatIsNotANumber) {
    test::startWithoutHud();
    load("numbers=000001?00002000003\n");
    CHECK_EQUAL(test::numbers[0], 1U);
    CHECK_EQUAL(test::numbers[1], 0U);
    CHECK_EQUAL(test::numbers[2], 0U);

    load("numbers=00000100000");
    CHECK_EQUAL(test::numbers[0], 1U);
    CHECK_EQUAL(test::numbers[1], 0U);

    load("numbers=000001000002000003000004000005\n"); /* more than there is room for */
    CHECK_EQUAL(test::numbers[3], 4U);
}

TEST(keepsColors) {
    test::startWithoutHud();
    uint32_t (&colors)[coloredPartCount] = config.theme.colors;
    load("color_titles=#1aB2c3\ncolor_values=#12345\ncolor_icons=none\ncolor_options=#00000g\n");
    CHECK_EQUAL(colors[static_cast<int32_t>(ColoredPart::TitleText)], 0x1AB2C3U);
    CHECK_EQUAL(colors[static_cast<int32_t>(ColoredPart::ValueText)], noColor);
    CHECK_EQUAL(colors[static_cast<int32_t>(ColoredPart::Icons)], noColor);
    CHECK_EQUAL(colors[static_cast<int32_t>(ColoredPart::RowText)], noColor);

    colors[static_cast<int32_t>(ColoredPart::Background)] = 0x00000F;
    const std::string text = changes().value_or("");
    CHECK(text.find("color_titles=#1AB2C3\n") != std::string::npos);
    CHECK(text.find("color_background=#00000F\n") != std::string::npos);
    CHECK(text.find("color_values=none\n") != std::string::npos);
    load("");
    CHECK_EQUAL(colors[static_cast<int32_t>(ColoredPart::Background)], noColor);
    load(text);
    CHECK_EQUAL(colors[static_cast<int32_t>(ColoredPart::Background)], 0x00000FU);
}

TEST(aPartHasItsOwnColorOrTheOneOfTheTheme) {
    test::startWithoutHud();
    config.theme.accent = 1;
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::SelectionLeft), accents[1].left);
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::ControlsRight), accents[1].right);
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::Background), 0x0A0A0AU);
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::RowText), 0xFFFFFFU);

    config.theme.colors[static_cast<int32_t>(ColoredPart::SelectionLeft)] = 0;
    config.theme.barOpacity = 80;
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::SelectionLeft), 0U);
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::TitleBarLeft), accents[1].left);

    resetLayout(); /* leaves the colors alone */
    CHECK_EQUAL(config.theme.accent, 1);
    CHECK_EQUAL(config.theme.barOpacity, 80);
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::SelectionLeft), 0U);
    resetColorsAndFonts();
    CHECK_EQUAL(colorOf(config.theme, ColoredPart::SelectionLeft), accents[1].left);
    CHECK_EQUAL(config.theme.barOpacity, 35);
}

/* --- Lists of numbers that share a room ------------------------------------------------------ */

namespace {

constexpr int32_t mostLists = 20;
constexpr int32_t longestList = 30;
constexpr int32_t roomSize = 200;
uint32_t listRoom[roomSize];
uint16_t listSizes[mostLists];
constexpr NumberLists lists(listRoom, listSizes, longestList);

std::vector<uint32_t> listAt(int32_t list) {
    const List<const uint32_t> numbers = lists.at(list);
    return {numbers.begin(), numbers.end()};
}

} // namespace

/* Compared with lists that each have their own memory, through all kinds of changes and with a full room. */
TEST(numberListsKeepTheOthersAsTheyAre) {
    std::vector<std::vector<uint32_t>> wanted(mostLists);
    std::mt19937 random(7);
    int32_t refused = 0;
    for (int32_t list = 0; list < mostLists; list++) {
        lists.clear(list);
    }
    for (int32_t step = 0; step < 5000; step++) {
        const auto list = static_cast<int32_t>(random() % mostLists);
        std::vector<uint32_t> next(random() % (longestList + 1));
        std::ranges::generate(next, [&random] { return random() % 3 == 0 ? 0U : static_cast<uint32_t>(random()); });
        const bool isSet = lists.set(list, {next.data(), static_cast<int32_t>(next.size())});
        while (!next.empty() && next.back() == 0) {
            next.pop_back();
        }
        size_t others = 0;
        for (int32_t i = 0; i < mostLists; i++) {
            others += i == list ? 0 : wanted[i].size();
        }
        CHECK_EQUAL(isSet, others + next.size() <= roomSize);
        if (isSet) {
            wanted[list] = next;
        }
        refused += isSet ? 0 : 1;
        for (int32_t i = 0; i < mostLists; i++) {
            CHECK(listAt(i) == wanted[i]);
        }
    }
    CHECK(refused > 100);
    const std::vector<uint32_t> tooLong(longestList + 1, 1);
    lists.clear(3);
    CHECK(!lists.set(3, {tooLong.data(), longestList + 1}));
}

TEST(aNumberListLooksLikeAnArrayInTheFile) {
    static uint32_t array[longestList];
    const Setting asArray("a", array);
    const Setting asList("a", lists, 4);
    lists.clear(4);
    CHECK(asList.isNormal());
    for (const std::string text : {"", "00000a", "00000a00000k", "000000", "00000a000000", "000000-_____00000k", "00000a00", "00000a!0000k00000k",
                                   "____________"}) {
        for (const Setting *setting : {&asArray, &asList}) {
            setting->read(text.data(), text.size());
        }
        char written[2][300];
        TextWriter first(written[0]);
        TextWriter second(written[1]);
        asArray.write(first);
        asList.write(second);
        CHECK_EQUAL(std::string(written[1]), std::string(written[0]));
        CHECK_EQUAL(asList.isNormal(), asArray.isNormal());
        for (int32_t i = 0; i < longestList; i++) {
            CHECK_EQUAL(i < lists.at(4).size() ? lists.at(4)[i] : 0, array[i]);
        }
    }
    asList.reset();
    CHECK(asList.isNormal());
}
