#include "check.hpp"
#include "game.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <string>
#include <vector>

using namespace ol;

namespace {

void openLayout() {
    test::openMenu();
    CHECK(test::choose("Settings"));
    CHECK(test::choose("Layout"));
}

} // namespace

TEST(layoutChangesApplyAndSave) {
    test::start();
    openLayout();
    CHECK(test::select("Menu scale"));
    test::press(buttons::padRight);
    CHECK_EQUAL(config.theme.scale, 120);
    CHECK(test::shows(">120%<"));
    CHECK(test::shows(">Position<"));
    CHECK(test::shows(">1/17<"));
    test::press(test::openCombo);
    CHECK(test::game.saved.find("menu_scale=120\n") != std::string::npos);
}

TEST(resetLayoutRestoresIt) {
    test::start("menu_scale=140\nanchor=2\n");
    openLayout();
    CHECK(test::choose("Reset layout"));
    CHECK_EQUAL(config.theme.scale, 115);
    CHECK_EQUAL(config.theme.anchor, static_cast<int32_t>(Anchor::Right));
}

/* --- Start with everything off ------------------------------------------------------------------- */

namespace {

/* Every switch of every feature, saved as on. */
std::string everythingOn(const char *first) {
    std::string text = first;
    for (const Feature *const feature : menuDefinition.features) {
        for (const Setting &setting : feature->settings) {
            if (setting.toggle() && std::string(setting.key()) != "start_all_off") {
                text += std::string(setting.key()) + "=1\n";
            }
        }
    }
    return text;
}

bool isOn(const std::string &key) {
    for (const Feature *const feature : menuDefinition.features) {
        for (const Setting &setting : feature->settings) {
            if (setting.key() == key) {
                return *setting.toggle();
            }
        }
    }
    CHECK(false);
    return false;
}

} // namespace

TEST(switchesThatChangeTheGameStartOff) {
    const std::string saved = everythingOn("start_all_off=1\nplayer_run_speed=45\nweapon_explosion=1\n");
    test::start(saved.c_str());
    test::frame();
    CHECK(isOn("start_all_off"));
    for (const char *const key :
         {"player_god", "player_invisible", "player_super_jump", "player_super_run", "player_world_ignores",
          "player_police_ignores", "player_no_crimes", "vehicle_trackers", "vehicle_keeps_new_tracker", "fitness_keeps_relationship", "weapon_ammo", "vehicle_fuel", "vehicle_passes", "world_clock_stands",
          "world_clock_races", "world_master_key", "fitness_keeps_training", "fitness_no_breaks",
          "fitness_keeps_profile",
          "moves_air_dash", "moves_wingsuit", "aimbot", "silent_aim", "no_recoil", "esp", "snowy_ground", "people_safe_guards",
          "radio_on_foot"}) {
        CHECK(!isOn(key));
    }
    for (const char *const key :
         {"sixty_fps", "first_person_on_foot", "first_person_in_vehicles", "no_crash_camera", "overlay", "fps",
          "fitness_keeps_body", "vehicle_enters_new", "world_keep_weather", "aimbot_police", "aimbot_only_seen"}) {
        CHECK(isOn(key));
    }
    CHECK(test::game.help.find("Everything is off") == std::string::npos);
    test::openMenu();
    test::press(test::openCombo);
    CHECK(test::game.saved.find("player_run_speed=45") != std::string::npos);
    CHECK(test::game.saved.find("weapon_explosion=1\n") == std::string::npos);
}

/* A new switch has to be in the list of main.cpp, or here when it does not change the game. */
TEST(noOtherSwitchStaysOn) {
    test::start(everythingOn("start_all_off=1\n").c_str());
    test::frame();
    const std::vector<std::string> looks = {
        "start_all_off", "quick_access_started", "sixty_fps", "first_person_on_foot", "first_person_in_vehicles", "no_crash_camera",
        "free_cam_inverted", "fps", "frame_time", "fps_lows", "fps_graph", "cpu_temperature", "gpu_temperature",
        "fan_speed", "police_status", "overlay_position", "overlay_time", "overlay_nearby",
        "no_vignette", "no_dark_edges", "no_lens_flare", "no_bloom", "no_motion_blur", "no_depth_of_field",
        "hud_always", "area_names",
        /* whether the menu only shows it or gives it */
        "clothes_shown_first",
        /* what the ESP shows; its main switch goes off */
        "esp_people", "esp_skeletons", "esp_heads", "esp_health", "esp_distance", "esp_lines", "esp_animals",
        "esp_dead", "esp_in_vehicles", "esp_vehicles", "esp_vehicle_names", "esp_vehicle_distance",
        "esp_vehicle_riders", "esp_only_seen", "esp_dim_hidden"};
    for (const Feature *const feature : menuDefinition.features) {
        for (const Setting &setting : feature->settings) {
            const bool stays = setting.toggle() && *setting.toggle() && !setting.isOnAtFirst();
            if (stays && std::ranges::find(looks, std::string(setting.key())) == looks.end()) {
                CHECK_EQUAL(std::string(setting.key()), "off");
            }
        }
    }
}

TEST(noFrameSeesASwitchThatStartsOff) {
    using Invincible = test::Recorded<natives::entityInvincible>;
    test::start("start_all_off=1\nplayer_god=1\n");
    Invincible::use();
    test::frames(40);
    CHECK_EQUAL(Invincible::count, 0);
}

TEST(switchesComeBackByDefault) {
    test::start(everythingOn("").c_str()); /* an old file, without the switch */
    test::frame();
    CHECK(!isOn("start_all_off"));
    CHECK(isOn("player_god"));
    CHECK(isOn("radio_on_foot"));
    CHECK(isOn("sixty_fps"));
}

TEST(startingWithEverythingOffIsARowAndIsSaved) {
    test::start();
    test::openMenu();
    CHECK(test::choose("Settings"));
    CHECK(test::choose("Start with everything off"));
    test::press(test::openCombo);
    CHECK(test::game.saved.find("start_all_off=1\n") != std::string::npos);
}
