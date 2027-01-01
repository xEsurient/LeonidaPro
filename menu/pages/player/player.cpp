#include "player/player.hpp"

#include "camera/camera.hpp"
#include "common/common.hpp"
#include "fitness/fitness.hpp"
#include "player/ignored.hpp"
#include "player/moves.hpp"
#include "player/moving.hpp"
#include "player/powers.hpp"
#include "vehicle/water_drive.hpp"

using namespace ol;
using namespace moving;

namespace moving {

bool superRun;
int32_t runSpeed;
bool superJump;
int32_t jumpHeight;
bool fliesFree;
int32_t flySpeed;
bool walksDrunk;

} // namespace moving

namespace {

bool godMode;
bool safeFalls;
bool staysUpright;
bool keepsArmour;
bool neverWanted;
bool endlessStamina;
bool endlessFocus;
bool endlessBreath;
bool staysClean;
bool invisible;
int32_t wantedStars;

constexpr IntRange starRange = {.min = 0, .max = Player::mostStars, .step = 1, .initial = 0};

/* --- Not getting hurt -------------------------------------------------------------------------- */

bool isLanding;   /* after a super jump, or in a fall with "No fall damage" */
uint32_t inTheAir; /* the last frame of that */
bool isProtected; /* one switch for all reasons, so that the end of one does not undo another */
EntitySwitch protection(isProtected, [](const Entity &entity, bool on) { entity.setInvincible(on); });
bool isBraced;     /* only for a moment */
uint32_t bracedAt; /* the frame, while it lasts */
bool isSteady;     /* for one of the two reasons */
/* Not the flag 0x419 for the same: with it on, the focus went to 0. */
EntitySwitch upright(isSteady, [](const Entity &entity, bool on) { menu::natives::pedCanRagdoll.call(entity, !on); });
bool hasAir;
EntitySwitch breath(hasAir, [](const Entity &entity, bool on) {
    constexpr float long_ = 100000.0F; /* seconds */
    constexpr float normal = -1.0F;
    menu::natives::pedMaxBreath.call(entity, on ? long_ : normal);
});
EntitySwitch hiding(invisible, [](const Entity &entity, bool on) { entity.setVisible(!on); });

void watchFall(const Player &player, bool isOnFoot) {
    constexpr float fastFall = -5.0F;
    constexpr float standing = 1.4F;
    constexpr uint32_t framesAfter = 30; /* the damage comes after touching the ground */
    const bool isInTheAir = isOnFoot && player.height() > standing;
    if (isInTheAir && (isLanding || (safeFalls && player.velocity().z < fastFall))) {
        protectLanding();
    } else if (isLanding && pacedFrames() - inTheAir > framesAfter) {
        isLanding = false;
    }
}

/* --- Moving ------------------------------------------------------------------------------------ */

/* Flying through walls. The player or their vehicle is frozen, and this moves it. */
class FreeFlight {
  public:
    void update() {
        const Player player = Player::current();
        const Vehicle vehicle = player.vehicle();
        const Entity wanted = vehicle ? Entity(vehicle) : Entity(player);
        if (!fliesFree || Player::isTeleporting() || !player.isAlive()) {
            stop();
            return;
        }
        if (moved_ != wanted) {
            stop();
            moved_ = wanted;
            place_ = moved_.position();
            menu::natives::entityCollision.call(moved_, false, 0, 1);
        }
        if (isEvery(15)) {
            moved_.setFrozen(true);
        }
        hideButtons(buttons::r2 | buttons::l2 | buttons::r1); /* or the player shoots, aims or takes cover */
        step();
        moved_.setPosition(place_);
    }

    void stop() {
        if (moved_) {
            menu::natives::entityCollision.call(moved_, true, 0, 1);
            if (!Player::isTeleporting()) { /* a teleport holds them still itself, and lets go at its end */
                moved_.setFrozen(false);
            }
            moved_.setVelocity({});
        }
        if (moved_.handle()) { /* also when it is gone, as the player falls then */
            protectLanding();
        }
        moved_ = {};
    }

  private:
    static float part(int8_t stick) {
        constexpr int32_t still = 20;
        const int32_t way = stick;
        return way > -still && way < still ? 0.0F : static_cast<float>(way) / 128.0F;
    }

    void step() {
        constexpr float fast = 4.0F;
        const Input &pad = padInput();
        const Vec3 ahead = cameraForward();
        const Vec3 side = Vec3{.x = ahead.y, .y = -ahead.x}.normalized();
        Vec3 way = (ahead * -part(pad.leftStick.y)) + (side * part(pad.leftStick.x));
        way.z += (pad.isHeld(buttons::r2) ? 1.0F : 0.0F) - (pad.isHeld(buttons::l2) ? 1.0F : 0.0F);
        const float speed = static_cast<float>(flySpeed) * (pad.isHeld(buttons::r1) ? fast : 1.0F);
        place_ += way * (speed * frameSeconds());
        place_.w = 0.0F;
    }

