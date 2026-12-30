#pragma once

#include "missions/mission_list.hpp"
#include "missions/same_save.hpp"
#include "missions/story_watch.hpp"

/* Lets the game offer a finished mission again. It starts and ends the mission itself, as it did the first time, so
 * until then the mission counts as not done. */
class MissionReplay {
  public:
    void start(const MissionPart &part);
    void putBack();

    /* A mission of the story, with more checks, one step after the other, and a look at the rest of the story. */
    void startStory(const MissionPart &part);

    /* Why a story mission cannot be replayed, or nullptr. */
    static const char *reasonAgainstStory(const MissionPart &part);

    /* Forgets it and leaves the save as it is, for who loaded another one. */
    void drop();

    /* After the settings were read. */
    void begin() {
        part_ = {};
        forgetRun();
        isSameSave_ = false;
        restartChecks_ = 0;
        same_.forget();
        hadRun_ = false;
        isTold_ = false;
        watch_.begin();
    }

    /* Another save may be loaded now, so what ran before says nothing any more. Only after `isRestart`, when the menu had
     * told the game to go back or on in the mission, it is the same save as soon as the mission is seen running again: no
     * save is made in the middle of one. Otherwise `same_` may prove it. */
    void playEnded(bool isRestart) {
        constexpr int32_t restartTakes = 10; /* checks, one a second */
        restartChecks_ = isRestart && isSameSave_ && hasRun_ ? restartTakes : 0;
        hadRun_ = hadRun_ || hasRun_;
        forgetRun();
        isSameSave_ = false;
        same_.playEnded();
        watch_.playEnded();
    }

    /* Notices when the mission is over, and puts it back when the player left it. */
    void update();

    [[nodiscard]] bool isPending() const { return pending_[RecordField] != 0; }
    [[nodiscard]] bool isUndone() const { return pending_[UndoneField] != 0; }
    [[nodiscard]] bool isOfStory() const { return isPending() && watch_.isFor(pending_[RecordField]); }

    /* Whether a story mission is pending that may be from another save. */
    [[nodiscard]] bool isFromBefore() const { return isOfStory() && !isSameSave_; }

    void writeStatus(ol::TextWriter &out);
    void writeChanges(ol::TextWriter &out) const { watch_.writeResult(out); }

    /* It is saved, because the game may save the mission as it is now. */
    [[nodiscard]] constexpr ol::List<uint32_t> saved() { return pending_; }
    [[nodiscard]] constexpr ol::List<uint32_t> savedStory() { return watch_.saved(); }

  private:
    enum Field : uint8_t { RecordField, UndoneField, FieldCount };

    const MissionPart &readPart();
    bool markDone();
    bool undoStart(uint32_t flags);
    void endWhenLeft();
    void lookForSameSave();
    void tellOnce();
    bool endInOtherSave();
    void end(bool tell);
    void forget();

    void forgetRun() {
        hasRun_ = false;
        quietChecks_ = 0;
    }

    uint32_t pending_[FieldCount] = {};
    MissionPart part_;
    bool hasRun_ = false;
    int32_t quietChecks_ = 0; /* since it stopped */
    StoryWatch watch_;        /* on for a story mission */
    int32_t lockedChecks_ = 0;
    uint32_t learnChecks_ = 0;
    int32_t restartChecks_ = 0; /* left to see the mission running again */
    bool isSameSave_ = false; /* the one it was offered in, for certain */
    SameSave same_;
    bool hadRun_ = false; /* before a loading screen */
    bool isTold_ = false; /* that it is still pending */
    int32_t waitedToTell_ = 0;
};

inline constexpr auto replayNeeds = ol::listOf<missionNeeds, menu::natives::missionScriptSwitch,
                                               menu::natives::missionFlagSet, menu::natives::missionFlagClear>;
