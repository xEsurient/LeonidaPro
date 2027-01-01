#include "vehicle/vehicle.hpp"

#include "vehicle/trailers.hpp"

#include "vehicle/garage.hpp"

#include "camera/camera.hpp"
#include "common/common.hpp"
#include "common/fixed_list.hpp"
#include "vehicle/car_flight.hpp"
#include "vehicle/driving_extras.hpp"
#include "vehicle/handling.hpp"
#include "vehicle/looks.hpp"
#include "vehicle/manual_gears.hpp"
#include "vehicle/owned_page.hpp"
#include "vehicle/parked_doors.hpp"
#include "vehicle/plate.hpp"
#include "vehicle/speedometer.hpp"
#include "vehicle/stance.hpp"
#include "vehicle/ufo.hpp"

using namespace ol;

namespace {

Vehicle lastMade;
Vehicle lastSpawned;
HandlingPreset newTune;
Vehicle lastTrailer;
FixedList<Vehicle, 32> mine;

/* Not at a loading screen: after a death they may still be there, and what is gone is told by itself. */
void forgetVehicles() {
    lastMade = {};
    lastTrailer = {};
    lastSpawned = {};
    mine.clear();
}

bool unbreakable;
bool repairsItself;
bool endlessFuel;
bool boosts;
bool jumps;
bool strongEngine;
bool dropsTrackers;
bool keepsNewTracker;
bool showsSpeed;
bool entersNew;
bool removesOld;
bool isLow;
bool hasSiren;
bool isSirenMute;
bool hasAlarm;
bool passesThrough;
int32_t lights;
int32_t indicators;
int32_t windows;
int32_t boostPower;
int32_t enginePower;
int32_t speedUnit;

constexpr IntRange boostRange = {.min = 10, .max = 100, .step = 10, .initial = 30};
constexpr IntRange engineRange = {.min = 10, .max = 200, .step = 10, .initial = 50};

EntitySwitch protection(unbreakable, [](const Entity &entity, bool on) { entity.setInvincible(on); });
EntitySwitch lowering(isLow, [](const Entity &entity, bool on) { menu::natives::vehicleLower.call(entity, on); });
EntitySwitch siren(hasSiren, [](const Entity &entity, bool on) { menu::natives::vehicleSiren.call(entity, on); });
EntitySwitch muting(isSirenMute, [](const Entity &entity, bool on) { menu::natives::vehicleMuteSiren.call(entity, on); });

/* --- Lights, alarm and windows ----------------------------------------------------------------- */

constexpr const char *lightNames[] = {"Auto", "Off", "On", nullptr};
constexpr const char *indicatorNames[] = {"Off", "Hazards", "Left", "Right", nullptr};
constexpr const char *windowNames[] = {"Down", "Up", "Smash", "Take out", nullptr};

bool areLightsSet;
bool areIndicatorsSet;
bool isOtherSide;

/* Only one side can be on, so the hazard lights take turns. */
void applyIndicators(const Entity &vehicle, bool on) {
    constexpr int32_t hazards = 1;
    constexpr int32_t left = 2;
    const int32_t side = indicators == left || (indicators == hazards && isOtherSide) ? 1 : 0; /* 1 is the left one */
    menu::natives::vehicleIndicator.call(vehicle, 1 - side, false, 0);
    menu::natives::vehicleIndicator.call(vehicle, side, on, 0);
}

void applyAlarm(const Entity &vehicle, bool on) {
    if (!on) {
        menu::natives::vehicleSetAlarm.call(vehicle, false);
    } else if (!menu::natives::vehicleAlarmOn.call<bool>(vehicle)) {
        menu::natives::vehicleStartAlarm.call(vehicle);
    }
}

EntitySwitch lighting(areLightsSet, [](const Entity &vehicle, bool on) {
    menu::natives::vehicleSetLights.call(vehicle, on ? lights : 0);
});
EntitySwitch signalling(areIndicatorsSet, applyIndicators);
EntitySwitch sounding(hasAlarm, applyAlarm);

void updateDevices(const Vehicle &vehicle) {
    constexpr uint32_t hazardFrames = 20;
    constexpr int32_t hazards = 1;
    areLightsSet = lights != 0;
    areIndicatorsSet = indicators != 0;
    siren.update(vehicle);
    muting.update(vehicle);
    lighting.update(vehicle);
    signalling.update(vehicle);
    sounding.update(vehicle);
    if (vehicle && indicators == hazards && isEvery(hazardFrames)) {
        isOtherSide = !isOtherSide;
        applyIndicators(vehicle, true);
    }
}

void useWindows(const Vehicle &vehicle) {
    constexpr int32_t mostWindows = 12;
    constexpr NativeId each[] = {menu::natives::vehicleRaiseWindow, menu::natives::vehicleSmashWindow,
                                 menu::natives::vehicleRemoveWindow};
    if (windows == 0) {
        menu::natives::vehicleLowerWindows.call(vehicle);
        return;
    }
    for (int32_t i = 0; i < mostWindows; i++) {
        each[windows - 1].call(vehicle, i, 0, 0);
    }
}

/* --- Through other vehicles --------------------------------------------------------------------- */

Vehicle passing; /* the game keeps it until it is ended */

/* The game has room for a few of them, so the nearest go first. */
void passThrough(const Vehicle &wanted) {
    constexpr uint32_t framesBetween = 5;
    constexpr float distances[] = {10.0F, 20.0F, 40.0F};
    if (passing.handle() && passing != wanted) {
        menu::natives::entityPassThroughNone.call(passing);
        passing = {};
    }
    if (!wanted || !isEvery(framesBetween)) {
        return;
    }
    passing = wanted;
    menu::natives::entityPassThroughNone.call(wanted); /* the ones that are far away now take up room */
    for (const float radius : distances) {
        eachNear(EntityKind::Vehicle, radius, [](const Entity &other) {
            if (other != passing) {
                menu::natives::entityPassThrough.call(passing, other, false);
            }
        });
    }
}

/* --- While driving ----------------------------------------------------------------------------- */

void drive(const Vehicle &vehicle) {
    constexpr float topSpeed = 140.0F;  /* metres per second: the world does not load faster */
    constexpr float onTheGround = 2.5F; /* metres */
    constexpr float enginePart = 0.1F;  /* metres per second squared, for each percent */
    if (isFlyingCamera() || carFlight::isFlying()) {
        return;
    }
    const Input &pad = padInput();
    const Vec3 velocity = vehicle.velocity();
    const Vec3 ahead = vehicle.forward();
    const float seconds = frameSeconds();
    if (boosts && pad.isHeld(buttons::l3) && velocity.length() < topSpeed) {
        vehicle.push(ahead, static_cast<float>(boostPower) * seconds);
    } else if (strongEngine && pad.isHeld(buttons::r2) && !pad.isHeld(buttons::l2) && velocity.dot(ahead) > 1.0F &&
               velocity.length() < topSpeed && vehicle.height() < onTheGround) {
        vehicle.push(ahead, static_cast<float>(enginePower) * enginePart * seconds);
    }
}

/* It jumps when R3 is let go of, as R3 with another button opens the menu or the wheel, or is a hotkey. A button that
 * one of them uses is gone from the input without being let go of. Runs in every frame, to forget what it must. */
void jump(const Vehicle &vehicle) {
    constexpr uint32_t shortPress = 12; /* frames */
    constexpr float jumpSpeed = 7.0F;
    static Vehicle armed;
    static uint32_t since;
    const Input &pad = padInput();
    if (!jumps || isMenuOpen() || isFlyingCamera() || carFlight::isFlying() || Player::isTeleporting() || pad.isPressed(~buttons::r3)) {
        armed = {};
        return;
    }
    if (pad.isPressed(buttons::r3)) {
        armed = vehicle;
        since = pacedFrames();
    }
    if (pad.isHeld(buttons::r3)) {
        return;
    }
    const bool isLetGo = ((pad.released | pad.pressed) & buttons::r3) != 0;
    if (vehicle && armed == vehicle && isLetGo && pacedFrames() - since <= shortPress) {
        vehicle.push({.z = 1.0F}, jumpSpeed);
    }
    armed = {};
}

constexpr PartSlot tracker = static_cast<PartSlot>(textKeyOf("tracker"));
constexpr auto trackerNeeds = listOf<Vehicle::partNeeds, menu::natives::vehicleTracker, menu::natives::vehicleSetAlarm>;

/* It is a part of the vehicle, and the native only turns its signal off. */
void removeTracker(const Vehicle &vehicle) {
    vehicle.takeOff(tracker);
    menu::natives::vehicleTracker.call(vehicle, false);
    menu::natives::vehicleSetAlarm.call(vehicle, false);
}

bool lastKeepsTracker; /* lastMade does: the setting may change after it */

bool losesTracker(const Vehicle &vehicle) {
    return dropsTrackers && vehicle != lastMade;
}

/* The parts of a new vehicle can come some frames after it. */
void updateTrackers(const Vehicle &vehicle) {
    constexpr uint32_t framesBetween = 30;
    if (!isEvery(framesBetween)) {
        return;
    }
    if (!lastKeepsTracker && lastMade.partIn(tracker)) {
        removeTracker(lastMade);
    }
    if (losesTracker(vehicle) && vehicle.partIn(tracker)) {
        removeTracker(vehicle);
    }
}

void frame() {
    constexpr uint32_t fuelFrames = 30;
    constexpr uint32_t repairFrames = 90;
    const Vehicle vehicle = currentVehicle();
    protection.update(vehicle);
    lowering.update(vehicle);
    updateDevices(vehicle);
    passThrough(passesThrough ? vehicle : Vehicle());
    updateTrackers(vehicle);
    jump(vehicle);
    if (!vehicle) {
        return;
    }
    if (endlessFuel && isEvery(fuelFrames)) {
        vehicle.setFuel(1.0F);
    }
    if (repairsItself && !unbreakable && isEvery(repairFrames)) {
        vehicle.repair();
    }
    if (!isMenuOpen() && !Player::isTeleporting()) {
        drive(vehicle);
    }
    if (showsSpeed) {
        showSpeed(vehicle, speedUnit);
    }
}

constexpr Events events = {
    .playEnded = forgetTrailer,
    .vehicleEntered =
        [](const Vehicle &vehicle) {
            if (losesTracker(vehicle)) {
                removeTracker(vehicle);
            }
        },
};

/* --- Things to do with the vehicle ------------------------------------------------------------- */

/* The one the player is in, or the last one. */
template <void (*use)(const Vehicle &vehicle)> void withVehicle() {
    if (const Vehicle vehicle = Player::current().lastVehicle()) {
        use(vehicle);
    } else {
        showHelp("You have not used a vehicle yet, or it is gone.");
    }
}

void makeLikeNew(const Vehicle &vehicle) {
    vehicle.repair();
    vehicle.wash();
    vehicle.setFuel(1.0F);
    if (unbreakable && vehicle == currentVehicle()) {
        vehicle.setInvincible(true); /* the repair ended it */
    }
}

void turnUpright(const Vehicle &vehicle) {
    vehicle.setVelocity({});
    vehicle.putOnGround();
}

/* Try ahead, either side and behind. A ray checks the approach, then two crossways check the space. When nothing is
 * clear it is ahead after all, as water or a slope can look blocked too, but not when it must be free. */
bool findSpace(VehicleModel model, Vec3 &place, bool mustBeFree = false) {
    const Player player = Player::current();
    const Vec3 origin = player.position() + Vec3{.z = 1.0F};
    const Vec3 ahead = player.forward().horizontal().normalized();
    if (ahead.lengthSquared() < 0.5F) {
        showHelp("Cannot read your direction. Try again in a moment.");
        return false;
    }
    const Vec3 right = {.x = ahead.y, .y = -ahead.x};
    const float distance = distanceOf(model);
    const Vec3 directions[] = {ahead, right, right * -1.0F, ahead * -1.0F};
    const Vehicle current = player.vehicle();
    const Entity ignored = current ? Entity(current) : Entity(player);
    for (const Vec3 &direction : directions) {
        place = alongGround(player.position(), direction * distance) + Vec3{.z = 1.0F};
        if (!areKnown(needs<rayNeeds>)) {
            return !mustBeFree;
        }
        const auto clear = [&](const Vec3 &from, const Vec3 &to) {
            RayEnd end;
            return castRay(from, to, RayKind::Everything, ignored, end) && !end.hit;
        };
        const Vec3 length = ahead * (distance * 0.4F);
        const Vec3 width = right * (distance * 0.4F);
        if (clear(origin, place) && clear(place - length, place + length) && clear(place - width, place + width)) {
            return true;
        }
    }
    if (mustBeFree) {
        return false;
    }
    place = alongGround(player.position(), ahead * distance) + Vec3{.z = 1.0F};
    return true;
}

void bring(const Vehicle &vehicle) {
    if (vehicle == Player::current().vehicle()) {
        showHelp("You are already in this vehicle.");
        return;
    }
    Vec3 place;
    if (findSpace(static_cast<VehicleModel>(vehicle.model()), place)) {
        vehicle.setVelocity({});
        vehicle.setPosition(place);
        vehicle.putOnGround();
    }
}

void recover() {
    if (lastSpawned) {
        bring(lastSpawned);
    } else {
        showHelp("You have not got a vehicle from the menu yet, or it is gone.");
    }
}

void own(const Vehicle &vehicle) {
    constexpr int32_t open = 1;
    if (!mine.has(vehicle)) {
        if (mine.isFull()) {
            mine.remove(0);
        }
        mine.add(vehicle);
    }
    if (vehicle == lastMade) {
        lastMade = {}; /* so the next one does not take its place */
    }
    removeTracker(vehicle);
    menu::natives::vehicleLock.call(vehicle, open);
    menu::natives::vehicleOwner.call(vehicle, Player::current());
    menu::natives::playerAddVehicle.call(0, vehicle, true);
    showHelp("It is yours now. Drive it to a mod shop to keep it for good.");
}

void removeTrackerNow(const Vehicle &vehicle) {
    const bool hasOne = static_cast<bool>(vehicle.partIn(tracker));
    removeTracker(vehicle);
    if (!hasOne) {
        showHelp("This vehicle has no tracker.");
        return;
    }
    /* The game takes it off some frames later. */
    Scheduler::later({.frames = 30, .cancelOnLoad = true}, [vehicle] {
        showHelp(vehicle.partIn(tracker) ? "The game kept the tracker." : "The tracker is gone.");
    });
}

void openDoors(const Vehicle &vehicle) {
    constexpr int32_t mostDoors = 8; /* with the bonnet and the boot */
    if (!menu::natives::vehicleHasDoor.isKnown()) {
        constexpr int32_t usualDoors = 6; /* the game leaves out those that are not there */
        for (int32_t door = 0; door < usualDoors; door++) {
            menu::natives::vehicleOpenDoor.call(vehicle, door, false, false);
        }
        return;
    }
    for (int32_t door = 0; door < mostDoors; door++) {
        if (menu::natives::vehicleHasDoor.call<bool>(vehicle, door)) {
            menu::natives::vehicleOpenDoor.call(vehicle, door, false, false);
        }
    }
}

void shutDoors(const Vehicle &vehicle) {
    menu::natives::vehicleShutDoors.call(vehicle, false);
}

void stopNow(const Vehicle &vehicle) {
    vehicle.setVelocity({});
}

void remove(const Vehicle &vehicle) {
    if (!vehicle.remove()) {
        showHelp("Get out of it first.");
    }
}

/* --- New vehicles ------------------------------------------------------------------------------ */

VehiclePart newPartRoom[mostWornParts];
List<const VehiclePart> newParts; /* for the one that is loading */
VehicleModel newModel;
VehicleVariant newLook;

/* So that the log says which one it was. */
void logNew(VehicleResult result) {
    const VehicleInfo *const info = infoOf(newModel);
    const char *version = newLook.variant != 0 ? "not in the list" : "any";
    for (const VehicleLook &look : looksOf(static_cast<uint64_t>(newModel))) {
        const VehicleVariant variant = look.variant();
        if (variant.variant == newLook.variant && variant.detail == newLook.detail) {
            version = look.name();
        }
    }
    char text[160];
    TextWriter(text).append("vehicle: ", info ? info->englishName : "unknown", ", version: ", version,
                            result == VehicleResult::Made        ? ", made"
                            : result == VehicleResult::NotLoaded ? ", NOT LOADED"
                                                                 : ", REFUSED");
    log(text);
}

bool isTrailer(const Vehicle &vehicle) {
    const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(vehicle.model()));
    return info && info->kind == VehicleKind::Trailer;
}

