#include "player/moves.hpp"

#include "common/common.hpp"
#include "player/moving.hpp"
#include "player/player.hpp"

using namespace ol;
using namespace moving;

/* More ways to get around on foot. Most of it comes from OpenLeonidaMenu (MIT). */

namespace moves {

int32_t slowness;
const char *const slowNames[] = {"Off", "x0.75", "x0.5", "x0.25", nullptr};

} // namespace moves

namespace moving {

int32_t airJumps;
bool airDash;
int32_t dashSpeed;
bool wingsuit;
bool throughWalls;

void dropFromSky() {
    constexpr float height = 1200.0F; /* metres */
    const Player player = Player::current();
    if (player.vehicle()) {
        showHelp("Get out of the vehicle first.");
        return;
    }
    if (player.inventory().amountOf(ItemId::Parachute) <= 0) {
        player.inventory().giveItem(ItemId::Parachute);
    }
    Vec3 position = player.position();
    position.z = height;
    Player::teleport(position);
}

} // namespace moving

namespace {



/* Where the left stick points, seen from the camera. Nothing when it is let go. */
Vec3 flatStick() {
    constexpr int32_t still = 20;
    constexpr float most = 127.0F;
    const auto part = [](int32_t stick) {
        return stick > still || stick < -still ? static_cast<float>(stick) / most : 0.0F;
    };
    const Stick stick = padInput().leftStick;
    const Vec3 ahead = cameraForward().horizontal().normalized();
    const Vec3 right = {.x = ahead.y, .y = -ahead.x};
    return ((ahead * part(-stick.y)) + (right * part(stick.x))).horizontal().normalized();
}

/* Only where something is in the way; elsewhere the player walks as always. */
void walkThrough(const Player &player) {
    constexpr float reach = 0.6F; /* metres */
    constexpr float speed = 3.0F;
    const Vec3 direction = flatStick();
    if (direction.lengthSquared() > 0.0F && !player.canMoveBy(direction * reach)) {
        player.setPosition(player.position() + (direction * (speed * frameSeconds())));
    }
}

bool isJumping(const Player &player) {
    return menu::natives::pedJumping.isKnown() && menu::natives::pedJumping.call<bool>(player);
}

/* The control scheme decides which button jumps, so this looks at what the player jumped with. */
class JumpButton {
  public:
    void update(const Player &player) {
        constexpr uint32_t mostFrames = 12; /* from the press to the jump */
        for (Press &press : presses_) {
            if (padInput().isPressed(press.button)) {
                press.frame = pacedFrames();
                press.isKnown = true;
            }
        }
        const bool jumping = isJumping(player);
        if (jumping && !wasJumping_) {
            const auto isRecent = [](const Press &press) {
                return press.isKnown && pacedFrames() - press.frame <= mostFrames;
            };
            const bool withCross = isRecent(presses_[0]);
            const bool withSquare = isRecent(presses_[1]);
            if (withCross != withSquare) {
                isSquare_ = withSquare;
                isKnown_ = true;
            }
        }
        wasJumping_ = jumping;
    }

    [[nodiscard]] bool isKnown() const { return isKnown_; }
    [[nodiscard]] uint32_t jump() const { return isSquare_ ? buttons::square : buttons::cross; }
    [[nodiscard]] uint32_t other() const { return isSquare_ ? buttons::cross : buttons::square; }

  private:
    struct Press {
        uint32_t button = 0;
        uint32_t frame = 0;
        bool isKnown = false;
    };

    Press presses_[2] = {{.button = buttons::cross}, {.button = buttons::square}};
    bool isSquare_ = false;
    bool isKnown_ = false; /* they have jumped */
    bool wasJumping_ = false;
};

JumpButton button;

/* The jump's animation decides the speed, so this carries the player up. They fall by themselves. */
class Rise {
  public:
    /* A second jump does not slow down the first one. */
    void start(float speed) { speed_ = speed > speed_ ? speed : speed_; }
    void stop() { speed_ = 0.0F; }
    [[nodiscard]] bool isRising() const { return speed_ > 0.0F; }

    void update(const Player &player) {
        if (speed_ > 0.0F) {
            const float seconds = frameSeconds();
            speed_ = player.moveBy({.z = speed_ * seconds}) ? speed_ - (gravity * seconds) : 0.0F;
        }
    }

  private:
    float speed_ = 0.0F; /* metres per second */
};

Rise rise;

constexpr float standing = 1.4F; /* metres to the ground, at most */

/* --- High jumps -------------------------------------------------------------------------------- */

class HighJump {
  public:
    bool update(const Player &player, float height) {
        const bool jumping = isJumping(player);
        if (jumping && !wasJumping_ && height > 0.0F && !isMenuOpen()) {
            rise.start(__builtin_sqrtf(2.0F * gravity * height));
            isOn_ = true;
        }
        wasJumping_ = jumping;
        isOn_ = isOn_ && (jumping || rise.isRising() || player.height() >= standing);
        return isOn_;
    }

