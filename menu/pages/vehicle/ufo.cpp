#include "vehicle/ufo.hpp"

#include "camera/camera.hpp"
#include "common/common.hpp"
#include "common/sound_loop.hpp"
#include "common/sound_volume.hpp"
#include "player/player.hpp"

using namespace ol;

namespace {

/* The only saucer known in the game, from its package of lamps. On the console it is black. */
constexpr uint64_t saucerModel = hashOf("prop_am_light_ufo_01a");
static_assert(saucerModel == 0x0fe0916fd0a26a71);

/* The helicopter comes first and the player sits in it, as the saucer is put around it. */
enum class Step : uint8_t { None, Helicopter, Boarding, Seated, Saucer, Flying };

Step step;
Vehicle helicopter;
bool isOwn;         /* the player had it before */
bool isUnwanted;    /* it was stopped while something still loads */
uint32_t boardedAt; /* the frame in which they were told to get in */
Shell saucer;       /* around the helicopter */
int32_t height;     /* metres that it sits higher than the menu thinks is right */
int32_t usedHeight; /* the one it has */
uint32_t cameAt;    /* the frame, until its place was checked */

/* The game has no sound for a saucer. The hum is the one that it has under water. */
enum class Noise : uint8_t { Off, Hum, Helicopter };

int32_t noise;
constexpr const char *noiseNames[] = {"Off", "Deep hum", "Helicopter", nullptr};
SoundLoop hum({.set = textKeyOf("underwater_sounds"), .sound = 0x88ab7c5c});

enum class Shine : uint8_t { Off, White, Green, Blue, Red };

int32_t shine;
int32_t brightness;
constexpr const char *shineNames[] = {"Off", "White", "Green", "Blue", "Red", nullptr};
constexpr IntRange heightRange = {.min = -40, .max = 40, .step = 1, .initial = 0};
constexpr IntRange brightnessRange = {.min = 1, .max = 50, .step = 1, .initial = 10};

float widthOf(const Bounds &bounds) {
    const Vec3 size = bounds.max - bounds.min;
    return size.x > size.y ? size.x : size.y;
}

/* The middle of its body around the middle of the helicopter. The size of a lamp can reach far below it, to where its
 * light goes, and a saucer is flat: so the body is looked for at the top. */
Shell::Place placeOf(const Bounds &bounds) {
    constexpr float flat = 0.35F; /* of the width, at most */
    const float tall = bounds.max.z - bounds.min.z;
    const float most = widthOf(bounds) * flat;
    const float body = tall < most ? tall : most;
    return {.offset = {
                .x = (bounds.min.x + bounds.max.x) * -0.5F,
                .y = (bounds.min.y + bounds.max.y) * -0.5F,
                .z = (body * 0.5F) - bounds.max.z + static_cast<float>(usedHeight),
            }};
}

int32_t centimetres(float metres) {
    return static_cast<int32_t>(metres * 100.0F);
}

void note(const char *what, const Vec3 &first, const Vec3 &second) {
    char text[160];
    TextWriter(text).append("ufo: ", what, " ", centimetres(first.x), " ", centimetres(first.y), " ", centimetres(first.z), " and ",
                            centimetres(second.x), " ", centimetres(second.y), " ", centimetres(second.z), " cm");
    log(text);
}

/* Whether it is where it should be. Otherwise the game may do it, and loader.log tells how both went. */
void checkPlace() {
    constexpr uint32_t settled = 60; /* frames */
    if (cameAt == 0 || pacedFrames() - cameAt < settled) {
        return;
    }
    cameAt = 0;
    constexpr float near = 3.0F; /* metres; the middle of the model can be beside its body */
    const Shell::Place place = placeOf(propBounds(saucer.object()));
    const Vec3 is = saucer.object().position() - helicopter.position();
    note(saucer.isAttached() ? "attached, wanted and is" : "moved along, wanted and is", place.offset, is);
    if (!saucer.isAttached() && is.length() > place.offset.length() + near) {
        saucer.attach(place);
        cameAt = pacedFrames(); /* once more, for the log */
    }
}

struct Tone {
    int32_t red = 0;
    int32_t green = 0;
    int32_t blue = 0;
};

constexpr auto lampNeeds = listOf<menu::natives::lampsColor, menu::natives::lampsStrength, menu::natives::lampsReach>;

constexpr Tone tones[] = {{}, {255, 244, 225}, {90, 255, 120}, {90, 150, 255}, {255, 70, 50}};
static_assert(count(tones) == count(shineNames) - 1);

/* What the game calls strength is 100 to 700 for its own lamps, which light up a few metres. So the row goes from far
 * below that to far above it. */
float strength() {
    constexpr float perStep = 10.0F;
    const auto steps = static_cast<float>(brightness);
    return shine == static_cast<int32_t>(Shine::Off) ? 0.0F : steps * steps * perStep;
}

/* The saucer has lamps of its own, as its model is a lamp. They keep what they are told, but come some frames later than
 * the model. */
void lightLamps() {
    constexpr float reach = 20.0F; /* metres */
    if (!isEvery(15) || !areKnown(needs<lampNeeds>)) {
        return;
    }
    const Tone tone = tones[shine];
    menu::natives::lampsColor.call(saucer.object(), tone.red, tone.green, tone.blue);
    menu::natives::lampsReach.call(saucer.object(), reach);
    menu::natives::lampsStrength.call(saucer.object(), strength());
}

/* The game shows a light for one frame. These stand around the body, as one inside of it would not reach its outside. */
void lightUp(const Vec3 &position) {
    if (shine == static_cast<int32_t>(Shine::Off) || !menu::natives::light.isKnown()) {
        return;
    }
    constexpr float outside = 3.0F; /* metres */
    constexpr float smallest = 6.0F;
    constexpr float largest = 40.0F;
    const float half = widthOf(propBounds(saucer.object())) * 0.5F;
    const float away = (half < smallest ? smallest : half > largest ? largest : half) + outside;
    const Vec3 middle = position + Vec3{.z = static_cast<float>(usedHeight)};
    const Vec3 ways[] = {{.x = away, .z = outside}, {.x = -away, .z = outside}, {.y = away, .z = outside},
                         {.y = -away, .z = outside}, {.z = away},               {.z = -away}};
    const Tone tone = tones[shine];
    for (const Vec3 &way : ways) {
        menu::natives::light.call(middle + way, tone.red, tone.green, tone.blue, away * 2.0F, strength());
    }
}

/* The game cannot silence a single helicopter. */
SoundVolume helicopterSounds[] = {SoundVolume("vehicles_helis"), SoundVolume("vehicles_helis_rotor")};

/* Every frame while it flies. */
void makeNoise() {
    constexpr float quieter = 0.4F;
    const auto chosen = static_cast<Noise>(noise);
    for (SoundVolume &sounds : helicopterSounds) {
        sounds.set(chosen == Noise::Helicopter ? quieter : 0.0F);
    }
    if (areKnown(needs<SoundLoop::needs>)) {
        hum.setOn(chosen == Noise::Hum);
    }
}

/* --- Flying it --------------------------------------------------------------------------------- */

/* On firmware 14.42 the helicopter did not follow the controls any more with the saucer around it, for a reason that is not
 * known. So the game's flying is not used: it is held in the air, and this moves it to where the left stick points. */
class Hover {
  public:
    void start() {
        constexpr float metres = 5.0F;
        isHolding_ = false;
        lift_ = metres;
        speed_ = {};
    }