    Entity moved_;
    Vec3 place_;
};

FreeFlight flight;

/* --- Body --- */

/* The special ability is one of two meters of a person. */
void fillFocus(const Player &player) {
    constexpr int32_t meters = 2;
    constexpr uint32_t focusKind = 2;
    constexpr uintptr_t firstMeter = 0x70;
    constexpr uintptr_t meterFull = 0x50;
    constexpr uintptr_t meterScale = 0x54;
    constexpr uintptr_t meterKind = 0x78;
    auto *const find = menu::addresses::pedMeters.function<uintptr_t(uint32_t number)>();
    const uintptr_t object = player.object();
    const uintptr_t data = find && object != 0 ? find(memory::read<uint32_t>(object + values::entityId.get())) : 0;
    for (int32_t i = 0; data != 0 && i < meters; i++) {
        const uintptr_t meter = memory::readPointer(data + firstMeter + (static_cast<uintptr_t>(i) * sizeof(uintptr_t)));
        const float scale = meter != 0 ? memory::read<float>(meter + meterScale) : 0.0F;
        if (scale > 0.0F && memory::read<uint32_t>(meter + meterKind) == focusKind) {
            menu::natives::pedSetFocus.call(player, i, memory::read<float>(meter + meterFull) / scale);
        }
    }
}

void cleanAll(const Player &player) {
    constexpr int32_t allMarks = 17;
    menu::natives::pedCleanBlood.call(player);
    menu::natives::pedCleanMarks.call(player, allMarks, 0);
    menu::natives::pedCleanDirt.call(player);
    menu::natives::pedDry.call(player);
}

/* Only once for each person, as it starts the walk over. */
class DrunkWalk {
  public:
    static void update(const Player &player) {
        const Entity wanted = walksDrunk ? Entity(player) : Entity();
        if (wanted == whose_ || !menu::natives::pedDrunk.isKnown()) {
            return;
        }
        if (whose_) {
            menu::natives::pedDrunk.call(whose_, false, 0.0F);
        }
        if (wanted) {
            menu::natives::pedDrunk.call(wanted, true, 1.0F);
        }
        whose_ = wanted;
    }

    static void forget() { whose_ = {}; }

