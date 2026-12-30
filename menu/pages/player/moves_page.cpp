#include "player/moves.hpp"
#include "player/moving.hpp"

using namespace ol;
using namespace moving;

namespace {

constexpr const OffsetId *airNeeds = needs<menu::natives::pedJumping, Entity::moveNeeds, natives::entityHeight>;

constexpr Item items[] = {
    Section("Running and walking"),
    Toggle("Super run", superRun)
        .about("Click L3 while you walk. It ends when you let go of the stick or click again.")
        .needs(needs<Entity::moveNeeds, natives::entityVelocity, natives::entityHeight, natives::surfaceHeight>),
    Number("Running speed", runSpeed, runSpeedRange, " m/s"),
    Toggle("Walk through walls", throughWalls)
        .about("Walk against a wall to go through it.")
        .needs(needs<Entity::moveNeeds>),
    Toggle("Drunk walk", walksDrunk).about("You sway and stumble until you turn it off.").needs(needs<menu::natives::pedDrunk>),
    Section("Jumping"),
    Toggle("Super jump", superJump)
        .about("Every jump on foot goes as high as you set below. You land on your feet, without damage.")
        .needs(needs<menu::natives::pedJumping, Entity::moveNeeds, natives::entityHeight>),
    Number("Jump height", jumpHeight, jumpRange, " m"),
    Choice("Jump again in the air", airJumps, airJumpNames).about("Press your jump button again while you are in the air.").needs(airNeeds),
    Toggle("Dash in the air", airDash)
        .about("Square in a jump, or Cross if you jump with Square. Goes where the left stick points, once in each jump.")
        .needs(airNeeds),
    Number("Dash speed", dashSpeed, dashRange, " m/s").needs(airNeeds),
    Section("In the sky"),
    Toggle("Fly through walls", fliesFree)
        .icon(icons::plane)
        .about("Left stick to move, R2 up, L2 down, R1 fast. Takes your vehicle along.")
        .needs(needs<natives::entityMove, natives::entityFreeze, menu::natives::entityCollision, addresses::cameraForward>),
    Number("Flying speed", flySpeed, flySpeedRange, " m/s"),
    Toggle("Glide", wingsuit)
        .icon(icons::plane)
        .about("When you fall, you glide to where the camera looks. Look down to dive. Switch it off to use a parachute.")
        .needs(needs<Entity::velocityNeeds, Entity::invincibleNeeds, natives::entityHeight>),
    Action("Drop from the sky", dropFromSky)
        .about("Puts you 1200 m up, with a parachute if you have none.")
        .needs(needs<Player::teleportNeeds, Inventory::itemNeeds>),
    Section("Under water"),
    Toggle("Sink to the sea floor", sinks)
        .about("While you swim, you go down to the bottom and walk there. You do not run out of air.")
        .needs(needs<Entity::moveNeeds, Entity::velocityNeeds, menu::natives::pedSwimming, menu::natives::pedMaxBreath,
                     natives::entityHeight, menu::addresses::entityWater, values::entityId>),
    Toggle("Walk under water", walksUnderWater)
        .about("You walk on the bottom as if there were no water.")
        .needs(needs<menu::addresses::entityWater, values::entityId>),
};

} // namespace

const Page movesPage = {.title = "Moves", .items = items};