    void update() {
        if (Player::isTeleporting() || isFlying() || isFlyingCamera()) { /* those move or hold it too */
            isHolding_ = false;
            return;
        }
        constexpr float held = 3.0F; /* metres; further away, something else moved it */
        if (!isHolding_ || helicopter.distanceTo(place_) > held) {
            helicopter.setFrozen(true);
            place_ = helicopter.position();
            speed_ = {};
            isHolding_ = true;
        }
        if (isEvery(15)) {
            helicopter.setFrozen(true);
        }
        /* Or the helicopter shoots and turns. */
        hideButtons(buttons::r2 | buttons::l2 | buttons::r1 | buttons::l1 | buttons::square | buttons::cross);
        move();
        helicopter.setVelocity({});
        helicopter.setPosition(place_);
        const Vec3 ahead = cameraForward().horizontal();
        if (ahead.lengthSquared() > 0.0F) {
            helicopter.turnTo(ahead); /* the game's camera stays behind it */
        }
    }

    void stop() {
        if (isHolding_ && helicopter) {
            helicopter.setFrozen(false);
            helicopter.setVelocity({});
        }
        isHolding_ = false;
    }

    /* Where the helicopter goes in this frame, as it may only be there in the next. */
    [[nodiscard]] Vec3 position() const { return isHolding_ ? place_ : helicopter.position(); }

