#pragma once

#include "ol/ol.hpp"

/*
 * What the game remembers about the two main characters: the levels of the phone's Fitness app, the strength, stamina
 * and focus of their bodies, and how well they get on. All of it is data that is part of the saved game.
 *
 * Nothing is kept between calls but the place of a record, which is checked again on each use. Ask only from the tick,
 * which has the lock of the scripts.
 */

namespace fitness {

enum class Who : uint8_t { Lucia, Jason };
inline constexpr int32_t people = 2;

enum class Skill : uint8_t { Strength, Stamina, Focus };
inline constexpr int32_t skills = 3;

/* --- Fitness app --- */

inline constexpr int32_t mostLevel = 4; /* the app counts from 1 */

/* The story can take Lucia's strength one level further. No training does. */
constexpr int32_t mostLevelOf(Who who, Skill skill) {
    return who == Who::Lucia && skill == Skill::Strength ? mostLevel + 1 : mostLevel;
}

inline constexpr int32_t weeksPerLevel = 3;

/* What somebody needs now and then. */
enum class Need : uint8_t { Food, Sleep };

/* A person's record in the memory of the game's scripts. Empty when it is not found, such as before the story has it. */
class AppRecord {
  public:
    static AppRecord of(Who who);

    explicit operator bool() const { return record_ != 0; }

    /* The clock of the story in seconds, which is part of the save, or 0. */
    [[nodiscard]] int32_t time() const { return now_; }

    /* 1 to mostLevelOf, or 0 when it is not known. */
    [[nodiscard]] int32_t level(Skill skill) const;
    bool setLevel(Skill skill, int32_t level) const;

    /* Full weeks of training towards the next level. Not for Focus, which counts something else. */
    [[nodiscard]] int32_t weeks(Skill skill) const;

    /* This week's points, or for Focus all since the last level. */
    [[nodiscard]] int32_t points(Skill skill) const;

    /* Counts this week as full, and raises the level when it was the last one that it needed. */
    bool finishWeek(Skill skill) const;

    /* Gives all the points that the next level needs, but leaves the level itself to the game, which looks at them after
     * a training. Returns false when there is no next level. */
    bool prepareLevel(Skill skill) const;

    /* The time in which the next training still counts, in seconds, and all of it. Not for Focus, which has none. */
    [[nodiscard]] int32_t timeLeft(Skill skill) const;
    [[nodiscard]] int32_t fullTime(Skill skill) const;

    /* Gives all of that time again. */
    bool fillTime(Skill skill) const;

    /* The same for both, when half of it is over. */
    void keepTrainingOpen() const;

    /* The next training may start at once. */
    void endBreaks() const;

    /* What is left of the last meal or the last sleep, in percent, or -1 when it is not known. At 0 the game makes them
     * hungry or tired. */
    [[nodiscard]] int32_t left(Need need) const;

    /* As if they had eaten or slept right now. */
    bool fill(Need need) const;

  private:
    void clearAmounts(Skill skill) const;
    bool addPoints(Skill skill, int32_t points) const;
    [[nodiscard]] uintptr_t timerOf(Skill skill) const;
    [[nodiscard]] uintptr_t timeOf(int32_t kind) const; /* its place in the list of times, or 0 */
    template <typename Change> void changeTimes(int32_t first, int32_t last, Change change) const;

    Who who_ = Who::Lucia;
    uintptr_t record_ = 0;
    int32_t now_ = 0; /* the game's time in seconds */
};

inline constexpr auto appNeeds = ol::listOf<menu::addresses::scriptMemory, menu::addresses::scriptMemorySize>;

/* --- Body --- */

inline constexpr int32_t mostBody = 100;

/* -1 when it is not known. */
int32_t bodyOf(Who who, Skill skill);
bool setBody(Who who, Skill skill, int32_t value);

/* Also in the statistics, so that it stays. Returns false in a game where that is not known. */
bool keepBody(Who who, Skill skill, int32_t value);

inline constexpr auto bodyNeeds = ol::listOf<menu::addresses::personStats>;

/* --- Relationship --- */

inline constexpr int32_t mostRelationship = 100;

/* -1 when it is not known. */
int32_t relationship();

/* Whether the story keeps it from changing. */
bool isRelationshipHeld();

/* Returns false while the story holds it. */
bool setRelationship(int32_t value);

/* The same in the way of the game, also while the story holds it. Call the second one some frames later. */
bool changeRelationship(int32_t value);
void settleRelationship(int32_t value);

/* What it has to be to stay at `value`: the same or, when the story does not allow that, the nearest that it does.
 * -1 when there is nothing to change now, also while the story holds it. */
int32_t relationshipToKeep(int32_t value);

inline constexpr auto relationshipNatives =
    ol::listOf<menu::natives::relationshipSetPoints, menu::natives::relationshipSetTier,
               menu::natives::relationshipSetMax, menu::natives::relationshipSetMin>;

inline constexpr auto relationshipNeeds = ol::listOf<menu::addresses::relationship>;

/* --- Criminal profile --- */

/* Unknown when the game does not have it as expected. Irredeemable is what the game makes of a third breaking point. */
enum class Profile : uint8_t { Professional, Hardened, Violent, Psycho, Irredeemable, Unknown };

Profile profileOf(Who who);

/* Also takes back the breaking points. Not for Irredeemable. Returns false, and changes nothing, when it is not known. */
bool setProfile(Who who, Profile profile);

/* The same in the way of the game, which may tell the player. Look some frames later whether it did it. Returns false
 * when it cannot be done like this. */
bool changeProfile(Who who, Profile profile);

inline constexpr auto profileNatives =
    ol::listOf<menu::natives::profileState, menu::natives::profileSetState, menu::natives::profileSet>;

} // namespace fitness