  private:
    static inline Entity whose_;
};

/* --- Every frame ------------------------------------------------------------------------------- */

void keepUp(const Player &player) {
    if (neverWanted && player.wantedLevel() > 0) {
        player.setWantedLevel(0);
    }
    if (keepsArmour) {
        player.refillArmour();
    }
    if (endlessStamina) {
        menu::natives::pedFillStamina.call(player, 1.0F);
    }
    if (endlessFocus) {
        fillFocus(player);
    }
    if (staysClean) {
        cleanAll(player);
    }
}

/* The leaps of Hulk are jumps too, so only one of the two carries the player up. */
void jumpAndRun(const Player &player) {
    constexpr float hulkLeap = 6.0F;   /* metres */
    constexpr float hulkSpeed = 25.0F; /* metres per second */
    const float height = superJump ? static_cast<float>(jumpHeight) : 0.0F;
    if (moves::jumpHigh(player, powers::hulk ? 0.0F : height)) {
        protectLanding();
        bracePlayer();
    }
    powers::leapHeight = height > hulkLeap ? height : hulkLeap;
    const float speed = superRun ? static_cast<float>(runSpeed) : 0.0F;
    moves::sprint(player, powers::hulk && speed < hulkSpeed ? hulkSpeed : speed);
}

void frame() {
    constexpr uint32_t keepUpFrames = 10;
    constexpr uint32_t bracedFrames = 20;
    const Player player = Player::current();
    const bool isOnFoot = !player.vehicle();
    const bool hasController = !isFlyingCamera();
    if (hasController) {
        flight.update();
    } else {
        flight.stop();
    }
    if (hasController && !fliesFree && isOnFoot && player.isAlive()) {
        jumpAndRun(player);
        moves::update(player);
        powers::update(player);
    }
    watchFall(player, isOnFoot);
    isProtected = godMode || isLanding || fliesFree || powers::hulk;
    protection.update(player);
    hiding.update(player);
    isBraced = isBraced && pacedFrames() - bracedAt < bracedFrames;
    isSteady = staysUpright || isBraced;
    upright.update(player);
    hasAir = endlessBreath || sinks || waterDrive::needsAir();
    breath.update(player);
    DrunkWalk::update(player);
    updateIgnored(player);
    if (isEvery(keepUpFrames) && player.isAlive()) {
        keepUp(player);
    }
}

void healAll() {
    const Player player = Player::current();
    player.heal();
    player.refillArmour();
}

void clean() {
    cleanAll(Player::current());
}

void applyStars() {
    if (wantedStars > 0) {
        neverWanted = false;
        worldIgnores = false;
    }
    Player::current().setWantedLevel(wantedStars);
}

/* --- The page ---------------------------------------------------------------------------------- */

constexpr Setting settings[] = {
    {"player_god", godMode, false},
    {"player_safe_falls", safeFalls, false},
    {"player_upright", staysUpright, false},
    {"player_armour", keepsArmour, false},
    {"player_never_wanted", neverWanted, false},
    {"player_world_ignores", worldIgnores, false},
    {"player_police_ignores", policeIgnores, false},
    {"player_no_crimes", noCrimes, false},
    {"player_stamina", endlessStamina, false},
    {"player_focus", endlessFocus, false},
    {"player_breath", endlessBreath, false},
    {"player_clean", staysClean, false},
    {"player_invisible", invisible, false},
    {"player_super_jump", superJump, false},
    {"player_super_run", superRun, false},
    {"player_run_speed", runSpeed, runSpeedRange},
    {"player_jump_height", jumpHeight, jumpRange},
    {"player_fly_speed", flySpeed, flySpeedRange},
    {"player_drunk", walksDrunk, false},
    {"player_police", policeChoice, policeNames, 0},
};

constexpr auto cleanNeeds = listOf<menu::natives::pedCleanBlood, menu::natives::pedCleanMarks,
                                   menu::natives::pedCleanDirt, menu::natives::pedDry>;

constexpr Item items[] = {
    Section("Lucia and Jason"),
    Submenu("Fitness and relationship", fitnessPage)
        .icon(icons::heart)
        .about("Their fitness levels and training, the criminal profile, and how well they get on."),
    Section("Health"),
    Toggle("God mode", godMode).icon(icons::heart).needs(needs<Entity::invincibleNeeds>),
    Action("Heal and refill armour", healAll).icon(icons::plus).needs(needs<Person::healthNeeds>),
    Toggle("Always full armour", keepsArmour)
        .icon(icons::lock)
        .about("Works while you wear armour.")
        .needs(needs<Person::armourNeeds>),
    Toggle("No fall damage", safeFalls).icon(icons::arrowDown).needs(needs<Entity::invincibleNeeds, natives::entityHeight>),
    Toggle("No ragdoll", staysUpright)
        .icon(icons::person)
        .about("Hits, crashes and falls do not knock you over.")
        .needs(needs<menu::natives::pedCanRagdoll>),
    Toggle("Endless stamina", endlessStamina).icon(icons::bolt).needs(needs<menu::natives::pedFillStamina>),
    Toggle("Endless focus", endlessFocus)
        .icon(icons::crosshair)
        .about("Keeps the special ability full.")
        .needs(needs<menu::addresses::pedMeters, menu::natives::pedSetFocus, values::entityId>),
    Toggle("Endless breath", endlessBreath).icon(icons::boat).needs(needs<menu::natives::pedMaxBreath>),
    Section("Police and people"),
    Toggle("Never wanted", neverWanted).icon(icons::star).needs(needs<Player::wantedNeeds>),
    Number("Wanted level", wantedStars, starRange, " stars")
        .icon(icons::starOutline)
        .about("Press Cross to use it. Missions may set their own.")
        .onConfirm(applyStars)
        .needs(needs<Player::wantedNeeds>),
    Toggle("The world ignores me", worldIgnores)
        .icon(icons::people)
        .about("People, animals and police do not mind you, nothing is a crime, and your stars go away.")
        .needs(needs<worldIgnoresNeeds>),
    Toggle("Crimes give no stars", noCrimes)
        .icon(icons::mask)
        .about("The stars you already have stay.")
        .needs(needs<menu::natives::crimesIgnore>),
    Toggle("Police ignore me", policeIgnores)
        .icon(icons::policeStation)
        .about("New crimes give no stars either. The stars you already have stay.")
        .needs(needs<policeIgnoresNeeds>),
    Choice("Police difficulty", policeChoice, policeNames)
        .icon(icons::policeStation)
        .about("How quickly the police notice, recognize and find you: Very easy to Very hard. Normal changes nothing.")
        .needs(needs<policeSkillNeeds>),
    Section("Moves and powers"),
    Submenu("Moves", movesPage)
        .icon(icons::person)
        .id("more_moves")
        .about("Super run, super jump, flying, gliding, walking through walls and under water, and a drunk walk."),
    Submenu("Special powers", powersPage).icon(icons::bolt).about("Hulk and a forcefield."),
    Section("Looks"),
    Toggle("Invisible", invisible).icon(icons::eye).needs(needs<natives::entityVisible>),
    Action("Clean blood, dirt and water", clean)
        .icon(icons::brush)
        .needs(needs<cleanNeeds>),
    Toggle("Always clean", staysClean).icon(icons::brush).needs(needs<cleanNeeds>),
};

} // namespace

void protectLanding() {
    isLanding = true;
    inTheAir = pacedFrames();
}

void bracePlayer() {
    isBraced = true;
    bracedAt = pacedFrames();
    menu::natives::pedCanRagdoll.call(Player::current(), false);
}

void forgetPerson() {
    forgetPoliceSkill();
    DrunkWalk::forget();
}

/* The person is gone with the save. */
constexpr Events playerEvents = {.playEnded = [] {
    forgetPerson();
    flight.stop();
    fliesFree = false;
    isLanding = false;
    isBraced = false;
}};

const Feature playerFeature = {.settings = settings, .init = forgetPerson, .frame = frame, .events = &playerEvents, .stop = stopFlying,
                               .clear = [] { policeChoice = 0; }};

const Page playerPage = {.title = "Player", .items = items};

void stopFlying() {
    fliesFree = false;
    flight.stop();
}

bool isFlying() {
    return fliesFree;
}