    void stop() { isOn_ = false; }

  private:
    bool wasJumping_ = false;
    bool isOn_ = false;
};

HighJump highJump;

/* --- Fast running ------------------------------------------------------------------------------ */

/* Like the game's own sprint: a click on the stick starts it, held or not, and it lasts until the stick is let go or
 * clicked again. A person's animation decides how fast they walk, so this moves them on top of it. */
class Sprint {
  public:
    void update(const Player &player, float speed) {
        constexpr float natural = 8.0F;       /* metres per second, the most that the game's own sprint does */
        constexpr float acceleration = 40.0F; /* metres per second squared */
        readPad();
        const bool isInTheAir = isJumping(player) || player.height() >= standing;
        if (!isRunning_ || speed <= 0.0F || isMenuOpen() || padInput().isHeld(buttons::l2) || isSwimming(player)) {
            boost_ = 0.0F;
            return;
        }
        const float seconds = frameSeconds();
        const float own = player.velocity().horizontalLength();
        const float missing = speed - (own < natural ? own : natural);
        if (!isInTheAir) {
            boost_ += acceleration * seconds;
        }
        boost_ = boost_ < missing ? boost_ : missing;
        if (boost_ <= 0.0F) {
            boost_ = 0.0F;
            return;
        }
        const Vec3 way = player.forward().horizontal().normalized() * (boost_ * seconds);
        Vec3 step = way;
        if ((!isInTheAir && !followGround(player.position(), step)) || !isFree(player, step)) {
            boost_ *= 0.5F; /* a bump may be in the way only for this frame */
            return;
        }
        player.setPosition(player.position() + step);
    }

    void stop() {
        isRunning_ = false;
        boost_ = 0.0F;
    }

  private:
    static bool isSwimming(const Player &player) {
        return menu::natives::pedSwimming.isKnown() && menu::natives::pedSwimming.call<bool>(player);
    }

    void readPad() {
        constexpr int32_t moved = 40;         /* of 127 */
        constexpr uint32_t mostWaiting = 15; /* frames from the click until the stick is moved */
        const Input &pad = padInput();
        const Stick stick = pad.leftStick;
        const bool isMoving = stick.x * stick.x + stick.y * stick.y > moved * moved;
        if (pad.isPressed(buttons::l3)) {
            isRunning_ = !isRunning_;
            hasMoved_ = false;
            clickedAt_ = pacedFrames();
        }
        if (isMoving) {
            hasMoved_ = true;
        } else if (hasMoved_ || pacedFrames() - clickedAt_ > mostWaiting) {
            isRunning_ = false;
        }
    }

    /* Adds how much higher or lower the ground is at the end. False where it is too steep or not there. At an edge the
     * height stays, and they fall by themselves. */
    static bool followGround(const Vec3 &from, Vec3 &step) {
        constexpr int32_t parts = 8;
        constexpr float feet = 1.0F;   /* metres below the middle */
        constexpr float highest = 0.5F; /* of one part */
        constexpr float reach = 2.0F;  /* the ground is no further below the middle */
        float ground = 0.0F;
        if (!surfaceBelow(from, ground) || from.z - ground > reach) {
            return false;
        }
        const float start = ground;
        for (int32_t i = 1; i <= parts; i++) {
            Vec3 place = from + (step * (static_cast<float>(i) / static_cast<float>(parts)));
            place.z = ground + feet;
            float next = 0.0F;
            if (!surfaceBelow(place, next) || next - ground > highest) {
                return false;
            }
            if (ground - next > highest) {
                break;
            }
            ground = next;
        }
        step.z = ground - start;
        return !isSteep(from + step, ground, step.horizontal().normalized());
    }

    /* The step of one frame can be too short to see it. */
    static bool isSteep(const Vec3 &place, float ground, const Vec3 &way) {
        constexpr float ahead = 0.6F;   /* metres */
        constexpr float highest = 1.0F; /* over that */
        constexpr float head = 0.8F;    /* above the middle */
        float next = 0.0F;
        return surfaceBelow(place + (way * ahead) + Vec3{.z = head}, next) && next - ground > highest;
    }

    /* At the height of the chest and of the knees, as a car or a fence is lower than the chest. */
    static bool isFree(const Player &player, const Vec3 &step) {
        constexpr float heights[] = {0.3F, -0.4F}; /* from the middle */
        constexpr float beyond = 0.8F;             /* the room that the body needs */
        const float length = step.length();
        // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
        for (const float height : heights) {
            const Vec3 from = player.position() + Vec3{.z = height};
            RayEnd end;
            if (!castRay(from, from + (step * (1.0F + (beyond / length))), RayKind::Solid, player, end) || end.hit) {
                return false;
            }
        }
        return true;
    }

