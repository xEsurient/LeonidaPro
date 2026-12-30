#pragma once

#include "common/bullet.hpp"
#include "common/fixed_list.hpp"
#include "common/topple.hpp"
#include "weapons/aim_targets.hpp"
#include "weapons/shots.hpp"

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
    void shoot(bool knocksDown, float widest);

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

        /* By the bullet of the menu or of the gun. */
        [[nodiscard]] bool isHurtEnough() const;
        void finish(LogLines &lines) const;
    };

    /* One bullet that hits for sure, as nothing is in the way. */
    void hit(const ol::Person &person, const ol::Vehicle &ride, const ol::Vec3 &point);

    void remember(const ol::Person &person, int32_t damage, bool isKnock);

    Topple topple_;
    FixedList<Hit, 8> hits_;
    LogLines shotLines_;
    LogLines endLines_;
};
