#include "check.hpp"
#include "fake_gfx.hpp"
#include "game.hpp"
#include "real_text.hpp"

#include "core/nav.hpp"
#include "core/panel.hpp"
#include "core/precise.hpp"
#include "core/row_objects.hpp"
#include "core/shared.hpp"
#include "core/view.hpp"
#include "ol/ol.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

/* The precise design: its lengths, its colors, and rows of different heights. Those of the present one are in test_panel. */

using namespace ol;

namespace {

constexpr float safeBottom = 2052.0F;

void usePrecise() {
    test::startWithoutHud("menu_design=1\n");
}

RowShape headingsAt(std::initializer_list<int32_t> rows) {
    RowShape shape;
    for (const int32_t row : rows) {
        shape.headings |= 1U << static_cast<uint32_t>(row);
    }
    return shape;
}

/* Two rows below each heading. */
constexpr Item items[] = {
    Section("One"),   Info("1", nullptr),  Info("2", nullptr),  Section("Two"),   Info("3", nullptr),  Info("4", nullptr),
    Section("Three"), Info("5", nullptr),  Info("6", nullptr),  Section("Four"),  Info("7", nullptr),  Info("8", nullptr),
    Section("Five"),  Info("9", nullptr),  Info("10", nullptr), Section("Six"),   Info("11", nullptr), Info("12", nullptr),
    Section("Seven"), Info("13", nullptr), Info("14", nullptr), Section("Eight"), Info("15", nullptr), Info("16", nullptr),
};
constexpr Page longPage = {.title = "Long", .items = items};

} // namespace

/* The picture that the player chose, with texts as large as in the present design. */
TEST(preciseLengths) {
    usePrecise();
    const Panel panel(config.theme, 15, headingsAt({6, 9, 12}));
    CHECK_EQUAL(panel.frame.width, 806.0F);
    CHECK_EQUAL(panel.header.height, 218.0F);
    CHECK_EQUAL(panel.firstRow.y - panel.frame.y, 292.0F);
    CHECK_EQUAL(panel.row(5).height, 56.0F);
    CHECK_EQUAL(panel.row(6).height, 54.0F);
    CHECK_EQUAL(panel.row(7).y - panel.row(6).y, 54.0F);
    CHECK_EQUAL(panel.row(14).bottom() - panel.firstRow.y, (12.0F * 56.0F) + (3.0F * 54.0F));
    CHECK_EQUAL(panel.frame.height, 292.0F + (12.0F * 56.0F) + (3.0F * 54.0F) + 108.0F);
    CHECK_EQUAL(panel.hints.y - panel.frame.bottom(), 12.0F);
    CHECK_EQUAL(panel.hints.height, 58.0F);
    CHECK_EQUAL(panel.letters(32.0F), 32);
    const Card card(config.theme, panel);
    CHECK_EQUAL(card.frame.width, 598.0F);
    CHECK_EQUAL(card.title.height, 68.0F);
    CHECK_EQUAL(panel.frame.x - card.frame.right(), 48.0F);
}

TEST(moreRowsFitInThePreciseDesign) {
    usePrecise();
    for (int32_t scale = layout::scale.min; scale <= layout::scale.max; scale += layout::scale.step) {
        config.theme.scale = scale;
        config.theme.design = static_cast<int32_t>(MenuDesign::Present);
        const int32_t before = Panel::fittingRows(config.theme);
        config.theme.design = static_cast<int32_t>(MenuDesign::Precise);
        const int32_t rows = Panel::fittingRows(config.theme);
        CHECK(rows >= before);
        CHECK(rows == mostRows || scale > 130);
        CHECK(Panel(config.theme, rows).frame.bottom() <= safeBottom);
    }
    CHECK_EQUAL(Panel::fittingRows(config.theme), 15);
}

TEST(thePlayersLayoutCounts) {
    usePrecise();
    config.theme.row = 80;
    CHECK(Panel(config.theme, 5).firstRow.height > 72.0F);
    config.theme.row = 44;
    CHECK(Panel(config.theme, 5).firstRow.height <= 44.0F);
    CHECK(Panel(config.theme, 5).letters(32.0F) < 32);
    config.theme.radius = 0;
    CHECK_EQUAL(Panel(config.theme, 5).radius, 0.0F);
    config.theme.showsHeader = false;
    CHECK_EQUAL(Panel(config.theme, 5).header.height, 0.0F);
    config.theme.showsFooter = false;
    CHECK_EQUAL(Panel(config.theme, 5).footer.height, 16.0F);
}

/* The panel must not move while it scrolls, whatever headings are in sight, and the selected row is always in it. */
TEST(aLongPageScrollsWithItsHeadings) {
    for (const char *const settings : {"menu_design=1\n", "menu_design=1\nmenu_scale=150\n", "menu_design=1\nmax_options=6\n"}) {
        test::startWithoutHud(settings);
        const int32_t visible = Panel::fittingRows(config.theme);
        Navigation navigation(longPage, visible, test::openCombo);
        navigation.open();
        static View view;
        float bottom = 0.0F;
        const auto look = [&](uint32_t button) {
            navigation.update({.held = button, .pressed = button});
            navigation.update({});
            publishView(navigation, config.theme);
            CHECK(copyView(view));
            const Panel panel(config.theme, view.rowCount, shapeOf(view.rows, view.rowCount, view.total));
            bottom = bottom == 0.0F ? panel.frame.bottom() : bottom;
            CHECK_EQUAL(panel.frame.bottom(), bottom);
            CHECK(panel.row(view.rowCount - 1).bottom() <= panel.footer.y);
            CHECK_EQUAL(std::count_if(view.rows, view.rows + view.rowCount, [](const ViewRow &row) { return row.selected; }), 1);
            for (int32_t i = 1; i < view.rowCount; i++) {
                CHECK_EQUAL(panel.row(i).y, panel.row(i - 1).bottom());
                CHECK_EQUAL(panel.isHeading(i), view.rows[i].section);
            }
        };
        for (int32_t i = 0; i < 40; i++) {
            look(buttons::padDown);
        }
        for (int32_t i = 0; i < 40; i++) {
            look(buttons::padUp);
        }
    }
}

