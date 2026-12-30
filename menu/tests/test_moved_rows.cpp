#include "check.hpp"
#include "core/moved_rows.hpp"
#include "core/page_tree.hpp"
#include "core/row_id.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

#include <string>

using namespace ol;

namespace {

struct OldRow {
    const char *path;
    const char *label;
};

/* Where rows were in version 1.50. A hotkey, a pinned row or quick access may still have them there. */
constexpr OldRow oldRows[] = {
    {"player/fly_through_walls", "Fly through walls"},
    {"player/flying_speed", "Flying speed"},
    {"player/super_jump", "Super jump"},
    {"player/jump_height", "Jump height"},
    {"player/super_run", "Super run"},
    {"player/running_speed", "Running speed"},
    {"player/more_moves", "Moves"},
    {"player/special_powers/sink_to_the_sea_floor", "Sink to the sea floor"},
    {"player/special_powers/walk_under_water", "Walk under water"},
    {"vehicles/drive_to_the_waypoint", "Drive to the waypoint"},
    {"vehicles/drive_to_the_waypoint/drive_me_there", "Drive me there"},
    {"vehicles/drive_to_the_waypoint/stop", "Stop"},
    {"vehicles/drive_to_the_waypoint/speed", "Speed"},
    {"vehicles/boost_with_l3", "Boost with L3"},
    {"vehicles/boost_power", "Boost power"},
    {"vehicles/stronger_engine", "Stronger engine"},
    {"vehicles/engine_power", "Engine power"},
    {"vehicles/jump_with_r3", "Jump with R3"},
    {"vehicles/drive_through_other_vehicles", "Drive through other vehicles"},
    {"vehicles/stop_at_once", "Stop at once"},
    {"vehicles/show_the_speed", "Show the speed"},
    {"vehicles/speed_in", "Speed in"},
    {"vehicles/fly_a_ufo", "Fly a UFO"},
    {"vehicles/leave_the_ufo", "Leave the UFO"},
    {"vehicles/how_the_ufo_looks", "UFO"},
    {"people/call_a_bodyguard", "Call a bodyguard"},
    {"people/bodyguards_cannot_be_hurt", "Bodyguards cannot be hurt"},
    {"people/bodyguards_on_the_map", "Bodyguards on the map"},
    {"people/colour_on_the_map", "Colour on the map"},
    {"people/send_all_bodyguards_away", "Send all bodyguards away"},
    {"people/bodyguards_drive_behind_me", "Bodyguards drive behind me"},
    {"people/convoy_car", "Convoy car"},
    {"people/hunting_for_bret", "Hunting for Bret"},
    {"people/hunting_for_bret/deck", "Deck"},
    {"people/hunting_for_bret/the_whole_deck", "The whole deck"},
    {"people/hunting_for_bret/only_the_first", "Only the first"},
    {"people/hunting_for_bret/only_the_second", "Only the second"},
    {"people/hunting_for_bret/only_the_third", "Only the third"},
    {"people/hunting_for_bret/remove_the_living_ones", "Remove the living ones"},
    {"people/hunting_for_bret/go_to_bret", "Go to Bret"},
    {"quick_wheel", "Quick wheel"},
    {"quick_wheel/hold_to_open", "Hold to open"},
    {"quick_wheel/arrange_the_wheel", "Arrange the wheel"},
};

} // namespace

TEST(rowsOfAnOlderVersionAreFoundWhereTheyAreNow) {
    test::start();
    test::frame();
    for (const OldRow &old : oldRows) {
        const RowPath path = currentPathOf(RowPath(old.path));
        const OpenedRow now = openRow(path);
        const std::string label = now ? now.item->label() : std::string("nothing for ") + old.path;
        CHECK_EQUAL(label, old.label);
    }
}

/* The first one stood below another row until test builds of 1.52.0. The other one is gone, and leads nowhere else. */
TEST(theRowsOfTheStoredCopyBecameOne) {
    test::start();
    test::frame();
    const OpenedRow one = openRow(currentPathOf(RowPath("about/update_stored_copy")));
    CHECK_EQUAL(one ? one.item->label() : "nothing", "Stored copy");
    CHECK(!openRow(currentPathOf(RowPath("about/keep_a_file_for_autoloaders"))));
}
