#pragma once

#include "missions/mission_list.hpp"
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
        watch_.begin();
    }

    /* Another save may be loaded now, so what ran before says nothing any more. */
    void playEnded() {
        forgetRun();
        isSameSave_ = false;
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
    bool isSameSave_ = false; /* no loading screen and no new start of the menu since it was offered */
};

inline constexpr auto replayNeeds = ol::listOf<missionNeeds, menu::natives::missionScriptSwitch,
                                               menu::natives::missionFlagSet, menu::natives::missionFlagClear>;
