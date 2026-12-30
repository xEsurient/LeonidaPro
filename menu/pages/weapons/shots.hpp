#pragma once

#include "common/fixed_list.hpp"

#include "ol/ol.hpp"

/*
 * When the player shoots. The game says it with a sign that it takes away again once a frame, and that may be before the
 * menu gets to look, even right after the game's script. So a pull of the trigger while the player aims counts too, and at once
 * after some pulls without the sign.
 */
class ShotWatch {
  public:
    enum How : uint8_t {
        None,
        Sign,
        Trigger,
        Extra, /* one of the menu, such as with rapid fire: the gun itself did not shoot */
    };

    /* Once a frame. `isReady` tells whether pulling the trigger would shoot: they aim, with a gun in hand. */
    How update(bool isReady, bool isAutomatic);

    /* The menu shoots in this frame, which may bring the sign too. */
    void expectOwn();

  private:
    static constexpr int32_t fullTrust = 3;
    static constexpr int32_t fullTries = 3;

    How countTrigger();

    int32_t trust_ = 0; /* so many pulls without the sign are forgiven, such as those with an empty gun */
    int32_t tries_ = fullTries; /* so many pulls still wait for the sign without trust in it, and count after that */
    uint32_t last_ = 0; /* the frame of the last shot */
    bool isPulled_ = false;
    bool isWaiting_ = false; /* for the sign, since the last pull */
    bool wasSign_ = false;
    bool hasCounted_ = false; /* the last shot was only a pull, and its sign may still come */
    bool saysTrigger_ = false;
    bool saysSign_ = false;
    uint32_t since_ = 0;     /* the last pull, or the last shot of an automatic gun */
};

/* What a shot hits, for all that does something with it. */
struct ShotHit {
    ol::Entity entity; /* a vehicle, a person or an object, and empty for the world */
    ol::Vec3 place;
};

/* The shots of the player, for silent shots, the triggerbot and the Bullets page. They ask the game only once a frame, and see
 * the same shot. The aimbot comes first, so that the others know whom a silent shot found. */
class PlayerShots {
  public:
    /* Aims with L2, which is the brake for who drives. */
    [[nodiscard]] bool isAiming();

    /* Aims with a gun, and the menu is closed. */
    [[nodiscard]] bool isReady();

    [[nodiscard]] ol::Weapon weapon();
    [[nodiscard]] ShotWatch::How now();

    /* What is under the crosshair, or nullptr when the game gave no answer. */
    [[nodiscard]] const ol::RayEnd *crosshair();

    /* The menu shot at this in this frame, and not where the crosshair is. */
    void shotAt(const ShotHit &hit);

    /* False when nothing was hit. */
    [[nodiscard]] bool findHit(ShotHit &hit);
    [[nodiscard]] bool wasShotAt();

    /* The game sees R2 pulled all the way, so the gun shoots as for the player. Call it in every frame in which it should be
     * so. */
    void pullTrigger();

    /* By the player, or by the menu since the last frame. */
    [[nodiscard]] bool isTriggerPulled() const;

    void forget() { *this = {}; }

  private:
    void begin();

    ShotWatch watch_;
    uint32_t frame_ = 0;
    uint32_t lastExtra_ = 0;
    uint32_t pulledUntil_ = 0; /* by the menu */
    bool hasBegun_ = false;
    bool isAiming_ = false;
    bool isReady_ = false;
    bool hasShot_ = false; /* `how_` is known */
    bool hasRay_ = false;
    bool isRayKnown_ = false;
    bool hasHit_ = false;
    ShotWatch::How how_ = ShotWatch::None;
    ol::Weapon weapon_ = ol::Weapon::None;
    ol::RayEnd ray_;
    ShotHit hit_;
};

extern PlayerShots playerShots;

/* Guns that go on shooting while the trigger is held. */
bool isAutomatic(ol::Weapon weapon);

/* What the menu may shoot more often with: every gun but rocket and grenade launchers. */
bool isForManyShots(ol::Weapon weapon);

/* The rows of the Bullets page that others have to know about. */
extern bool sleepBullets;
extern bool oneShotKill;
extern bool rapidFire;