  private:
    static float part(int8_t stick) {
        constexpr int32_t still = 20;
        const int32_t way = stick;
        return way > -still && way < still ? 0.0F : static_cast<float>(way) / 128.0F;
    }

    void move() {
        constexpr float usual = 40.0F; /* metres per second */
        constexpr float fast = 3.0F;
        constexpr float upwards = 15.0F;
        constexpr float quick = 4.0F; /* how soon it has the speed it should have */
        constexpr float highest = 2000.0F;
        const Input &pad = padInput();
        const float seconds = frameSeconds();
        const Vec3 ahead = cameraForward().horizontal().normalized();
        const Vec3 side = {.x = ahead.y, .y = -ahead.x};
        Vec3 wanted = (ahead * -part(pad.leftStick.y)) + (side * part(pad.leftStick.x));
        wanted = wanted * (usual * (pad.isHeld(buttons::r1) ? fast : 1.0F));
        wanted.z = upwards * ((pad.isHeld(buttons::r2) ? 1.0F : 0.0F) - (pad.isHeld(buttons::l2) ? 1.0F : 0.0F));
        if (pad.isHeld(buttons::l2)) {
            lift_ = 0.0F;
        } else if (lift_ > 0.0F && wanted.z <= 0.0F) { /* off the ground by itself */
            wanted.z = lift_ < upwards / 3.0F ? lift_ : upwards / 3.0F;
            lift_ -= speed_.z * seconds;
        }
        const float share = quick * seconds < 1.0F ? quick * seconds : 1.0F;
        speed_ += (wanted - speed_) * share;

        const Bounds bounds = propBounds(saucer.object());
        const float room = bounds.max.x - bounds.min.x > 0.0F ? (bounds.max.x - bounds.min.x) * 0.5F : 2.0F;
        const Vec3 flat = speed_.horizontal() * seconds;
        if (isFree(flat, room)) {
            place_ += flat;
        } else {
            speed_ = {.z = speed_.z};
        }
        constexpr float below = 2.5F; /* metres; the wheels are lower than the middle */
        const Vec3 up = {.z = speed_.z * seconds};
        if (isFree(up, below) && (up.z <= 0.0F || place_.z < highest)) {
            place_ += up;
        } else {
            speed_.z = 0.0F;
            lift_ = 0.0F;
        }
        place_.w = 0.0F;
    }

    [[nodiscard]] bool isFree(const Vec3 &way, float room) const {
        const float length = way.length();
        if (length < 0.0001F) {
            return true;
        }
        RayEnd end;
        return castRay(place_, place_ + (way * (1.0F + (room / length))), RayKind::Solid, helicopter, end) &&
               (!end.hit || (end.entity.handle() && end.entity == saucer.object()));
    }