/* Nobody can sit in a trailer, and what pulls it has to stay, so only the trailer before it goes. */
void useNewTrailer(const Vehicle &trailer) {
    if (removesOld && lastTrailer && !mine.has(lastTrailer)) {
        lastTrailer.remove();
    }
    lastTrailer = trailer;
}

void useNew(const Vehicle &vehicle, VehicleResult result) {
    logNew(result);
    if (result != VehicleResult::Made) {
        showHelp(result == VehicleResult::NotLoaded ? "The game could not load it. Try again."
                                                    : "The game did not make it. There may be too many vehicles.");
        return;
    }
    lastSpawned = vehicle;
    if (newParts.size() > 0) {
        vehicle.wear(newParts);
    }
    if (isTrailer(vehicle)) {
        useNewTrailer(vehicle);
        return;
    }
    const Vehicle old = lastMade;
    lastMade = vehicle;
    useHandling(vehicle, newTune);
    lastKeepsTracker = keepsNewTracker;
    if (!keepsNewTracker) {
        removeTracker(vehicle);
    }
    if (entersNew) {
        const Player player = Player::current();
        const Vec3 speed = player.velocity();
        player.enter(vehicle);
        if (const VehicleInfo *info = infoOf(static_cast<VehicleModel>(vehicle.model()));
            info && (info->kind == VehicleKind::Plane || info->kind == VehicleKind::Helicopter)) {
            vehicle.startEngine();
            vehicle.setVelocity(speed);
        }
    }
    if (removesOld && old) {
        /* The player leaves it first, which may need some tries. */
        Scheduler::later({.seconds = 4.5F}, [old] {
            if (removesOld && !mine.has(old)) { /* asked then, as the player may make it theirs while this waits */
                old.remove();
            }
        });
    }
}

