#pragma once

#include "ol/ol.hpp"

/* Whether the player can start this story mission. The others are started by the story itself, between two of its
 * missions or chapters, so doing one again would do that step again. */
bool isStartedByPlayer(uint32_t record);

/* Remembers what is open and done in the story, to tell afterwards whether a replay changed anything else. It only
 * reads: a script also keeps its own notes, so putting the marks back would not put the story back. */
class StoryWatch {
  public:
    /* Remembers all but this mission. False when the game has more than there is room for. */
    bool take(uint32_t mission);
    void drop();

    /* The menu starts. What it remembered is gone, and nobody knows whether a save was loaded meanwhile. */
    void begin() {
        size_ = 0;
        checksLeft_ = 0;
        result_ = Result::None;
        isPast_ = false;
    }

    /* Whether it remembers how things were before this mission was offered. */
    [[nodiscard]] bool isFor(uint32_t mission) const {
        return saved_[OnField] != 0 && saved_[MissionField] == mission && !isComparing();
    }

    [[nodiscard]] bool isComparing() const { return checksLeft_ > 0; }

    /* A number that is the same as long as all other missions are open and done as they are now. */
    [[nodiscard]] uint32_t missionsNow() const { return sum().missions; }

    /* Whether another mission or place is not as it was. */
    bool hasOtherChanged();

    /* Before the mission runs: places that open and close now do so by themselves, as with the time of day, and do not
     * count afterwards. */
    void learnOwnChanges();

    /* The replay is over, but in another save, which is not compared. */
    void giveUp();

    /* In some seconds, when the game is through with the end of the mission. */
    void compareSoon(bool tell);

    /* Once a second. */
    void update();

    /* Another save may be loaded now, and is not what should be compared. A result is only history then. */
    void playEnded();

    void writeResult(ol::TextWriter &out) const;

    /* Which mission it is for, also after the menu started again. */
    [[nodiscard]] constexpr ol::List<uint32_t> saved() { return saved_; }

  private:
    enum Field : uint8_t { OnField, MissionField, MissionsField, PlacesField, CashField, BankField, FieldCount };

    static constexpr int32_t most = 4096;
    static constexpr int32_t mostNames = 3;

    struct Sums {
        uint32_t missions = 0;
        uint32_t places = 0;
    };

    enum class Result : uint8_t { None, Known, NotCompared };

    Sums sum() const;
    void compare();
    void compareEach();

    uint32_t saved_[FieldCount] = {};
    uint32_t keys_[most] = {};
    uint8_t states_[most] = {};
    int32_t size_ = 0;

    Result result_ = Result::None;
    bool isPast_ = false;  /* a save was loaded after it */
    int32_t missions_ = 0; /* that are not as before */
    int32_t places_ = 0;
    int64_t money_ = 0; /* more than before */
    uint32_t names_[mostNames] = {};
    int32_t checksLeft_ = 0;
    bool tells_ = false;
};