TEST(preciseColorsFollowThePlayer) {
    usePrecise();
    CHECK_EQUAL(preciseColorsOf(config.theme).card, 0x17151DU);
    config.theme.colors[static_cast<int32_t>(ColoredPart::ControlsLeft)] = 0x000080;
    const uint32_t lighter = preciseColorsOf(config.theme).accent;
    CHECK((lighter & 0xFFU) > 0x80U && (lighter >> 16U) > 0x40U); /* a dark blue line could not be seen */
    config.theme.colors[static_cast<int32_t>(ColoredPart::RowText)] = 0x123456;
    CHECK_EQUAL(preciseColorsOf(config.theme).label, 0x123456U);
    config.theme.colors[static_cast<int32_t>(ColoredPart::Background)] = 0xFFFFFF;
    CHECK_EQUAL(preciseColorsOf(config.theme).background, 0xFFFFFFU);
    CHECK((preciseColorsOf(config.theme).selection & 0xFFU) < 0x90U); /* on white it gets darker instead */
    config.theme.barOpacity = 0;
    CHECK_EQUAL(preciseColorsOf(config.theme).selected, preciseColorsOf(config.theme).card);
    config.theme.backgroundOpacity = 0;
    CHECK_EQUAL(preciseColorsOf(config.theme).alpha, 0.0);
}

/* Each object goes back to the engine, and a new HUD gets new ones. */
TEST(thePreciseDesignLeavesNothingInTheHud) {
    const test::RealTexts texts(true);
    test::start("menu_design=1\n");
    test::openMenu();
    test::frames(3);
    CHECK(test::shows("Nothing is on"));
    const int32_t kept = fakeGfx.keptValues;
    test::frames(30);
    CHECK_EQUAL(fakeGfx.keptValues, kept); /* nothing new in a frame */
    CHECK_EQUAL(fakeGfx.movedValues, 0);
    FakeMovie next(FakeMovie::hudPath, 10);
    test::game.hud->replaceWith(&next); /* a save is loaded */
    test::frames(FakeMovie::readyRenders);
    if (!isMenuOpen()) {
        test::openMenu();
    }
    test::frames(3);
    CHECK(test::shows("Nothing is on"));
    CHECK_EQUAL(fakeGfx.keptValues, kept);
    CHECK_EQUAL(fakeGfx.movedValues, 0);
}

TEST(theDesignChangesWhileTheMenuIsOpen) {
    const test::RealTexts texts(true);
    test::start();
    test::openMenu();
    test::frames(3);
    const auto isLastLineSeen = [] {
        return std::ranges::any_of(fakeGfx.objects, [](const auto &each) {
            return each.second.isVisible && each.second.html.find("Nothing is on") != std::string::npos;
        });
    };
    CHECK(!isLastLineSeen());
    config.theme.design = static_cast<int32_t>(MenuDesign::Precise);
    test::frames(3);
    CHECK(isLastLineSeen());
    config.theme.design = static_cast<int32_t>(MenuDesign::Present);
    test::frames(3);
    CHECK(!isLastLineSeen());
    config.theme.design = static_cast<int32_t>(MenuDesign::Precise);
    config.theme.showsFooter = false;
    test::frames(3);
    CHECK(!isLastLineSeen());
}

/* On the console, no text of this design could be seen: their fields had a height of 0. The fake engine fails each test in which
 * that happens. */
TEST(aLineOfTextHasRoomForItsLetters) {
    const Box row = {.x = 10.0F, .y = 100.0F, .width = 300.0F, .height = 60.0F};
    const Box inRow = textLine(row, 40);
    CHECK_EQUAL(inRow.height, 60.0F);
    const Box around = textLine({.x = 10.0F, .y = 130.0F, .width = 300.0F}, 40);
    CHECK_EQUAL(around.height, 80.0F);
    CHECK_EQUAL(around.y, inRow.y);
    CHECK_EQUAL(around.x, 10.0F);
    CHECK_EQUAL(around.width, 300.0F);
}

TEST(theLogSaysOnceWhatBecameOfTheTexts) {
    const auto linesOf = [](const char *start) {
        int32_t lines = 0;
        for (const auto &line : test::game.host.shared->logLines) {
            lines += std::string(line).starts_with(start) ? 1 : 0;
        }
        return lines;
    };
    const auto change = [&](MenuDesign design) {
        for (auto &line : test::game.host.shared->logLines) {
            line[0] = '\0';
        }
        config.theme.design = static_cast<int32_t>(design);
        test::frames(3);
    };
    const test::RealTexts texts(true);
    test::start();
    test::openMenu();
    change(MenuDesign::Precise);
    CHECK_EQUAL(linesOf("look: design 1, title at "), 1);
    CHECK_EQUAL(linesOf("look: design 1, first row at "), 1);
    change(MenuDesign::Precise);
    CHECK_EQUAL(linesOf("look: "), 0);
    change(MenuDesign::Present);
    CHECK_EQUAL(linesOf("look: design 0, "), 2);
}