/* An entry of the list is a model, or one of the versions with a name of their own. */
const NamedVersion *versionOf(const CatalogEntry &entry) {
    const List<const NamedVersion> all = namedVersions();
    return entry.id < static_cast<uint64_t>(all.size()) ? &all[static_cast<int32_t>(entry.id)] : nullptr;
}

const VehicleInfo *vehicleOf(const CatalogEntry &entry) {
    const NamedVersion *const version = versionOf(entry);
    return infoOf(static_cast<VehicleModel>(version ? version->model : entry.id));
}

void spawn(const CatalogEntry &entry) {
    if (const NamedVersion *const version = versionOf(entry)) {
        spawnVehicle(static_cast<VehicleModel>(version->model), {}, version->variant);
    } else {
        spawnVehicle(static_cast<VehicleModel>(entry.id));
    }
}

constexpr int32_t mostListed = 600;
CatalogEntry entries[mostListed];
CatalogGroup groups[vehicleKinds];

/* The special ones have a name of their own, and the others that of the vehicle. */
const char *gameNameOf(const CatalogEntry &entry) {
    const NamedVersion *const version = versionOf(entry);
    const VehicleInfo *const info = vehicleOf(entry);
    return info && !(version && version->group == VersionGroup::Special) ? nameOf(*info) : nullptr;
}

