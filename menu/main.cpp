#include "about/about.hpp"
#include "camera/camera.hpp"
#include "chaos/chaos.hpp"
#include "clothes/clothes.hpp"
#include "common/common.hpp"
#include "common/double.hpp"
#include "common/second_press.hpp"
#include "fitness/fitness.hpp"
#include "items/ground.hpp"
#include "items/item_model.hpp"
#include "items/items.hpp"
#include "misc/frame_rate.hpp"
#include "misc/minimap_shape.hpp"
#include "misc/misc.hpp"
#include "misc/resolution.hpp"
#include "misc/screen_effects.hpp"
#include "missions/missions.hpp"
#include "money/money.hpp"
#include "people/hunting.hpp"
#include "people/people.hpp"
#include "player/player.hpp"
#include "radio/radio_options.hpp"
#include "radio/radio_page.hpp"
#include "settings/settings.hpp"
#include "settings/wheel_offer.hpp"
#include "teleport/collectibles.hpp"
#include "teleport/teleport.hpp"
#include "teleport/unlock.hpp"
#include "vehicle/driving_extras.hpp"
#include "vehicle/garage.hpp"
#include "vehicle/handling.hpp"
#include "vehicle/fetch.hpp"
#include "vehicle/own_for_good.hpp"
#include "vehicle/owned_page.hpp"
#include "vehicle/parked_doors.hpp"
#include "vehicle/plate.hpp"
#include "vehicle/speedometer.hpp"
#include "vehicle/stance.hpp"
#include "vehicle/vehicle.hpp"
#include "weapons/bullets.hpp"
#include "weapons/drop.hpp"
#include "weapons/esp.hpp"
#include "weapons/loadouts.hpp"
#include "weapons/ranges.hpp"
#include "weapons/recoil.hpp"
#include "weapons/row_weapon.hpp"
#include "weapons/weapons.hpp"
#include "world/density.hpp"
#include "world/effects.hpp"
#include "world/secrets.hpp"
#include "world/snow.hpp"
#include "world/wind.hpp"
#include "world/world.hpp"
#include "player/moves.hpp"
#include "player/powers.hpp"
#include "vehicle/ufo.hpp"

#include "ol/ol.hpp"

/* The first page and the features in use. */

using namespace ol;