    bool isRunning_ = false;
    bool hasMoved_ = false;
    uint32_t clickedAt_ = 0;
    float boost_ = 0.0F; /* metres per second, on top of the animation */
};

Sprint running;

/* One dash for each jump. */
class Dash {
  public:
    void start(const Player &player) {
        constexpr float seconds = 0.4F;
        if (isUsed_) {
            return;
        }
        const Vec3 stick = flatStick();
        direction_ = stick.lengthSquared() > 0.0F ? stick : player.forward().horizontal();
        secondsLeft_ = seconds;
        isUsed_ = true;
    }

    void update(const Player &player) {
        if (secondsLeft_ > 0.0F) {
            const float distance = static_cast<float>(dashSpeed) * frameSeconds();
            secondsLeft_ = player.moveBy(direction_ * distance) ? secondsLeft_ - frameSeconds() : 0.0F;
        }
    }

  private:
    Vec3 direction_;
    float secondsLeft_ = 0.0F;
    bool isUsed_ = false;
};

Dash dash;
int32_t jumps;
bool isGliding;
uint32_t footFrame; /* the last one on foot */

void resetMovement() {
    rise.stop();
    highJump.stop();
    running.stop();
    dash = {};
    jumps = 0;
    isGliding = false;
}

/* A drive, a loading screen or a death interrupts movement on foot. */
void startOver() {
    if (frameNumber() - footFrame > 1) {
        resetMovement();
    }
    footFrame = frameNumber();
}

void moveInAir(const Player &player) {
    constexpr float onGround = 1.3F; /* metres */
    constexpr float jumpSpeed = 6.0F;
    if (!isJumping(player) && player.height() < onGround) {
        jumps = 0;
        dash = {};
        return;
    }
    dash.update(player);
    if (jumps < airJumps && padInput().isPressed(button.jump()) && !isMenuOpen()) {
        rise.start(jumpSpeed);
        jumps++;
    }
    if (airDash && !isMenuOpen() && padInput().isPressed(button.other())) {
        dash.start(player);
    }
}

/* Turns a fall into a long glide towards where the camera looks. */
void glide(const Player &player) {
    constexpr float lowest = 5.0F; /* metres */
    constexpr float speed = 35.0F; /* metres per second */
    constexpr float sinkSpeed = 5.0F;
    constexpr float fallSpeed = 4.0F; /* it starts when they fall faster than this */
    const Vec3 camera = cameraForward();
    if (player.height() < lowest) {
        isGliding = false;
        return;
    }
    isGliding = isGliding || player.velocity().z < -fallSpeed;
    if (isGliding) {
        protectLanding();
        Vec3 velocity = camera.horizontal().normalized() * speed;
        velocity.z = (camera.z < 0.0F ? camera.z * speed : 0.0F) - sinkSpeed;
        player.setVelocity(velocity);
    }
}

/* --- Slow motion ------------------------------------------------------------------------------- */

constexpr float normalSpeed = 1.0F;
float wishedSpeed = normalSpeed; /* of slowFor(), for one frame */

/* The game runs as fast as the lowest of seven numbers says, and one of them is for scripts (Xbox 0x22264d0, at the start of
 * each frame). Its own scripts set that one too, so ours has to be put back in every frame, and again after they ran. What
 * they want is remembered, and they get it afterwards. The idea to keep it is from OpenLeonidaMenu (MIT). */
class SlowMotion {
  public:
    /* Once in every frame. */
    void update(float wanted) {
        if (!isSlowed_ && wanted >= normalSpeed) {
            return;
        }
        measure();
        const float now = read(isSlowed_ ? ours_ : normalSpeed);
        const bool isOurs = isSlowed_ && now == ours_;
        if (!isOurs) {
            changesBefore_ += isSlowed_ ? 1 : 0;
            own_ = usable(now);
        }
        const float speed = wanted < own_ ? wanted : own_;
        if (!isOurs || speed != ours_ || !menu::addresses::scriptTimeScale.isKnown()) {
            menu::natives::timeScale.call(speed);
        }
        ours_ = speed;
        isSlowed_ = wanted < normalSpeed;
        if (!isSlowed_) {
            lastFrame_ = 0;
        }
    }

    /* Right after the game's main script. */
    void hold() {
        if (!isSlowed_) {
            return;
        }
        if (const float now = read(ours_); now != ours_) {
            changesAfter_++;
            own_ = usable(now);
            ours_ = ours_ < own_ ? ours_ : own_;
            menu::natives::timeScale.call(ours_);
        }
    }