/* The special ones have the make of their model. */
const char *makeOf(const CatalogEntry &entry) {
    const VehicleInfo *const info = vehicleOf(entry);
    return info && info->make[0] != '\0' ? info->make : nullptr;
}

Texture pictureOf(const Item &item) {
    const VehicleInfo *const info = vehicleOf(item.context<CatalogEntry>());
    return info ? info->picture : Texture{};
}

/* Those of the police are with the emergency vehicles too, and those of the army with the military. */
bool isListedUnder(VehicleKind kind, const NamedVersion &version, const VehicleInfo &info) {
    return info.kind == kind || (version.group == VersionGroup::Police && kind == VehicleKind::Emergency) ||
           (version.group == VersionGroup::Military && kind == VehicleKind::Military);
}

/* Fills the list of one kind, and returns how many there are. */
int32_t writeKind(VehicleKind kind, List<CatalogEntry> room) {
    int32_t used = 0;
    const auto add = [&](const char *name, uint64_t id) {
        if (used < room.size()) {
            room[used++] = {.name = name, .id = id};
        }
    };
    for (const VehicleInfo &info : vehiclesOf(kind)) {
        add(info.englishName, static_cast<uint64_t>(info.model));
    }
    const List<const NamedVersion> versions = namedVersions();
    for (int32_t i = 0; i < versions.size(); i++) {
        const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(versions[i].model));
        if (info && isListedUnder(kind, versions[i], *info)) {
            add(versions[i].name, static_cast<uint64_t>(i));
        }
    }
    return used;
}

