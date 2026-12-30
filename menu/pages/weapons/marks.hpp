#pragma once

#include "common/fight.hpp"
#include "common/fixed_list.hpp"
#include "common/skeleton.hpp"

/* Whom and what the ESP marks, with what is known about each. */

enum class MarkKind : uint8_t { Person, Friend, Police, Gang, Enemy, Animal, Vehicle };

struct MarkRules {
    bool people = false;
    bool vehicles = false;
    bool animals = false;
    bool dead = false;
    bool inVehicles = false;
    bool onlySeen = false;
    bool dimsHidden = false;
    int32_t skeletons = 0; /* or heads: for how many of the nearest */
    bool health = false;
    int32_t reach = 0; /* metres */
    int32_t most = 0;
};
extern MarkRules markRules;

struct Mark {
    static constexpr float never = 1000.0F;

    ol::Entity entity;
    uintptr_t object = 0; /* for this frame */
    Pose pose;
    float distance = 0.0F; /* metres */

    MarkKind kind = MarkKind::Person;
    const char *kindName = nullptr; /* of a person */
    const char *name = nullptr; /* of a person's model, or nullptr */
    ol::Bounds bounds;
    int32_t health = 0;
    int32_t mostHealth = 0;
    int32_t riders = 0; /* in a vehicle */
    bool isAlive = false;
    bool isOut = false;       /* in the world, not only prepared */
    bool isInVehicle = false; /* a person */
    Skeleton skeleton;

    /* Seconds. A new one has `never` in the last three. All is 0 here, so that the lists take no room in the file. */
    float unlearned = 0.0F; /* since what does not change much was looked up */
    float unchecked = 0.0F; /* since the last look for walls */
    float unseen = 0.0F;    /* since nothing was in the way */
    float quiet = 0.0F;     /* since they shot at the player */
    float unmeasured = 0.0F; /* since the bones were looked up */

    [[nodiscard]] bool isVehicle() const { return kind == MarkKind::Vehicle; }
    [[nodiscard]] bool isWanted() const;

    /* Whether something is in the way. Going behind a wall for a moment does not count. */
    [[nodiscard]] bool isHidden() const { return unseen > 0.5F; }

    /* Whether they shot at the player a moment ago. */
    [[nodiscard]] bool isAngry() const { return quiet < 10.0F; }
};

class MarkList {
  public:
    static constexpr int32_t most = 32; /* that are shown */

    void clear();

    /* Once in a frame. `center` is where the distances are measured from. */
    void update(const Lens &lens, const ol::Vec3 &center, float seconds);

    /* The nearest first, in the order of the last search. There are more in it than are wanted: see isWanted(). */
    [[nodiscard]] ol::List<const Mark> all() const { return {marks_.begin(), marks_.size()}; }

  private:
    /* More than are shown, as drivers and the dead may be among the nearest. */
    static constexpr int32_t mostKnown = 48;
    using Marks = FixedList<Mark, mostKnown>;

    void search(const Lens &lens, const ol::Vec3 &center);
    void move(const ol::Vec3 &center, float seconds);
    void learnNext();
    void learnNextBones();
    void lookForWalls(const Lens &lens);

    Marks marks_;
    float untilSearch_ = 0.0F;
};

inline constexpr auto markNeeds =
    ol::listOf<lensNeeds, ol::nearbyNeeds, ol::natives::entityHealth, ol::natives::pedVehicle, friendNeeds>;
