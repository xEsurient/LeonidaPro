#include "vehicle/driving_extras.hpp"

#include "camera/camera.hpp"
#include "common/common.hpp"
#include "vehicle/car_flight.hpp"
#include "vehicle/manual_gears.hpp"
#include "vehicle/nitro.hpp"
#include "vehicle/stunts.hpp"
#include "vehicle/vehicle.hpp"
#include "vehicle/water_drive.hpp"

using namespace ol;

namespace {

/* --- Which vehicle ----------------------------------------------------------------------------- */

/* The one that the player drives, or an empty one. No aircraft, so never the UFO, and nothing on rails. */
Vehicle drivenVehicle() {
    const Player player = Player::current();
    const Vehicle vehicle = player.vehicle();
    if (!vehicle || !player.isAlive() || Player::isTeleporting() || !menu::natives::pedSeat.isKnown() ||
        menu::natives::pedSeat.call<int32_t>(player) != seats::driver) {
        return {};
    }
    const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(vehicle.model()));
    switch (info ? info->kind : VehicleKind::Train) {
    case VehicleKind::Plane:
    case VehicleKind::Helicopter:
    case VehicleKind::Train:
    case VehicleKind::Trailer: return {};
    default: return vehicle;
    }
}

bool isBoat(const Vehicle &vehicle) {
    const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(vehicle.model()));
    return info && info->kind == VehicleKind::Boat;
}

/* --- Speed limiter ----------------------------------------------------------------------------- */

bool isLimited;
int32_t limit; /* km/h */
constexpr IntRange limitRange = {.min = 10, .max = 300, .step = 10, .initial = 80};

void limitSpeed(const Vehicle &vehicle) {
    constexpr float kmh = 3.6F;
    const auto most = static_cast<float>(limit);
    Vec3 velocity = vehicle.velocity();
    const float speed = velocity.horizontalLength() * kmh;
    if (speed > most) {
        velocity.x *= most / speed;
        velocity.y *= most / speed;
        vehicle.setVelocity(velocity);
    }
}

/* --- No dents ---------------------------------------------------------------------------------- */

/* Off is what the game itself takes as normal: its own functions say so. */
bool hasNoDents;
EntitySwitch noDents(hasNoDents, [](const Entity &vehicle, bool on) {
    menu::natives::vehicleDents.call(vehicle, !on);
    menu::natives::vehicleSolid.call(vehicle, on);
    menu::natives::vehicleBreakable.call(vehicle, !on);
    menu::natives::vehicleSolidParts.call(vehicle, on);
    menu::natives::vehicleSoft.call(vehicle, !on);
});

/* A mission may want its vehicles in some way of its own. */
bool isMissions(const Vehicle &vehicle) {
    return isMissionOn() && vehicle.isFromMission();
}

/* --- Every frame ------------------------------------------------------------------------------- */

/* Only one of them moves the vehicle in a frame. */
void move(const Vehicle &vehicle) {
    const Vehicle car = vehicle && !isBoat(vehicle) ? vehicle : Vehicle();
    const bool isFlying = carFlight::update(vehicle);
    if (isFlying || waterDrive::keepOnTop(car)) {
        stunts::forget();
    } else {
        stunts::update(car);
    }
    if (isLimited && vehicle && !isFlying) {
        limitSpeed(vehicle);
    }
}

void frame() {
    const Vehicle driven = drivenVehicle();
    const bool isMovedElsewhere = isAutoDriving() || isFlyingCamera();
    const Vehicle moved = isMovedElsewhere ? Vehicle() : driven;
    nitro::update(driven);
    noDents.update(driven && !isMissions(driven) ? driven : Vehicle());
    waterDrive::dive(moved && !isBoat(moved) ? moved : Vehicle());
    move(moved);
    manualGears::update(moved && !carFlight::isFlying() ? moved : Vehicle());
}

/* What goes on now. The rest is put back in the next frame, when the vehicle is still there. */
void forgetMoves() {
    carFlight::end();
    stunts::forget();
}

void stop() {
    forgetMoves();
    manualGears::letGo();
    nitro::putBack();
    waterDrive::putBack();
    noDents.update({});
}

/* --- The page ---------------------------------------------------------------------------------- */