extern Page spawnPage;

void openSpawner(const Page & /*page*/) {
    static Catalog catalog;
    static constexpr Item versions = Submenu("Every version of a vehicle", versionsPage)
                                     .icon(icons::carKey)
                                     .about("All liveries and builds that the game has for each vehicle.");
    int32_t used = 0;
    for (int32_t number = 0; number < vehicleKinds; number++) {
        const auto kind = static_cast<VehicleKind>(number);
        CatalogEntry *const first = &entries[used];
        const int32_t written = writeKind(kind, {first, mostListed - used});
        groups[number] = {.name = nameOf(kind), .icon = iconOf(kind), .entries = {first, written}};
        used += written;
    }
    catalog = {.groups = groups,
               .choose = spawn,
               .needs = needs<vehicleNeeds>,
               .above = &versions,
               .gameNameOf = gameNameOf,
               .foundByOf = makeOf,
               .pictureOf = pictureOf};
    catalog.open(spawnPage);
}

Page spawnPage = {.title = "Get a vehicle", .opened = openSpawner, .keepsRows = true};

/* --- The page ---------------------------------------------------------------------------------- */

constexpr Setting settings[] = {
    {"vehicle_unbreakable", unbreakable, false},
    {"vehicle_repairs", repairsItself, false},
    {"vehicle_fuel", endlessFuel, false},
    {"vehicle_boosts", boosts, false},
    {"vehicle_boost_power", boostPower, boostRange},
    {"vehicle_engine", strongEngine, false},
    {"vehicle_engine_power", enginePower, engineRange},
    {"vehicle_jumps", jumps, false},
    {"vehicle_trackers", dropsTrackers, false},
    {"vehicle_keeps_new_tracker", keepsNewTracker, false},
    {"vehicle_shows_speed", showsSpeed, false},
    {"vehicle_speed_unit", speedUnit, speedUnitNames, 0},
    {"vehicle_enters_new", entersNew, true},
    {"vehicle_removes_old", removesOld, true},
    {"vehicle_low", isLow, false},
    {"vehicle_siren", hasSiren, false},
    {"vehicle_siren_mute", isSirenMute, false},
    {"vehicle_passes", passesThrough, false},
};

