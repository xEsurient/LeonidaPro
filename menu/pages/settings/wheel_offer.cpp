#include "settings/wheel_offer.hpp"

#include "player/moves.hpp"

using namespace ol;

namespace {

/* --- Rows to tick ------------------------------------------------------------------------------ */

constexpr const char *const forPlayer[] = {
    "player/god_mode", "player/heal_and_refill_armour", "player/never_wanted", "player/police_ignore_me", "player/invisible",
    "player/endless_stamina", "player/endless_focus", "player/more_moves/super_run", "player/more_moves/super_jump",
    "player/more_moves/fly_through_walls", "player/more_moves/drop_from_the_sky",
};
constexpr const char *const forWeapons[] = {
    "weapons/endless_ammo", "weapons/never_reload", "weapons/fill_up_all_ammo", "weapons/bullets/one_shot_kill", "weapons/explosive_shots",
    "weapons/bullets/rapid_fire", "weapons/give_all_guns", "weapons/give_a_parachute", "weapons/aimbot_and_recoil/aimbot",
    "weapons/no_recoil", "weapons/esp_and_skeletons/esp", "weapons/slow_motion_while_aiming",
};
constexpr const char *const forVehicles[] = {
    "vehicles/repair_wash_and_refuel", "vehicles/turn_it_upright", "vehicles/unbreakable", "vehicles/bring_my_last_vehicle",
    "vehicles/recover_last_spawn", "vehicles/driving/boost_with_l3", "vehicles/driving/manual_gears",
    "vehicles/drive_to_the_waypoint/drive_me_there", "vehicles/drive_to_the_waypoint/get_a_driver",
    "vehicles/get_a_vehicle", "vehicles/garage",
};
constexpr const char *const forTeleport[] = {
    "teleport/to_the_waypoint", "teleport/back_to_where_i_was", "teleport/to_my_last_vehicle", "teleport/25_m_ahead", "teleport/50_m_up",
    "teleport/my_places",
};
constexpr const char *const forWorld[] = {
    "world/weather", "world/natural_weather", "world/time_of_day", "world/slow_motion", "world/world_effects/fireworks", "chaos/explosion_15_m_ahead",
    "camera/free_top_down_and_orbit_camera/free_cam", "radio/next_song", "radio/next_station", "radio/radio_off", "quick_access",
};

constexpr WheelGroup allGroups[] = {
    {.name = "Player", .paths = forPlayer},     {.name = "Weapons", .paths = forWeapons},           {.name = "Vehicles", .paths = forVehicles},
    {.name = "Teleport", .paths = forTeleport}, {.name = "World, camera and radio", .paths = forWorld},
};

/* --- Ready-made wheels, clockwise from the top --------------------------------------------------- */

constexpr const char *const driving[] = {
    "vehicles/repair_wash_and_refuel", "vehicles/driving/boost_with_l3", "vehicles/turn_it_upright", "vehicles/driving/manual_gears",
    "vehicles/drive_to_the_waypoint/drive_me_there", "vehicles/bring_my_last_vehicle", "radio/next_station", "player/never_wanted",
};
constexpr const char *const fighting[] = {
    "player/god_mode", "weapons/endless_ammo", "weapons/aimbot_and_recoil/aimbot", "weapons/esp_and_skeletons/esp",
    "weapons/slow_motion_while_aiming", "weapons/bullets/one_shot_kill", "player/never_wanted", "player/heal_and_refill_armour",
};
constexpr const char *const gettingAround[] = {
    "teleport/to_the_waypoint", "teleport/50_m_up", "player/more_moves/super_run", "player/more_moves/super_jump",
    "teleport/back_to_where_i_was", "teleport/to_my_last_vehicle", "player/more_moves/fly_through_walls", "teleport/25_m_ahead",
};
constexpr const char *const pictures[] = {
    "camera/free_top_down_and_orbit_camera/free_cam", "world/weather", "world/time_of_day", "world/slow_motion",
    "player/invisible", "player/police_ignore_me", "radio/next_song", "teleport/back_to_where_i_was",
};

constexpr WheelSet allSets[] = {
    {.name = "Driving", .about = "Repair, boost, upright, manual gears, drive me there, last vehicle, next station, never wanted.", .paths = driving},
    {.name = "Fighting", .about = "God mode, endless ammo, aimbot, ESP, slow motion, one shot kill, never wanted, heal.", .paths = fighting},
    {.name = "Getting around", .about = "Waypoint, up, super run, super jump, back, last vehicle, fly through walls, ahead.", .paths = gettingAround},
    {.name = "Photos and videos", .about = "Free cam, weather, time, slow motion, invisible, no police, next song, back.", .paths = pictures},
};

/* --- Slow motion while it is open ---------------------------------------------------------------- */

constexpr float speeds[] = {1.0F, 0.5F, 0.25F, 0.1F}; /* as in slowNames */
float speed = 1.0F;

int32_t shownStyle; /* of the notification */

/* The player sees what they choose. */
void showChosenStyle() {
    if (isMenuOpen() && shownStyle != config.theme.notice) {
        showSwitched("This is how it looks", true, icons::eye);
    }
    shownStyle = config.theme.notice;
}

/* In a few frames and not at once, as when the game does it for its own wheels. */
void frame() {
    constexpr float step = 0.17F;
    const float wanted = isQuickWheelOpen() ? speeds[wheelOffer::slowness] : 1.0F;
    speed = speed > wanted ? clamp(speed - step, wanted, 1.0F) : clamp(speed + step, 0.0F, wanted);
    if (speed < 1.0F) {
        moves::slowFor(speed);
    }
    showChosenStyle();
}

void forget() {
    speed = 1.0F;
}

constexpr Item rows[] = {
    Choice("Slow motion while it is open", wheelOffer::slowness, wheelOffer::slowNames)
        .needs(needs<menu::natives::timeScale>)
        .about("The game slows down while you choose, as with its own wheels. x0.1 is almost standing still."),
};

constexpr Setting settings[] = {
    {"quick_wheel_slowness", wheelOffer::slowness, wheelOffer::slowNames, 3},
};

constexpr Events events = {.playEnded = forget};

} // namespace

namespace wheelOffer {

int32_t slowness;
const char *const slowNames[] = {"Off", "x0.5", "x0.25", "x0.1", nullptr};
static_assert(count(slowNames) == count(speeds) + 1);

constexpr List<const WheelGroup> groups = allGroups;
constexpr List<const WheelSet> sets = allSets;

const Feature feature = {
    .settings = settings,
    .init =
        [] {
            forget();
            shownStyle = config.theme.notice;
            offerForWheel({.groups = allGroups, .sets = allSets, .more = rows});
        },
    .frame = frame,
    .events = &events,
    .stop = forget,
    .switches = Switches::Stay,
};

} // namespace wheelOffer