namespace {

/* First what is used most, then the world around the player, and at the end the menu itself. Up from the first row leads to the
 * last one. */
constexpr Item items[] = {
    Submenu("Player", playerPage).icon(icons::person).about("The fitness and relationship of Lucia and Jason, health, police, moves and powers."),
    Submenu("Weapons", weaponsPage).icon(icons::gun).about("Get weapons, endless ammo, aimbot, no recoil, and marks on people and vehicles."),
    Submenu("Vehicles", vehiclePage).icon(icons::car).about("Get a vehicle, the garage, repairs, driving, the UFO, and all that can be changed."),
    Submenu("Teleport", teleportPage).icon(icons::pin).about("To the waypoint, to any place in the lists, to places of your own, and back."),
    Submenu("Collectibles", collectiblesPage)
        .icon(icons::cards)
        .about("Go to them one after the other, scan them, see what is left, or unlock them."),
    Submenu("Missions", missionsPage)
        .icon(icons::trophy)
        .about("Which are open, done or locked, and the way to their start. Also gold medals and help for some jobs."),
    Submenu("Money", moneyPage).icon(icons::moneyBox).about("Add cash or money in the bank, or take it away."),
    Submenu("Items", itemsPage).icon(icons::backpack).about("Get anything for the backpack, or put it on the ground."),
    Submenu("Clothes and looks", clothesPage).icon(icons::hanger).about("Clothes, hair, tattoos, saved outfits, and the shape of the body."),
    Submenu("People", peoplePage).icon(icons::people).about("Bodyguards, and any person or animal of the game."),
    Submenu("World", worldPage).icon(icons::umbrella).about("Weather, snow, fireworks and other effects, time, slow motion, traffic, locked doors, safe codes and the whole map."),
    Submenu("Chaos", chaosPage).icon(icons::bomb).about("Zombies, explosions, lightning, riots and more. It waits while you are on a mission."),
    Submenu("Camera", cameraMenuPage).icon(icons::cctv).about("Field of view, first person, free camera, from above and around you."),
    Submenu("Display", miscPage)
        .id("display_and_sound")
        .icon(icons::screen)
        .about("60 FPS, resolution, the picture, the HUD and minimap, and the overlay."),
    Submenu("Radio", radioPage).icon(icons::disc).about("Choose a station or a song, on foot and in every vehicle."),
    Submenu("Quick access", quickAccessPage)
        .icon(icons::star)
        .about("Your own page with rows from anywhere. Triangle on a row adds it."),
    Submenu("Settings", settingsPage).icon(icons::toolbox).about("How the menu looks, where it stands, its buttons, hotkeys and the quick wheel."),
    Submenu("About", aboutPage).icon(icons::starWrench).about("Version, updates, and the copy of the menu that starts next time."),
    Action("Turn everything off",
           [] {
               turnFeaturesOff();
               showSwitched("Everything", false, icons::cross);
           })
        .icon(icons::cross)
        .about("All that changes the game. How the menu and the picture look stays."),
};

constexpr Page mainPage = {.title = "Main Menu", .items = items};

/* For who wants to be sure that an option that crashes the game does not come back and crash it again. */
constexpr Setting startSettings[] = {{"start_all_off", startsAllOff, false}};

constexpr Events startEvents = {.playEnded = SecondPress::forgetAll};

const Feature startFeature = {.settings = startSettings, .init = [] {
                                  if (startsAllOff) {
                                      turnSwitchesOff(false); /* how it looks comes back */
                                  }
                              },
                              .events = &startEvents, .stop = SecondPress::forgetAll, .switches = Switches::Stay};

const Feature *const features[] = {
    &startFeature, /* the first, so that no other feature sees a switch on */
    &playerFeature, &weaponsFeature, &vehicleFeature, &teleportFeature,   &moneyFeature,
    &peopleFeature, &worldFeature,   &chaosFeature,   &quickWheelFeature, &overlayFeature,
    &quickAccessFeature, &hotkeysFeature, &pinsFeature,
    &powersFeature, &ufoFeature, &fitnessFeature, &itemsFeature,  &ground::feature, &dropFeature, &rangesFeature, &secretsFeature,
    &unlockFeature, &garageFeature, &radioFeature, &aimbotFeature, &bulletsFeature, /* after the aimbot, which says whom a silent shot hits */
    &wheelOffer::feature, /* before the moves, which it asks for slow motion */
    &movesFeature, /* after the bullets, which may want slow motion in this frame */
    &recoilFeature, &snowFeature, &effectsFeature,
    &cameraFeature, &playerCameraFeature, &crashCameraFeature, &shakeFeature, &frameRateFeature,
    &resolutionFeature, &densityFeature, &huntingFeature, &autoDriveFeature, &drivingExtrasFeature, &parkedDoorsFeature, &ownedFeature, &ownForGoodFeature, &fetchFeature, &bodyShapeFeature, &streetClothesFeature, &frameLogFeature, &missionsFeature,
    &cleanPictureFeature, &pictureFeature, &coloursFeature, &hudFeature, &minimapShapeFeature, &areaNamesFeature, &screenEffectsFeature,
    &handlingFeature, &stanceFeature, &plateFeature, &speedometerFeature, &aboutFeature,
    &outfitsFeature, &loadoutsFeature, &windFeature, &showing::feature, &rowWeaponFeature, &itemModelFeature, &wardrobeFeature,
    &espFeature, /* the last, so that its names only take the lines of text that the others leave */
};

/* For the list of what is on. */
constexpr ActiveName activeNames[] = {
    {.label = "ESP", .name = nullptr, .rule = ActiveName::Rule::Always},
    {.label = "Show the speed", .name = nullptr, .rule = ActiveName::Rule::Never},
    {.label = "Story missions too (experimental)", .name = nullptr, .rule = ActiveName::Rule::Never},
    {.label = "Free cam (Square: land there)", .name = "Free cam"},
    {.label = "Look at yourself (right stick)", .name = "Look at yourself"},
    {.label = "Orbit cam (360)", .name = "Orbit cam"},
    {.label = "Use the numbers below", .name = "Own handling"},
    {.label = "Unbreakable", .name = "Unbreakable vehicle"},
    {.label = "Repairs itself", .name = "Vehicle repairs itself"},
    {.label = "Drive through other vehicles", .name = "Drive through vehicles"},
    {.label = "Aimbot (hold L2)", .name = "Aimbot"},
    {.label = "Silent aim (shots find the target)", .name = "Silent aim"},
    {.label = "Target animals", .name = "Aims at animals", .with = {"Aimbot (hold L2)", "Aim snap", "Silent aim (shots find the target)", "Triggerbot"}},
    {.label = "Enemies only", .name = "Aims at enemies only", .with = {"Aimbot (hold L2)", "Aim snap", "Silent aim (shots find the target)", "Triggerbot"}},
    {.label = "Bodyguards cannot be hurt", .name = "Safe bodyguards"},
    {.label = "Keep the training time open", .name = "Training time open"},
    {.label = "No break between trainings", .name = "No training breaks"},
    {.label = "Lock the criminal profile", .name = "Locked profile"},
    {.label = "Freeze the relationship", .name = "Frozen relationship"},
};

/* Where rows of 1.51.5 and of the test builds of 1.52.0 are now. */
constexpr MovedRow movedRows[] = {
    {"fitness_and_relationship/strength", "player/fitness_and_relationship/strength_stamina_and_focus/strength"},
    {"fitness_and_relationship", "player/fitness_and_relationship"},
    {"unlock_collectibles", "collectibles/unlock_collectibles"},
    {"teleport/go_through_a_list", "collectibles/go_through_a_list"},
    {"teleport/phone_scans", "collectibles/phone_scans"},
    {"teleport/check_marks", "collectibles/check_marks"},
    {"display_and_sound/radio", "radio"},
    {"world/doors_safes_and_map", "world"},
    {"chaos/chaos_toys", "chaos"},
    {"camera/field_of_view_and_first_person", "camera"},
};

} // namespace

const MenuDefinition ol::menuDefinition = {.firstPage = mainPage, .features = features, .turnOff = [] {
    radioVolume = radioVolumeRange.initial; /* a control of the game, which the next version adds again */
}, .credit = "Made by xEsurient", .activeNames = activeNames, .movedRows = movedRows};