constexpr Item doorItems[] = {
    Action("Open all doors", withVehicle<openDoors>)
        .needs(needs<menu::natives::vehicleOpenDoor>),
    Action("Shut all doors", withVehicle<shutDoors>).needs(needs<menu::natives::vehicleShutDoors>),
    Toggle("Open parked vehicles", opensParkedDoors)
        .needs(needs<parkedDoorNeeds>)
        .about("All vehicles within 30 m that stand still open their doors. They shut again when you switch it off."),
    Toggle("Low suspension", isLow).needs(needs<menu::natives::vehicleLower>),
    Toggle("Siren", hasSiren).about("For vehicles that have one.").needs(needs<menu::natives::vehicleSiren>),
    Toggle("Siren without sound", isSirenMute).needs(needs<menu::natives::vehicleMuteSiren>),
    Toggle("Alarm", hasAlarm)
        .needs(needs<menu::natives::vehicleSetAlarm, menu::natives::vehicleAlarmOn, menu::natives::vehicleStartAlarm>),
    Choice("Lights", lights, lightNames).needs(needs<menu::natives::vehicleSetLights>),
    Choice("Indicators", indicators, indicatorNames).needs(needs<menu::natives::vehicleIndicator>),
    Choice("All windows", windows, windowNames)
        .about("Press Cross to use it.")
        .onConfirm(withVehicle<useWindows>)
        .needs(needs<menu::natives::vehicleLowerWindows, menu::natives::vehicleRaiseWindow,
                     menu::natives::vehicleSmashWindow, menu::natives::vehicleRemoveWindow>),
};

constexpr Page doorsPage = {.title = "Doors, lights and windows", .items = doorItems};

constexpr Item drivingItems[] = {
    Section("Boost and jumps"),
    Toggle("Boost with L3", boosts).icon(icons::bolt).about("Hold L3 while you drive.").needs(needs<Entity::velocityNeeds>),
    Number("Boost power", boostPower, boostRange),
    Toggle("Stronger engine", strongEngine)
        .about("Speeds up faster and goes faster on the ground.")
        .needs(needs<Entity::velocityNeeds, natives::entityHeight>),
    Number("Engine power", enginePower, engineRange, "%"),
    Toggle("Jump with R3", jumps)
        .about("A short press on its own. It jumps when you let go.")
        .needs(needs<Entity::velocityNeeds>),
    Toggle("Drive through other vehicles", passesThrough)
        .about("Yours goes through them as if they were not there.")
        .needs(needs<nearbyNeeds, menu::natives::entityPassThrough, menu::natives::entityPassThroughNone>),
    Action("Stop at once", withVehicle<stopNow>).about("Your vehicle stands still, however fast it was.").needs(needs<Entity::velocityNeeds>),
    Section("Gears"),
    Toggle("Manual gears", manualGears::isOn)
        .icon(icons::carGear)
        .foundBy("transmission shift")
        .about("Tap D-pad Right for a higher gear and Left for a lower one, or R1 and L1. Hold them for what they do in the game. L2 still goes backwards.")
        .needs(needs<manualGears::needed>),
    Choice("Shift with", manualGears::shiftButtons, manualGears::shiftButtonNames)
        .about("With L1 and R1, what they do in the game starts a third of a second later, when you hold them.")
        .needs(needs<manualGears::needed>),
    Toggle("First gear when you stop", manualGears::startsInFirst)
        .about("When off, you stay in the gear that you stopped in.")
        .needs(needs<manualGears::needed>),
    Section("Trailer"),
    Action("Attach the nearest trailer", attachTrailer)
        .icon(icons::truck)
        .needs(needs<attachTrailerNeeds>)
        .about("One within 30 metres, behind the vehicle that you used last. Not every one fits."),
    Action("Release the trailer", releaseTrailer).needs(needs<releaseTrailerNeeds>),
    Section("Speedometer"),
    Toggle("Show the speed", showsSpeed).needs(needs<Entity::velocityNeeds>).about("While you are in a vehicle."),
    Choice("Speed in", speedUnit, speedUnitNames),
    Choice("Speedometer style", speedometer.style, speedometerStyles)
        .icon(icons::raceFlag)
        .about("All but Simple show the engine, the gear and the nitro where the vehicle has them. Simple is a line of text."),
    Choice("Speedometer position", speedometer.place, speedometerPlaces)
        .about("Not for Simple. This menu is drawn over it. Keep the overlay in another corner."),
    Choice("Speedometer size", speedometer.size, speedometerSizes).about("Not for Simple."),
    Choice("Speedometer colours", speedometer.colours, speedometerColours).about("Not for Simple."),
};