    /* A loading screen, where no frame comes and no native may be called. */
    void leave() {
        if (isSlowed_ && read(normalSpeed) == ours_) {
            memory::write<float>(menu::addresses::scriptTimeScale.get(), own_);
        }
        isSlowed_ = false;
        lastFrame_ = 0;
    }

  private:
    static float read(float unknown) {
        return menu::addresses::scriptTimeScale.isKnown() ? memory::read<float>(menu::addresses::scriptTimeScale.get()) : unknown;
    }

    /* 0 stops the game, which it does for its pause menu. That is not to be given back. */
    static float usable(float speed) { return speed > 0.0F && speed <= normalSpeed ? speed : normalSpeed; }

    /* For the log, twice: whether the speed stayed, and how much time passes in the game in one of our frames. */
    void measure() {
        constexpr int32_t first = 20; /* frames */
        constexpr int32_t last = 300;
        const uint64_t time = clockMicroseconds();
        if (isSlowed_ && lastFrame_ != 0 && frames_ < last) {
            frames_++;
            real_ += static_cast<float>(time - lastFrame_) * 0.001F;
            inGame_ += frameSeconds() * 1000.0F;
            if (frames_ == first || frames_ == last) {
                tell();
            }
        }
        lastFrame_ = time;
    }

    void tell() const {
        const auto each = [this](float sum) { return static_cast<int32_t>((sum / static_cast<float>(frames_)) + 0.5F); };
        const auto percent = [](float speed) { return static_cast<int32_t>((speed * 100.0F) + 0.5F); };
        char text[240];
        TextWriter(text)
            .append("slow motion: ", frames_, " frames, now ", percent(ours_))
            .append(" percent, the game wants ", percent(own_), "; it was changed ", changesBefore_)
            .append(" times before our turn and ", changesAfter_, " times by the script; a frame is ", each(inGame_))
            .append(" ms in the game and ", each(real_), " ms long");
        log(text);
    }

    bool isSlowed_ = false;
    float ours_ = normalSpeed; /* what is there while it is slowed */
    float own_ = normalSpeed;  /* what the game wants there */
    uint64_t lastFrame_ = 0;
    int32_t frames_ = 0;
    int32_t changesBefore_ = 0;
    int32_t changesAfter_ = 0;
    float real_ = 0.0F; /* milliseconds */
    float inGame_ = 0.0F;
};

SlowMotion slowMotion;

void slowDown() {
    constexpr float speeds[] = {normalSpeed, 0.75F, 0.5F, 0.25F};
    const float chosen = speeds[moves::slowness];
    const float speed = wishedSpeed < chosen ? wishedSpeed : chosen;
    wishedSpeed = normalSpeed;
    slowMotion.update(speed);
    if (speed < normalSpeed) {
        runAfterScript([] { slowMotion.hold(); });
    }
}

constexpr Events events = {.playEnded = [] {
    wishedSpeed = normalSpeed;
    slowMotion.leave();
}};

constexpr Setting settings[] = {
    {"moves_air_jumps", airJumps, airJumpNames, 0},
    {"moves_air_dash", airDash, false},
    {"moves_dash_speed", dashSpeed, dashRange},
    {"moves_wingsuit", wingsuit, false},
};

} // namespace

namespace moves {

bool jumpHigh(const Player &player, float height) {
    startOver();
    if (Player::isTeleporting() || !menu::natives::pedJumping.isKnown()) {
        highJump.stop();
        return false;
    }
    return highJump.update(player, height);
}

void sprint(const Player &player, float speed) {
    startOver();
    if (Player::isTeleporting()) {
        running.stop();
    } else {
        running.update(player, speed);
    }
}

void update(const Player &player) {
    startOver();
    if (Player::isTeleporting()) {
        resetMovement();
        return;
    }
    if (menu::natives::pedJumping.isKnown()) {
        button.update(player);
    }
    rise.update(player);
    if (throughWalls) {
        walkThrough(player);
    }
    if (wingsuit) {
        glide(player);
    } else {
        isGliding = false;
    }
    if (!airDash) {
        dash = {};
    }
    if (airJumps != 0 || airDash) {
        moveInAir(player);
    }
}

uint32_t jumpButton() {
    return button.isKnown() ? button.jump() : buttons::square;
}

uint32_t otherButton() {
    return button.isKnown() ? button.other() : buttons::square;
}

void slowFor(float speed) {
    wishedSpeed = speed < wishedSpeed ? speed : wishedSpeed;
}

void stop() {
    slowness = 0;
    wishedSpeed = normalSpeed;
    airJumps = 0;
    throughWalls = false;
}

} // namespace moves

const Feature movesFeature = {
    .settings = settings,
    .init =
        [] {
            wishedSpeed = normalSpeed;
            slowMotion = {};
        },
    .frame = slowDown,
    .events = &events,
    .stop = moves::stop,
};
