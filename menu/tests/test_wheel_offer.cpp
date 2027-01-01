#include "check.hpp"
#include "fake_gfx.hpp"
#include "game.hpp"
#include "settings/wheel_offer.hpp"

#include "core/moved_rows.hpp"
#include "core/page_tree.hpp"
#include "core/row_id.hpp"
#include "core/shortcuts.hpp"
#include "core/wheel.hpp"
#include "ol/ol.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <string>

using namespace ol;

/* What the quick wheel offers. */

namespace {

void checkRow(const char *path) {
    const OpenedRow row = openRow(RowPath(path));
    CHECK(row);
    if (!row) {
        std::printf("    not there: %s\n", path);
        return;
    }
    CHECK(row.on.isSteady);
    CHECK(isUsedAtOnce(*row.item));
    CHECK(currentPathOf(RowPath(path)) == RowPath(path));
}

} // namespace

TEST(everyRowThatTheWheelOffersIsInTheMenu) {
    test::start();
    int32_t rows = 0;
    for (const WheelGroup &group : wheelOffer::groups) {
        for (const char *path : group.paths) {
            checkRow(path);
            rows++;
        }
    }
    CHECK(rows <= WheelOffer::mostRows);
    CHECK(wheelOffer::groups.size() <= WheelOffer::mostGroups);
    CHECK(wheelOffer::sets.size() <= WheelOffer::mostSets);
    for (const WheelSet &set : wheelOffer::sets) {
        CHECK_EQUAL(set.paths.size(), 8);
        for (const char *path : set.paths) {
            checkRow(path);
        }
    }
}

namespace {

float gameSpeed;
int32_t health;

void begin(const char *settings) {
    test::start(settings);
    gameSpeed = 1.0F;
    health = 200;
    test::put(menu::natives::timeScale, +[](NativeContext *context) { gameSpeed = context->args[0].f; });
    test::put(natives::entityHealth, +[](NativeContext *context) { context->result[0].i = health; });
    test::frames(3);
}

void openWheel() {
    test::frame(buttons::r3);
    test::frame(buttons::r3 | buttons::padLeft);
    CHECK(isQuickWheelOpen());
}

} // namespace

TEST(theGameIsSlowWhileTheWheelIsOpen) {
    begin("quick_wheel_rows=player/god_mode\n");
    CHECK_EQUAL(gameSpeed, 1.0F);
    openWheel();
    CHECK(gameSpeed > 0.5F && gameSpeed < 1.0F); /* not at once */
    for (int32_t i = 0; i < 10; i++) {
        test::frame(buttons::padLeft);
    }
    CHECK_EQUAL(gameSpeed, 0.1F);
    test::frames(10);
    CHECK(!isQuickWheelOpen());
    CHECK_EQUAL(gameSpeed, 1.0F);
}

TEST(slowMotionOfTheWheelCanBeOff) {
    begin("quick_wheel_rows=player/god_mode\nquick_wheel_slowness=0\n");
    openWheel();
    for (int32_t i = 0; i < 10; i++) {
        test::frame(buttons::padLeft);
    }
    CHECK_EQUAL(gameSpeed, 1.0F);
}

TEST(everythingOffShowsTheCard) {
    begin("");
    test::openMenu();
    CHECK(test::choose("Turn everything off"));
    test::game.clock += 400'000;
    test::frames(3);
    CHECK(test::shows(">Everything<"));
    CHECK(test::shows(">Off<"));
}

/* For who changes the lists above: MENU_PATHS=1 build/tests/menu writes every row that could be offered. */
TEST(pathsOfTheRows) {
    if (!std::getenv("MENU_PATHS")) {
        return;
    }
    test::start();
    const std::function<void(const Page &, const std::string &, int32_t)> visit = [&](const Page &page, const std::string &path, int32_t depth) {
        for (const Item &item : page.items) {
            if (item.kind() == ItemKind::Section) {
                continue;
            }
            char id[rowIdCapacity];
            TextWriter out(id);
            writeRowId(out, page, item);
            if (isUsedAtOnce(item)) {
                std::printf("PATH %s%s\n", path.c_str(), id);
            }
            if (item.kind() == ItemKind::Submenu && hasSameRows(item.page()) && depth < 3) {
                visit(item.page(), path + id + "/", depth + 1);
            }
        }
    };
    visit(menuDefinition.firstPage, "", 0);
}