constexpr Page drivingPage = {.title = "Driving", .items = drivingItems};

constexpr Item newItems[] = {
    Section("When you get a vehicle here"),
    Toggle("Get in at once", entersNew),
    Toggle("Remove the last one I got", removesOld).about("A trailer only replaces the last trailer."),
    Toggle("Leave the tracker on", keepsNewTracker)
        .id("spawn_with_tracker")
        .about("When off, each vehicle that you get here comes without a tracker.")
        .needs(needs<trackerNeeds>),
    Section("The vehicle you are in, or the last one"),
    Action("Make it mine", withVehicle<own>)
        .icon(icons::lock)
        .about("Removes the tracker and the alarm, and makes it your own vehicle.")
        .needs(needs<trackerNeeds, menu::natives::vehicleLock, menu::natives::vehicleOwner,
                     menu::natives::playerAddVehicle>),
    Action("Remove the tracker", withVehicle<removeTrackerNow>).needs(needs<trackerNeeds>),
    Toggle("Always remove trackers", dropsTrackers)
        .about("From each vehicle that you get into. New ones have their own setting.")
        .needs(needs<trackerNeeds>),
};

constexpr Page newPage = {.title = "New vehicles and trackers", .items = newItems};

constexpr Item items[] = {
    Submenu("Get a vehicle", spawnPage).icon(icons::carKey).about("Every vehicle by its kind. R3 finds one by its name or make."),
    Submenu("Garage", garagePage).icon(icons::chest).about("Save up to 100 vehicles with their parts and paint."),
    Submenu("Cars that Jason and Lucia own", ownedPage)
        .icon(icons::carKey)
        .about("Their real cars in the game, not those of the garage above. See them, bring one, or go to one.")
        .needs(needs<owned::listNeeds>),
    Action("Bring my last vehicle", withVehicle<bring>)
        .icon(icons::car)
        .about("The last one that you were in comes to you.")
        .needs(needs<natives::entityMove, natives::vehicleOnGround>),
    Action("Bring the last one I got", recover)
        .icon(icons::car)
        .id("recover_last_spawn")
        .needs(needs<natives::entityMove, natives::vehicleOnGround>)
        .about("The last vehicle that you got from this menu comes to you, even if you never drove it."),
    Action("Remove my last vehicle", withVehicle<remove>)
        .icon(icons::cross)
        .about("The one you are in, or the last one that you were in.")
        .needs(needs<Entity::removeNeeds>),
    Submenu("New vehicles and trackers", newPage)
        .icon(icons::plus)
        .about("Whether you get in at once and the one before goes, and making a vehicle your own."),
    Section("Care"),
    Action("Repair, wash and refuel", withVehicle<makeLikeNew>).icon(icons::wrench).needs(needs<Vehicle::repairNeeds>),
    Action("Turn it upright", withVehicle<turnUpright>).icon(icons::carSide).needs(needs<natives::vehicleOnGround>),
    Toggle("Unbreakable", unbreakable).icon(icons::heart).about("The vehicle that you are in takes no damage.").needs(needs<Entity::invincibleNeeds>),
    Toggle("Repairs itself", repairsItself)
        .icon(icons::wrench)
        .about("Every few seconds. Not needed while it is unbreakable.")
        .needs(needs<Vehicle::repairNeeds>),
    Toggle("Endless fuel", endlessFuel).icon(icons::battery).needs(needs<natives::vehicleSetFuel>),
    Section("Drive and fly"),
    Submenu("Drive to the waypoint", autoDrivePage).icon(icons::pin).about("The game drives for you, or a driver takes you there."),
    Submenu("Driving", drivingPage)
        .icon(icons::raceFlag)
        .about("Boost, a stronger engine, jumps, driving through others, manual gears, trailers and the speed."),
    Submenu("Flying car, water and stunts", drivingExtrasPage)
        .icon(icons::carSport)
        .about("Also nitro, a speed limiter, no dents, and turning upright by itself."),
    Submenu("UFO", ufoPage).icon(icons::plane).id("how_the_ufo_looks").about("A saucer to fly."),
    Section("Change it"),
    Submenu("Change parts and paint", partsPage).icon(icons::carGear).about("Everything that a workshop has for the vehicle you are in."),
    Submenu("Stance and wheels", stancePage)
        .icon(icons::carGear)
        .about("Height, camber and the size of the wheels, and the colour of the tyres."),
    Submenu("Handling and drift", handlingPage)
        .icon(icons::carSport)
        .about("Engine, brakes, grip, steering and weight, and no speed cap."),
    Submenu("Doors, lights and windows", doorsPage)
        .icon(icons::carSide)
        .about("Also the siren, the alarm, the indicators and the suspension."),
    Submenu("License plate", platePage).icon(icons::carKey).about("Your own text on it."),
};

} // namespace

