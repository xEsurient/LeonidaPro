#pragma once

#include "common/fixed_list.hpp"

/* Whom the aimbot may aim at, and where on the screen they are. */

/* A way to turn, in radians. */
struct Turn {
    float left = 0.0F; /* the heading grows to the left */
    float up = 0.0F;

    [[nodiscard]] float size() const { return __builtin_sqrtf((left * left) + (up * up)); }
};

/* From minus to plus half a turn. */
float withinHalfTurn(float angle);

/* Where the camera is and looks. */
class Gaze {
  public:
    static Gaze now();

    [[nodiscard]] const ol::Vec3 &place() const { return place_; }
    [[nodiscard]] float heading() const { return heading_; }
    [[nodiscard]] float pitch() const { return pitch_; }

    /* From the player to the camera. */
    [[nodiscard]] const ol::Vec3 &arm() const { return arm_; }

    /* What to add to the heading and the pitch to look at a place. */
    [[nodiscard]] Turn turnTo(const ol::Vec3 &point) const;

    /* A turn that is meant for a place, and a little more of it: the camera is behind the player and goes around them
     * when it turns, so the place moves on in the picture. */
    [[nodiscard]] Turn aroundPlayer(const Turn &turn, const ol::Vec3 &point) const;

    /* The same turn as it looks on the screen: up high, a turn of the heading moves the picture less. */
    [[nodiscard]] Turn onScreen(const Turn &turn) const { return {.left = turn.left * flatness_, .up = turn.up}; }

  private:
    ol::Vec3 place_;
    ol::Vec3 arm_;
    float heading_ = 0.0F;
    float pitch_ = 0.0F;
    float flatness_ = 1.0F;
};

/* What of somebody can be aimed at. */
enum class Spot : uint8_t {
    Head,
    Body,
    Pelvis,
    LeftArm,
    RightArm,
    LeftLeg,
    RightLeg,
    /* Of the vehicle that they sit in. The wheels are in the order of the game's numbers for them. */
    FrontLeftWheel,
    FrontRightWheel,
    MiddleLeftWheel,
    MiddleRightWheel,
    RearLeftWheel,
    RearRightWheel,
    Engine,
    Tank,
    End,
};

inline constexpr int32_t spotCount = static_cast<int32_t>(Spot::End);
inline constexpr int32_t personSpots = static_cast<int32_t>(Spot::FrontLeftWheel); /* these come first */

/* What the player wants to aim at, as in aimPartNames. */
enum class AimPart : int32_t { Head, Body, Nearest };

/* What to do about people in vehicles, as in rideAimNames. */
enum class RideAim : int32_t { Person, VehicleFirst, OnlyVehicle };

/* What of the vehicle, as in ridePartNames. */
enum class RidePart : int32_t { Automatic, Tyres, Engine, Tank };

struct TargetRules {
    int32_t part = 0; /* one of aimPartNames */
    bool animals = false;
    bool police = true;
    bool inVehicles = true;
    bool enemiesOnly = false;
    bool onlySeen = true; /* not through walls */
    int32_t reach = 0; /* metres */
    int32_t rideAim = 0;  /* one of rideAimNames */
    int32_t ridePart = 0; /* one of ridePartNames */
};
extern TargetRules targetRules;
extern const char *const aimPartNames[];
extern const char *const rideAimNames[];
extern const char *const ridePartNames[];

struct Target {
    static constexpr float never = 1000.0F;

    ol::Person person;
    ol::Vehicle ride; /* what they sit in, or empty */
    ol::Vec3 point;          /* where to aim */
    Turn turn;               /* to look where it will be */
    Turn motion;             /* the part of it that is only for what moves until then */
    float angle = 0.0F;      /* from the crosshair */
    float distance = 0.0F;   /* metres */
    float unchecked = never; /* seconds since the last look for walls */
    float unseen = never;    /* seconds since nothing was in the way */
    float quiet = never;     /* seconds since they shot at the player */
    bool isEnemy = false;

    Spot spot = Spot::Head;       /* that is aimed at */
    Spot wanted = Spot::Head;     /* that should be, when nothing is in the way */
    bool hasSpot = false;         /* the first look chooses it */
    bool triesOthers = false;     /* the next look is for another spot than the wanted one */
    float freeFor = 0.0F;         /* seconds that the wanted one can be seen without a break */
    float looked[spotCount] = {}; /* seconds since the last look for walls, for each spot */
    float seen[spotCount] = {};   /* seconds since nothing was in the way */
    int16_t bones[spotCount] = {}; /* 0 until one is needed, then 1 for none, or its number and 2 */