    bool isHolding_ = false;
    float lift_ = 0.0F; /* metres it still goes up at the start */
    Vec3 place_;
    Vec3 speed_; /* metres per second */
};

Hover hover;

/* --- Coming and going -------------------------------------------------------------------------- */

/* The helicopter looks like one again. It stays when it was there before or when the player is in it. */
void end() {
    constexpr float nearGround = 7.0F;    /* metres */
    constexpr int32_t timeToLeave = 240; /* frames */
    for (SoundVolume &sounds : helicopterSounds) {
        sounds.reset();
    }
    hum.setOn(false);
    hover.stop();
    saucer.takeOff();
    const Vehicle left = helicopter;
    if (left && left == Player::current().vehicle()) {
        left.startEngine();
        if (step == Step::Flying && left.height() < nearGround) {
            left.putOnGround();
        }
        if (!isOwn) { /* not while they fly on in it */
            Scheduler::later({.frames = timeToLeave}, [left] { left.remove(); });
        }
    } else if (!isOwn) {
        left.remove();
    }
    helicopter = {};
    step = Step::None;
    isUnwanted = false;
}

void fail() {
    showHelp("The UFO did not load. Try again.");
    end();
}

void saucerCame(const Entity &prop) {
    if (!prop) {
        if (isUnwanted) {
            end();
        } else {
            fail();
        }
    } else if (isUnwanted || !helicopter || Player::current().vehicle() != helicopter) {
        prop.remove();
        end();
    } else {
        const Bounds bounds = propBounds(prop);
        usedHeight = height;
        saucer.put(prop, helicopter);
        cameAt = pacedFrames();
        note("size from and to", bounds.min, bounds.max);
        step = Step::Flying;
        hover.start();
        makeNoise();
        showHelp("Left stick to fly, R2 up, L2 down, R1 fast. Triangle near the ground to get out.");
    }
}

void helicopterCame(const Vehicle &vehicle, VehicleResult /*result*/) {
    helicopter = vehicle;
    if (isUnwanted) {
        end();
    } else if (!vehicle) {
        fail();
    } else {
        Player::current().enter(vehicle);
        boardedAt = pacedFrames();
        step = Step::Boarding;
    }
}

bool isHelicopter(const Vehicle &vehicle) {
    const VehicleInfo *const info = vehicle ? infoOf(static_cast<VehicleModel>(vehicle.model())) : nullptr;
    return info && info->kind == VehicleKind::Helicopter;
}

void askForHelicopter() {
    constexpr float distance = 8.0F; /* metres */
    const Player player = Player::current();
    isOwn = isHelicopter(player.vehicle());
    if (isOwn) {
        helicopter = player.vehicle();
        step = Step::Seated;
        return;
    }
    const Vec3 forward = player.forward().horizontal();
    const VehicleRequest request = {
        .model = VehicleModel::Buzzard,
        .position = player.position() + (forward * distance),
        .forward = forward,
    };
    if (requestVehicle(request, helicopterCame)) {
        step = Step::Helicopter;
    } else {
        showHelp("Another vehicle is still loading. Try again in a moment.");
    }
}

/* Waits above, where it touches nothing. */
void askForSaucer() {
    constexpr Vec3 above = {.z = 30.0F}; /* metres */
    if (requestProp({.model = saucerModel, .position = helicopter.position() + above, .forward = helicopter.forward()},
                    saucerCame)) {
        step = Step::Saucer;
    }
}

/* Once they sit in it, or else an empty helicopter would become invisible. */
void waitForPilot() {
    constexpr uint32_t patience = 150; /* frames; the base gives up before that, and says so */
    if (Player::current().vehicle() == helicopter) {
        step = Step::Seated;
    } else if (pacedFrames() - boardedAt > patience) {
        end();
    }
}

void fly() {
    constexpr float nearGround = 7.0F; /* metres */
    if (Player::current().vehicle() != helicopter || !saucer.object()) {
        end();
        return;
    }
    const bool leaves = padInput().isPressed(buttons::triangle) && !isMenuOpen();
    if (helicopter.height() >= nearGround) {
        hideButtons(buttons::triangle); /* before it is pressed, as they would jump out */
        if (leaves) {
            showHelp("Go lower to get out: hold L2.");
        }
    } else if (leaves) {
        end(); /* and the game sees the button, so they get out */
        return;
    }
    if (isEvery(15)) {
        saucer.keep();
    }
    if (usedHeight != height) {
        usedHeight = height;
        if (saucer.isAttached()) {
            saucer.attach(placeOf(propBounds(saucer.object())));
        }
        cameAt = pacedFrames();
    }
    hover.update();
    saucer.follow(hover.position(), placeOf(propBounds(saucer.object())));
    lightLamps();
    lightUp(hover.position());
    makeNoise();
    checkPlace();
}

void frame() {
    if (step == Step::None) {
        hum.setOn(false); /* when that could not be done before */
    }
    if (step == Step::None || step == Step::Helicopter) {
        return;
    }
    if (!helicopter || !Player::current().isAlive()) {
        if (step == Step::Saucer) {
            isUnwanted = true; /* it still comes */
        } else {
            end();
        }
    } else if (step == Step::Boarding) {
        waitForPilot();
    } else if (step == Step::Seated) {
        askForSaucer();
    } else if (step == Step::Flying) {
        fly();
    }
}

void reset() {
    step = Step::None;
    isUnwanted = false;
    helicopter = {};
    saucer.forget();
    hover = {};
    cameAt = 0;
}

constexpr Setting settings[] = {
    {"ufo_height", height, heightRange},
    {"ufo_sound", noise, noiseNames, static_cast<int32_t>(Noise::Hum)},
    {"ufo_light", shine, shineNames, static_cast<int32_t>(Shine::White)},
    {"ufo_brightness", brightness, brightnessRange},
};

constexpr Item items[] = {
    Action("Fly a UFO", callUfo)
        .icon(icons::plane)
        .about("Puts you in one. Left stick to fly, R2 up, L2 down, R1 fast, Triangle near the ground to get out.")
        .needs(needs<ufoNeeds>),
    Action("Leave the UFO", leaveUfo)
        .about("It becomes a helicopter, which you can fly on or land. The other helicopters have their sound again.")
        .needs(needs<ufoNeeds>),
    Section("How it looks and sounds"),
    Number("Height of the saucer", height, heightRange, " m")
        .about("When it sits above you, go below 0 until you are in the middle of it. Also while you fly.")
        .needs(needs<ufoNeeds>),
    Choice("Sound", noise, noiseNames)
        .about("The game has none for a saucer. The hum is what you hear under water.")
        .needs(needs<ufoNeeds, SoundLoop::needs>),
    Choice("Light on the saucer", shine, shineNames)
        .about("It is dark by itself. This turns on its lamps and puts lights around it while you fly.")
        .needs(needs<ufoNeeds, menu::natives::light>),
    Number("Brightness", brightness, brightnessRange).needs(needs<ufoNeeds, menu::natives::light>),
};

} // namespace

