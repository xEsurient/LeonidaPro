#pragma once

#include "common/bullet.hpp"
#include "common/fixed_list.hpp"
#include "common/topple.hpp"

/*
 * When the player shoots. The game says it with a sign that it takes away again once a frame, and that may be before the
 * menu gets to look. So a pull of the trigger while the player aims counts too, as long as the sign does not come.
 */
class ShotWatch {
  public:
    enum How : uint8_t { None, Sign, Trigger };

    /* Once a frame. `isReady` tells whether pulling the trigger would shoot: they aim, with a gun in hand. */
    How update(bool isReady, bool isAutomatic);

  private:
    static constexpr int32_t fullTrust = 3;

    int32_t trust_ = 0; /* so many pulls without the sign are forgiven, such as those with an empty gun */
    uint32_t last_ = 0; /* the frame of the last shot */
    bool isPulled_ = false;
    bool isWaiting_ = false; /* for the sign, since the last pull */
    bool saysTrigger_ = false;
    bool saysSign_ = false;
    uint32_t since_ = 0;     /* the last pull, or the last shot of an automatic gun */
};

/* A few lines in the log are enough to see what happens. */
class LogLines {
  public:
    /* Returns whether another one may be written now. */
    bool take();

  private:
    int32_t taken_ = 0;
    uint32_t last_ = 0;
};

/* Every shot of the player also hits the target, wherever the gun points. */
class SilentShots {
  public:
    static constexpr auto hitNeeds = bulletNeeds;
    static constexpr auto knockNeeds = Topple::needs;

    /* Every frame while it is on. `widest` is how far from the crosshair the target may be. */
    void shoot(bool knocksDown, float widest, bool isAiming);

    /* Every frame. Looks after those who were hit. */
    void update();

    void forget();

  private:
    /* Somebody who was hit a moment ago. */
    struct Hit {
        ol::Person person;
        int32_t health = 0; /* before */
        int32_t damage = 0;
        uint32_t since = 0;
        bool isKnock = false;

        void finish(LogLines &lines) const;
    };

    void remember(const ol::Person &person, int32_t damage, bool isKnock);

    ShotWatch watch_;
    Topple topple_;
    FixedList<Hit, 8> hits_;
    LogLines shotLines_;
    LogLines endLines_;
};