bool findFreeSpace(VehicleModel model, Vec3 &place) {
    return findSpace(model, place, true);
}

/* So that a long one is not made around the player. */
float distanceOf(VehicleModel model) {
    constexpr float near = 7.0F; /* metres */
    constexpr float far = 12.0F;
    const VehicleInfo *const info = infoOf(model);
    switch (info ? info->kind : VehicleKind::Sedan) {
    case VehicleKind::Boat:
    case VehicleKind::Helicopter:
    case VehicleKind::Plane:
    case VehicleKind::Trailer:
    case VehicleKind::Train:
    case VehicleKind::Truck: return far;
    default: return near;
    }
}

uint32_t iconOf(VehicleKind kind) {
    switch (kind) {
    case VehicleKind::Super:
    case VehicleKind::Sports: return icons::carSport;
    case VehicleKind::Pickup:
    case VehicleKind::OffRoad: return icons::pickup;
    case VehicleKind::Van: return icons::van;
    case VehicleKind::Motorcycle: return icons::motorcycle;
    case VehicleKind::Bicycle: return icons::bicycle;
    case VehicleKind::Truck:
    case VehicleKind::Trailer: return icons::truck;
    case VehicleKind::Service: return icons::bus;
    case VehicleKind::Emergency: return icons::ambulance;
    case VehicleKind::Boat: return icons::boat;
    case VehicleKind::Helicopter: return icons::helicopter;
    case VehicleKind::Plane: return icons::plane;
    case VehicleKind::Train: return icons::train;
    default: return icons::carSide;
    }
}

void spawnVehicle(VehicleModel model, List<const VehiclePart> parts, const VehicleVariant &look,
                  const HandlingPreset &preset) {
    const Player player = Player::current();
    const Vec3 forward = player.forward().horizontal().normalized();
    Vec3 place;
    if (!findSpace(model, place)) {
        return;
    }
    const VehicleRequest request = {
        .model = model,
        .position = place,
        .forward = entersNew ? forward : player.right(),
        .look = look,
    };
    if (requestVehicle(request, useNew)) {
        /* A copy, as the player may ask for another one before this one is there. */
        int32_t used = 0;
        for (const VehiclePart &part : parts) {
            if (used < mostWornParts) {
                newPartRoom[used++] = part;
            }
        }
        newParts = {newPartRoom, used};
        newModel = model;
        newLook = look;
        newTune = preset;
    } else {
        showHelp("Wait for the last one to appear.");
    }
}

void turnVehicleDevicesOff() {
    hasAlarm = false;
    lights = 0;
    indicators = 0;
}

const Feature vehicleFeature = {.settings = settings, .init = forgetVehicles, .frame = frame, .events = &events, .stop = turnVehicleDevicesOff};

const Page vehiclePage = {.title = "Vehicles", .items = items};