constexpr Setting settings[] = {
    {"manual_gears", manualGears::isOn, false},
    {"manual_gears_buttons", manualGears::shiftButtons, manualGears::shiftButtonNames, 0},
    {"manual_gears_first", manualGears::startsInFirst, true},
    {"nitro_full", nitro::isAlwaysFull, false},
    {"nitro_for_all", nitro::isForAll, false},
    {"speed_limiter", isLimited, false},
    {"speed_limit", limit, limitRange},
    {"flying_car", carFlight::isOn, false},
    {"flying_car_style", carFlight::style, carFlight::styleNames, 0},
    {"flying_car_speed", carFlight::topSpeed, carFlight::speedRange},
    {"drive_on_water", waterDrive::isOnTop, false},
    {"drive_under_water", waterDrive::isBelow, false},
    {"two_wheels", stunts::balances, false},
    {"two_wheels_which", stunts::wheels, stunts::wheelNames, 0},
    {"hydraulics", stunts::hops, false},
    {"turns_upright", stunts::turnsOver, false},
    {"no_dents", hasNoDents, false},
};

constexpr Item items[] = {
    Section("Nitro and speed"),
    Toggle("Nitro always full", nitro::isAlwaysFull)
        .icon(icons::bolt)
        .about("For a vehicle with a nitro tank from the workshop. Use it as always.")
        .needs(needs<nitro::fullNeeds, menu::natives::pedSeat>),
    Toggle("Nitro in every car", nitro::isForAll)
        .about("The game's own nitro, never empty. If the button does nothing, get out and in again.")
        .needs(needs<nitro::allNeeds, menu::natives::pedSeat>),
    Toggle("Speed limiter", isLimited)
        .about("Your vehicle never gets faster than this. Not while it drives itself or flies.")
        .needs(needs<Entity::velocityNeeds, menu::natives::pedSeat>),
    Number("Highest speed", limit, limitRange, " km/h"),
    Section("Flying car"),
    Toggle("Flying car", carFlight::isOn)
        .icon(icons::plane)
        .about("Drive fast and pull the left stick back. Then R2 faster, L2 slower, and L1 and R1 only turn it.")
        .needs(needs<carFlight::needed>),
    Choice("How it flies", carFlight::style, carFlight::styleNames)
        .about("Where you look: hold R1 to fly there. It is no handbrake then.")
        .needs(needs<carFlight::needed>),
    Number("Top speed in the air", carFlight::topSpeed, carFlight::speedRange, " km/h").needs(needs<carFlight::needed>),
    Section("Water"),
    Toggle("Drive on water", waterDrive::isOnTop)
        .icon(icons::boat)
        .onChange([] { waterDrive::isBelow = waterDrive::isBelow && !waterDrive::isOnTop; })
        .about("Your car floats. R2 and L2 drive, the left stick turns.")
        .needs(needs<waterDrive::topNeeds>),
    Toggle("Drive under water", waterDrive::isBelow)
        .onChange([] { waterDrive::isOnTop = waterDrive::isOnTop && !waterDrive::isBelow; })
        .about("Your car drives on the bottom, and you do not run out of air.")
        .needs(needs<waterDrive::belowNeeds>),
    Section("Stunts"),
    Choice("Trick", stunts::trick, stunts::trickNames)
        .about("Press Cross to do it with the car you drive.")
        .onConfirm([] { stunts::doTrick(isAutoDriving() || carFlight::isFlying() ? Vehicle() : drivenVehicle()); })
        .needs(needs<stunts::needed>),
    Toggle("Drive on two wheels", stunts::balances)
        .about("While you hold R1, which is no handbrake then.")
        .needs(needs<stunts::needed>),
    Choice("Which wheels", stunts::wheels, stunts::wheelNames).needs(needs<stunts::needed>),
    Toggle("Hydraulics", stunts::hops)
        .about("L1 makes your car hop, and it leans to where the left stick points. L1 does nothing else then.")
        .needs(needs<stunts::needed>),
    Section("After a crash"),
    Toggle("Turns upright by itself", stunts::turnsOver)
        .icon(icons::carSide)
        .about("When your car has been on its side or roof for a moment.")
        .needs(needs<stunts::needed>),
    Toggle("No dents", hasNoDents)
        .about("The car you drive keeps its shape and its parts. It can still break down.")
        .needs(needs<menu::natives::vehicleDents, menu::natives::vehicleSolid, menu::natives::vehicleBreakable,
                     menu::natives::vehicleSolidParts, menu::natives::vehicleSoft, menu::natives::pedSeat>),
};

constexpr Events events = {.playEnded = [] {
    forgetMoves();
    manualGears::forget();
}};

} // namespace

const Feature drivingExtrasFeature = {
    .settings = settings, .init = forgetMoves, .frame = frame, .events = &events, .stop = stop};

const Page drivingExtrasPage = {.title = "Flying car, water and stunts", .items = items};
