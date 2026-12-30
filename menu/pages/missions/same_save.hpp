#pragma once

#include "missions/story_watch.hpp"

/* Whether the save that is played after a loading screen is still the one from before it. The game does not say so, but a
 * loading screen also comes when a mission is left or the player dies.
 *
 * What counts is taken from the save itself, and all of it must fit: its clock, which counts the seconds of the story and
 * is at no other time in an older save; the money, to the dollar; and which missions are open and done. A save made since
 * then fits too, and that is right, as it has the same marks in it. Anything else is not known to be the same. */
class SameSave {
  public:
    void forget() { *this = SameSave(); }

    /* While it is certain, once a second. `hasRun` is whether the mission has started, as the game may go back to how
     * things were before that. */
    void see(const StoryWatch &story, bool hasRun);

    /* A loading screen: from now on nothing is certain. */
    void playEnded();

    /* Once a second after that. True once it is proven. */
    bool isProven(const StoryWatch &story);

    /* Whether it may still be proven. */
    [[nodiscard]] bool isLooking() const { return checksLeft_ > 0; }

  private:
    struct Marks {
        int32_t clock = 0; /* 0 when anything is not known */
        uint32_t missions = 0;
        int64_t cash = 0;
        int64_t bank = 0;

        [[nodiscard]] bool isLike(const Marks &other) const {
            return missions == other.missions && cash == other.cash && bank == other.bank;
        }
    };

    static Marks read(const StoryWatch &story);

    int32_t start_ = 0;  /* the clock when it was seen first */
    Marks before_;       /* the mission started */
    Marks last_;
    int32_t clockSeen_ = 0; /* since the loading screen */
    bool isRunning_ = false; /* the clock */
    int32_t fitting_ = 0; /* checks in a row */
    int32_t checksLeft_ = 0;
};