    bool isRideFriendly = false; /* the player's, or a friend sits in it too */
    bool aimsAtRide = false;     /* and not at the person */
    bool isOver = false;         /* only the vehicle is wanted, and it is broken */
    bool knowsTyres = false;     /* whether these can burst */
    uint32_t broken = 0;         /* a bit for each spot of the vehicle that needs no more shots */
    float stoodFor = 0.0F;       /* seconds that the vehicle hardly moves */
    float sinceTurn = never;     /* seconds since it went from the vehicle to the person, or back */

    ol::Vec3 lead;     /* how far they or the vehicle come until the picture is drawn, as the camera sees it */
    ol::Vec3 place;    /* in the last frame */
    ol::Vec3 step;     /* from the one before it */
    bool hasPlace = false;
    bool hasStep = false;
    float pace = 0.0F; /* metres per second over the ground */

    /* Somebody of whom nothing is known yet. */
    static Target of(const ol::Person &person);

    /* Where a spot is. False when they do not have it. */
    bool find(Spot place, ol::Vec3 &out);

    /* Going behind a wall for a moment does not count. */
    [[nodiscard]] bool isVisible() const { return !isOver && unseen < 0.5F; }

    /* As an angle on the screen. */
    [[nodiscard]] float halfWidth() const { return 0.25F / (distance + 0.5F); }

    void aimFrom(const Gaze &gaze);

    /* What is known about the vehicle ends with another one. */
    void sitIn(const ol::Vehicle &vehicle);

    /* Every frame, with what the camera moved since the last one without what turning did. */
    void move(const ol::Vec3 &cameraStep, float seconds);

    /* On their own feet. */
    [[nodiscard]] bool isRunning() const;

    /* The smaller, the better: near the crosshair, near the player, and rather who is dangerous. */
    [[nodiscard]] float rank() const;
};

/*
 * The people around the crosshair. Looking for them and for walls takes the game some time, so a crowd is spread over
 * several frames.
 */
class TargetList {
  public:
    void clear();

    /* Call it in every frame in which the list is used. `widest` is how far from the crosshair somebody may be. */
    void update(const Gaze &gaze, float widest, float seconds);

    /* Keeps an eye on somebody: they stay in the list wherever the crosshair goes, and walls are looked for more
     * often. An empty one ends it. */
    void follow(const ol::Person &person) { followed_ = person; }

    /* Whom it follows. nullptr when they are dead, too far away or not wanted any more. */
    [[nodiscard]] Target *followed();

    /* The best one that can be seen, or nullptr. The followed one is preferred to others that are about as good. Those
     * near the player may be further from the crosshair by half their width. */
    [[nodiscard]] Target *best(float widest);

    /* The next one besides the followed one in a direction on the screen, or nullptr. The direction is one long. */
    [[nodiscard]] Target *nextTo(const Turn &from, const Turn &direction, const Gaze &gaze);

    /* At once, for a shot. Returns nullptr when nobody can be seen. */
    [[nodiscard]] Target *findNow(const Gaze &gaze, float widest);

  private:
    static constexpr int32_t most = 16;

    void search(const Gaze &gaze, float widest);
    void move(const Gaze &gaze, float seconds);
    /* Returns nullptr when nobody has to be looked at now. */
    [[nodiscard]] Target *nextToCheck();

    FixedList<Target, most> targets_;
    float untilSearch_ = 0.0F;
    /* What the camera moved since the last frame, besides going around the player. */
    ol::Vec3 cameraStep(const Gaze &gaze);

    Gaze before_; /* in the last frame */
    bool hasGaze_ = false;
    ol::Person followed_;
};

/* Whether somebody under the crosshair may be shot at: the same rules, friends and walls as for the aimbot. */
bool canShootAt(const ol::Person &person, const ol::Vec3 &point);

/* Writes what was in the way of the last ones to the log. */
void logSight();
void forgetSight();

/* What it takes to aim at vehicles. */
inline constexpr auto rideNeeds =
    ol::listOf<ol::natives::entityBone, menu::natives::entityBonePosition, menu::natives::vehicleTyreBurst,
               menu::natives::vehicleTyresCanBurst, menu::natives::vehicleEngineHealth,
               menu::natives::vehicleTankHealth, ol::natives::entityVelocity>;
