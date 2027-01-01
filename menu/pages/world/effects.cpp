#include "world/effects.hpp"

#include "chaos/targets.hpp"
#include "common/common.hpp"
#include "common/picture_change.hpp"
#include "world/cloud_sets.hpp"

using namespace ol;

/* Most of it is from OpenLeonidaMenu (MIT). */

namespace {

/* --- Fireworks and money ------------------------------------------------------------------------- */

int32_t fireworks;
bool moneyRain;

constexpr const char *fireworkNames[] = {"Off", "A few", "Many", "Grand finale", nullptr};
constexpr uint32_t fireworkPauses[] = {45, 15, 6}; /* paced frames */
static_assert(count(fireworkNames) == count(fireworkPauses) + 2);

/* High up in front of the camera, so that nobody on the ground is hurt. */
void lightFireworks() {
    constexpr float ahead = 55.0F; /* metres */
    constexpr float width = 32.0F;
    constexpr float lowest = 28.0F;
    constexpr float highest = 50.0F;
    constexpr float damage = 1.0F; /* less makes them smaller */
    if (fireworks == 0 || !isEvery(fireworkPauses[fireworks - 1])) {
        return;
    }
    const Vec3 middle = Player::current().position() + (cameraForward().horizontal().normalized() * ahead);
    const Vec3 up = {.z = randomBetween(lowest, highest)};
    explodeByNobodyAt(randomAround(middle, 0.0F, width) + up, ExplosionKind::Firework, damage);
}

/* The game needs a script that the effects belong to: without one, loading and stopping them crashes it. */
void dropMoney() {
    constexpr Particle cash = Particle::named("exp_grd_breach_cash", "exp_core");
    constexpr uint32_t pause = 8;
    constexpr float radius = 10.0F; /* metres */
    constexpr float lowest = 4.0F;
    constexpr float highest = 8.0F;
    if (!moneyRain || !isEvery(pause)) {
        return;
    }
    const ScriptScope script;
    if (script && loadParticles(cash.file)) {
        const Vec3 up = {.z = randomBetween(lowest, highest)};
        burstParticleAt(cash, randomAround(Player::current().position(), 0.0F, radius) + up, 1.0F);
    }
}

/* --- Clouds and fog ------------------------------------------------------------------------------ */

int32_t clouds;
int32_t fog;

constexpr const char *cloudNames[] = {
    "Natural",   "None",  "Few",         "Scattered",      "Thin layer", "Thick layer",
    "Hurricane", "Mixed", "Heavy mixed", "Tropical storm", nullptr,
};
constexpr uint32_t cloudKeys[] = {
    0,
    textKeyOf("cloudscape_cloudless"),
    textKeyOf("cloudscape_clear"),
    textKeyOf("cloudscape_scattered_clouds"),
    textKeyOf("cloudscape_thinlayer"),
    textKeyOf("cloudscape_thicklayer"),
    textKeyOf("cloudscape_hurricane"),
    textKeyOf("cloudscape_mixed"),
    textKeyOf("cloudscape_mixed_heavy"),
    textKeyOf("cloudscape_tropical_storm"),
};
static_assert(count(cloudNames) == count(cloudKeys) + 1);

constexpr const char *fogNames[] = {
    "Off", "Dense fog", "Sea fog", "Mist", "Haze", "Heavy haze", "Dust", "Smog", "Pitch black", nullptr,
};
ShownChange fogChanges[] = {
    ShownChange(0x97f0ee9f), ShownChange(0x4d71a6c0), ShownChange(0xddc4eb33), ShownChange(0x40e2b349),
    ShownChange(0x5593fa80), ShownChange(0xacf74fc1), ShownChange(0x21b4a78a), ShownChange(0xb0ff784c),
};
static_assert(count(fogNames) == count(fogChanges) + 2);

/* --- Things in the air, and effects that stay ---------------------------------------------------- */

constexpr Particle ambient(const char *effect) {
    return Particle::named(effect, "ent_core_amb");
}

int32_t inTheAir;

constexpr const char *airNames[] = {"Off", "Fireflies", "Butterflies", "Bees", "Falling leaves", "Embers", nullptr};
constexpr Particle airParticles[] = {
    ambient("ent_amb_insects_fireflies"),        ambient("ent_amb_insects_butterflies_v1"), ambient("ent_amb_insects_bees"),
    ambient("ent_amb_veg_falling_leaves_maple"), ambient("ent_amb_fire_falling_embers"),
};
static_assert(count(airNames) == count(airParticles) + 2);

int32_t leftChoice;
bool isLeaving; /* until the file with it is there */

constexpr const char *leftNames[] = {"Fountain", "Bonfire",         "Torch",         "Sparkler", "Flare",
                                     "Smoke",    "Electric sparks", "Small lightning", "Steam",    "Snow machine",
                                     nullptr};
constexpr Particle leftParticles[] = {
    ambient("ent_amb_fountain_jet"),      ambient("ent_amb_fire_bonfire"),    ambient("ent_amb_fire_torch"),
    ambient("ent_amb_fire_sparkler"),     ambient("ent_amb_fire_flare"),      ambient("ent_amb_fire_smoke_plume"),
    ambient("ent_amb_electric_sparks"),   ambient("ent_amb_electric_crackle"), ambient("ent_amb_steam_vent"),
    ambient("ent_amb_snowmachine"),
};
static_assert(count(leftNames) == count(leftParticles) + 1);

ParticleLoop airLoop;
bool isAirOn;

constexpr int32_t mostLeft = 8;
int32_t left[mostLeft]; /* their numbers in the game */
int32_t nextLeft;       /* the oldest one makes room */

void removeLeft() {
    const ScriptScope script;
    for (int32_t &number : left) {
        if (script) {
            stopParticle(number);
        }
        number = 0;
    }
    isLeaving = false;
}

void updateAir(int32_t choice) {
    if (choice == 0 && !isAirOn) {
        return;
    }
    const ScriptScope script;
    if (script) {
        airLoop.update(choice != 0 ? &airParticles[choice - 1] : nullptr, Player::current(), 1.0F, 0);
        isAirOn = choice != 0;
    }
}

void leaveOne() {
    if (!isLeaving) {
        return;
    }
    const ScriptScope script;
    if (!script) {
        isLeaving = false;
        return;
    }
    const Particle &particle = leftParticles[leftChoice];
    if (loadParticles(particle.file)) {
        stopParticle(left[nextLeft]);
        left[nextLeft] = placeParticle(particle, Player::current().position(), 1.0F, 0);
        nextLeft = (nextLeft + 1) % mostLeft;
        isLeaving = false;
    }
}

/* --- The sea ------------------------------------------------------------------------------------- */

int32_t waves;
int32_t seaColour;
int32_t seaLevel; /* metres */

constexpr const char *waveNames[] = {"Natural", "Calm", "Light", "Medium", "Strong", "Storm", "Hurricane", nullptr};

/* What the game uses for its weathers. */
ShownChange waveChanges[] = {
    ShownChange(0xf6a16eb2), ShownChange(0x7aaf1f63), ShownChange(0xe6909055),
    ShownChange(0x9555cc53), ShownChange(0x204210f2), ShownChange(0x1f3a7411),
};
static_assert(count(waveNames) == count(waveChanges) + 2);

constexpr const char *seaNames[] = {"Natural", "Crystal clear", "Turquoise", "Deep blue", "Green", "Muddy",
                                    "Red",     "Purple",        "Milky",     "Black",     nullptr};

/* How much of red, green and blue the water swallows, and how much it throws back. */
struct SeaColour {
    float swallowed[3];
    float scattered[3];
};
constexpr SeaColour seaColours[] = {
    {.swallowed = {0.3F, 0.08F, 0.05F}, .scattered = {0.5F, 0.7F, 0.8F}},
    {.swallowed = {60.0F, 5.0F, 8.0F}, .scattered = {40.0F, 150.0F, 170.0F}},
    {.swallowed = {160.0F, 90.0F, 15.0F}, .scattered = {4.0F, 14.0F, 90.0F}},
    {.swallowed = {70.0F, 8.0F, 90.0F}, .scattered = {40.0F, 130.0F, 30.0F}},
    {.swallowed = {25.0F, 60.0F, 140.0F}, .scattered = {200.0F, 150.0F, 90.0F}},
    {.swallowed = {8.0F, 250.0F, 250.0F}, .scattered = {160.0F, 15.0F, 15.0F}},
    {.swallowed = {30.0F, 200.0F, 12.0F}, .scattered = {110.0F, 20.0F, 170.0F}},
    {.swallowed = {1.0F, 1.0F, 1.0F}, .scattered = {400.0F, 400.0F, 400.0F}},
    {.swallowed = {400.0F, 400.0F, 400.0F}, .scattered = {1.0F, 1.0F, 1.0F}},
};
static_assert(count(seaNames) == count(seaColours) + 2);

BorrowedChange seaChange(0x45c49d82, 8);

/* In the picture, the numbers of the water follow each other. */
PictureChange::Number seaNumber(int32_t place, float value) {
    return {.id = static_cast<uint32_t>(menu::values::pictureWater.get() + place), .value = value, .unknown = 0.0F};
}

void updateSeaColour() {
    if (seaColour == 0) {
        seaChange.hide(seaNumber(0, 0.0F));
        return;
    }
    const auto &[swallowed, scattered] = seaColours[seaColour - 1];
    seaChange.show({
        seaNumber(0, 1.0F),
        seaNumber(1, scattered[0]),
        seaNumber(2, scattered[1]),
        seaNumber(3, scattered[2]),
        seaNumber(4, swallowed[0]),
        seaNumber(5, swallowed[1]),
        seaNumber(6, swallowed[2]),
    });
}

constexpr IntRange levelRange = {.min = -30, .max = 60, .step = 1, .initial = 0};
int32_t sentLevel;

/* It goes for swimming and boats too. Without a choice the game is not told anything, as a mission may have its own. */
void updateSeaLevel() {
    constexpr uint32_t framesBetween = 60;
    if ((seaLevel != sentLevel || (seaLevel != 0 && isEvery(framesBetween))) && menu::natives::waterHeight.isKnown()) {
        menu::natives::waterHeight.call(static_cast<float>(seaLevel));
        sentLevel = seaLevel;
    }
}

/* --- Lights out ---------------------------------------------------------------------------------- */

int32_t lightsOut;
constexpr const char *lightsOutNames[] = {"Off", "The city", "Everything", nullptr};
constexpr int32_t everyLight = 2;

/* A test of the game that is never shown. Not all of them will do: some are switched off or have a low priority. */
BorrowedChange darkness(0x68ce9624, 7);
bool areFarLightsOut;

constexpr auto lightNeeds = listOf<borrowedChangeNeeds, menu::natives::lampsOut, menu::values::pictureGlow,
                                   menu::values::pictureLamps, menu::values::pictureLights>;

PictureChange::Number lightNumber(uint32_t id, float value) {
    return {.id = id, .value = value, .unknown = 0.0F};
}

/* The far lights of the city have a switch of their own. The game may turn it back when it loads another part of the city. */
void updateLights() {
    constexpr uint32_t framesBetween = 60;
    if (!areKnown(needs<lightNeeds>)) {
        return;
    }
    const bool isOut = lightsOut != 0;
    if (isOut != areFarLightsOut || (isOut && isEvery(framesBetween))) {
        menu::natives::lampsOut.call(isOut);
        areFarLightsOut = isOut;
    }
    const auto glow = static_cast<uint32_t>(menu::values::pictureGlow.get());
    if (!isOut) {
        darkness.hide(lightNumber(glow, 1.0F));
        return;
    }
    const auto lamps = static_cast<uint32_t>(menu::values::pictureLamps.get());
    const auto lights = static_cast<uint32_t>(menu::values::pictureLights.get());
    darkness.show({
        lightNumber(glow, 0.0F),
        lightNumber(glow + 3, 0.0F),
        lightNumber(glow + 5, 0.0F),
        lightNumber(lamps, 0.0F),
        lightNumber(lightsOut == everyLight ? lights : lamps, 0.0F),
    });
}

/* --- Light cars ---------------------------------------------------------------------------------- */

bool noGravity;
bool bouncy;

/* Parked cars do not take a speed until something wakes them. */
void setAfloat(const Entity &vehicle) {
    constexpr float height = 4.0F; /* metres */
    constexpr float upSpeed = 2.5F;
    Vec3 velocity = vehicle.velocity();
    velocity.z = vehicle.height() < height ? upSpeed : gravity * frameSeconds();
    vehicle.setVelocity(velocity);
}

void bounceUp(const Entity &vehicle) {
    constexpr float onGround = 1.2F; /* metres */
    constexpr float speed = 5.0F;
    Vec3 velocity = vehicle.velocity();
    if (velocity.z <= 0.0F && vehicle.height() < onGround) {
        velocity.z = speed;
        vehicle.setVelocity(velocity);
    }
}

/* Nothing that a mission needs. */
template <void (*use)(const Entity &entity)> void eachVehicle() {
    constexpr float radius = 60.0F; /* metres */
    eachNear(EntityKind::Vehicle, radius, [](const Entity &entity) {
        if (isFree(entity)) {
            use(entity);
        }
    });
}

void updateVehicles() {
    if (noGravity) {
        eachVehicle<setAfloat>();
    } else if (bouncy) {
        eachVehicle<bounceUp>();
        if (const Vehicle own = currentVehicle(); own && !isFree(own)) {
            bounceUp(own);
        }
    }
}

/* --- Together ------------------------------------------------------------------------------------ */

constexpr auto seaNeeds = listOf<borrowedChangeNeeds, menu::values::pictureWater>;

template <int32_t size> void showOne(ShownChange (&changes)[size], int32_t choice) {
    for (int32_t i = 0; i < size; i++) {
        changes[i].update(choice == i + 1);
    }
}

/* What only has to be told what is chosen. */
void showAll() {
    if (areKnown(needs<shownChangeNeeds>)) {
        showOne(fogChanges, fog);
        showOne(waveChanges, waves);
    }
    if (areKnown(needs<seaNeeds>)) {
        updateSeaColour();
    }
    updateSeaLevel();
    updateLights();
    cloudSets::keep(cloudKeys[clouds]);
}

void frame() {
    showAll();
    if (!Player::current() || Player::isTeleporting()) {
        return;
    }
    if (areKnown(needs<particleNeeds>)) {
        updateAir(inTheAir);
        leaveOne();
        dropMoney();
    }
    if (!isMissionOn()) {
        lightFireworks();
        updateVehicles();
    }
}

void init() {
    seaChange.reset();
    darkness.reset();
    cloudSets::reset();
    airLoop = ParticleLoop();
    isAirOn = isLeaving = areFarLightsOut = false;
    sentLevel = 0;
    for (int32_t &number : left) {
        number = 0;
    }
}

/* The numbers of the effects are of the old world. */
void forgetWorld() {
    airLoop = ParticleLoop();
    isAirOn = isLeaving = false;
    for (int32_t &number : left) {
        number = 0;
    }
    fireworks = 0;
    moneyRain = noGravity = bouncy = false;
    seaLevel = 0;
}

void stop() {
    fireworks = clouds = fog = inTheAir = waves = seaColour = seaLevel = lightsOut = 0;
    moneyRain = noGravity = bouncy = false;
    if (areKnown(needs<particleNeeds>)) {
        updateAir(0);
        removeLeft();
    }
    showAll();
}

constexpr Setting settings[] = {
    {"world_clouds", clouds, cloudNames, 0},     {"world_fog", fog, fogNames, 0},
    {"world_waves", waves, waveNames, 0},        {"world_sea_colour", seaColour, seaNames, 0},
};

constexpr Events events = {.playEnded = forgetWorld};

constexpr const OffsetId *moveNeeds = needs<nearbyNeeds, Entity::velocityNeeds, natives::entityHeight>;
constexpr const OffsetId *loopNeeds = needs<particleNeeds, natives::particlePlace>;

constexpr Item items[] = {
    Section("Sky"),
    Choice("Fireworks", fireworks, fireworkNames)
        .icon(icons::bomb)
        .pausedWhile(chaosPause)
        .needs(needs<natives::explosion>)
        .about("High in the sky in front of you. Best at night."),
    Toggle("Money rain", moneyRain)
        .icon(icons::moneyBox)
        .needs(needs<particleNeeds, natives::particleStartAt>)
        .about("Only to look at: you cannot pick up the notes."),
    Choice("Kind of clouds", clouds, cloudNames)
        .icon(icons::umbrella)
        .needs(needs<cloudSets::offsets>)
        .about("Other clouds than those of the weather. The sky changes slowly."),
    Choice("Fog and haze", fog, fogNames).icon(icons::umbrella).needs(needs<shownChangeNeeds>).about("On top of the weather that you have."),
    Section("Around you"),
    Choice("In the air", inTheAir, airNames)
        .icon(icons::star)
        .needs(needs<particleNeeds>)
        .about("It comes along with you until you choose Off. Fireflies are for the night."),
    Choice("Leave an effect here", leftChoice, leftNames)
        .icon(icons::pin)
        .onConfirm([] { isLeaving = true; })
        .needs(loopNeeds)
        .about("Cross puts it where you stand, and it stays there. Up to 8 of them."),
    Action("Remove the effects I left", removeLeft).icon(icons::cross).needs(loopNeeds),
    Section("Sea"),
    Choice("Waves", waves, waveNames).icon(icons::boat).needs(needs<shownChangeNeeds>).about("How high they are, in any weather."),
    Choice("Colour of the water", seaColour, seaNames).icon(icons::brush).needs(needs<seaNeeds>),
    Number("Water level", seaLevel, levelRange, " m")
        .icon(icons::boat)
        .needs(needs<menu::natives::waterHeight>)
        .about("Higher or lower than usual, also for boats. Dry land is often not flooded. It ends at a loading screen."),
    Section("City and vehicles"),
    Choice("Lights out", lightsOut, lightsOutNames)
        .icon(icons::lock)
        .needs(needs<lightNeeds>)
        .about("The city puts out its lamps and windows, Everything all other lights too."),
    Toggle("No gravity for vehicles", noGravity)
        .icon(icons::car)
        .pausedWhile(chaosPause)
        .needs(moveNeeds)
        .about("Those within 60 m float a few metres above the ground."),
    Toggle("Bouncy vehicles", bouncy)
        .icon(icons::car)
        .pausedWhile(chaosPause)
        .needs(moveNeeds)
        .about("Those within 60 m and yours bounce like a ball."),
};

} // namespace

const Feature effectsFeature = {.settings = settings, .init = init, .frame = frame, .events = &events, .stop = stop};

const Page effectsPage = {.title = "World effects", .items = items};