const Page ufoPage = {.title = "UFO", .items = items};

void callUfo() {
    if (step == Step::Flying) {
        showHelp("You are in it already.");
    } else if (step == Step::None) {
        stopFlying(); /* through walls, which would move it too */
        askForHelicopter();
    } else {
        isUnwanted = false;
        showHelp("It is on its way.");
    }
}

void leaveUfo() {
    if (step == Step::None) {
        showHelp("You have no UFO.");
    } else {
        stopUfo();
    }
}

void stopUfo() {
    if (step == Step::Helicopter || step == Step::Saucer) {
        isUnwanted = true;
    } else if (step != Step::None) {
        end();
    }
}

constexpr Events ufoEvents = {.playEnded = [] {
    for (SoundVolume &sounds : helicopterSounds) {
        sounds.reset();
    }
    hum.setOn(false);
    hover.stop();
    if (step == Step::Flying) {
        saucer.takeOff();
    }
    if (helicopter && !isOwn) { /* no other save, so it would stand there for ever. Waits until the player is back */
        Scheduler::later({.frames = 1}, [left = helicopter] {
            if (left != Player::current().vehicle()) {
                left.remove();
            }
        });
    }
    reset();
}};

const Feature ufoFeature = {.settings = settings, .init = reset, .frame = frame, .events = &ufoEvents, .isBusy = [] {
                                return step != Step::None || hum.isOn();
                            }, .stop = stopUfo};
