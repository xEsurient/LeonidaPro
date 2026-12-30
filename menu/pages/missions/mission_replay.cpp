#include "missions/mission_replay.hpp"

#include "common/common.hpp"

using namespace ol;

namespace {

constexpr int32_t doneFlag = missionDoneFlag;

void switchScript(const MissionPart &part, bool on) {
    const ScriptId id = scriptOf(part);
    menu::natives::missionScriptSwitch.call(id.lo, id.hi, on);
}

/* Why the game could not offer it again, or nullptr. */
const char *reasonAgainst(const MissionPart &part) {
    if (!part.isDone()) {
        return "Only a mission that is done can be replayed.";
    }
    if (part.script == 0 || part.isHeldBack() || !part.isOpen()) {
        return "The game holds this mission back.";
    }
    if (part.isOffered) {
        return "The game already offers this one.";
    }
    if (isMissionOn() || isAnyMissionRunning()) {
        return "Finish the current mission first.";
    }
    return nullptr;
}

void showOffered(const MissionPart &part) {
    char text[120];
    TextWriter out(text);
    out.append("The game offers it again. Go to its start.");
    if (const MissionNeeds needs = needsOf(part); needs.isAnything()) {
        out.append(" It needs: ");
        needs.write(out);
        out.append('.');
    }
    showHelp(text);
}

} // namespace

void MissionReplay::start(const MissionPart &part) {
    part_ = readAgain(part);
    if (const char *const reason = reasonAgainst(part_)) {
        showHelp(reason);
        return;
    }
    const ScriptScope script;
    if (!script) {
        showHelp("The game is busy. Try again.");
        return;
    }
    log("mission: about to offer one again");
    pending_[RecordField] = part_.record;
    pending_[UndoneField] = 0;
    forgetRun();
    switchScript(part_, true);
    if (!readPart().isOffered) {
        forget();
        showHelp("The game did not accept it.");
        return;
    }
    menu::natives::missionFlagClear.call(part_.record, doneFlag);
    pending_[UndoneField] = readPart().isDone() ? 0 : 1;
    showOffered(part_);
}

/* Bit 6 is on about half of all that is done. The others are on no mission of a story that was looked at. */
const char *MissionReplay::reasonAgainstStory(const MissionPart &part) {
    constexpr uint32_t known = 0x1c1; /* open, bit 6, done and seen */
    if (!isStartedByPlayer(part.record)) {
        return "The story starts this one by itself, so it cannot be replayed.";
    }
    if (const char *const reason = reasonAgainst(part)) {
        return reason;
    }
    return (part.flags & ~known) != 0 ? "The game marks this mission in a way that is not known." : nullptr;
}

/* Needs a script. Whether all is as it was before. */
bool MissionReplay::undoStart(uint32_t flags) {
    if (!readPart().isDone()) {
        menu::natives::missionFlagSet.call(part_.record, doneFlag);
    }
    if (readPart().isOffered) {
        switchScript(part_, false);
    }
    return readPart().flags == flags && !part_.isOffered && !watch_.hasOtherChanged();
}

/* All in one frame, so that whatever changes meanwhile was changed by this. */
void MissionReplay::startStory(const MissionPart &part) {
    part_ = readAgain(part);
    const char *reason = reasonAgainstStory(part_);
    if (!reason && watch_.isComparing()) {
        reason = "Still comparing the story after the last replay.";
    }
    if (reason) {
        showHelp(reason);
        return;
    }
    const ScriptScope script;
    if (!script) {
        showHelp("The game is busy. Try again.");
        return;
    }
    const uint32_t before = part_.flags;
    if (!watch_.take(part_.record)) {
        showHelp("The story cannot be compared afterwards, so nothing was changed.");
        return;
    }
    log("mission: about to offer one of the story again");
    pending_[RecordField] = part_.record;
    pending_[UndoneField] = 1; /* until it is known to be undone */
    forgetRun();
    isSameSave_ = true;
    hadRun_ = false;
    isTold_ = false;
    same_.forget();
    same_.see(watch_, false);
    switchScript(part_, true);
    bool isRight = readPart().isOffered && part_.flags == before && !watch_.hasOtherChanged();
    if (isRight) {
        menu::natives::missionFlagClear.call(part_.record, doneFlag);
        isRight = readPart().isOffered && part_.flags == (before & ~missionDoneBit) && !watch_.hasOtherChanged();
    }
    if (isRight) {
        log("mission: offered, nothing else changed");
        showOffered(part_);
        return;
    }
    if (undoStart(before)) {
        log("mission: refused, all is as before");
        forget();
        showHelp("The game did not accept it. All is as it was.");
        return;
    }
    log("mission: refused, and not all is as before");
    showHelp("The game did not accept it, and not all is as it was. Load your manual save.");
}

void MissionReplay::drop() {
    if (!isPending()) {
        showHelp("No mission is replayed.");
        return;
    }
    log("mission: forgotten");
    forget();
    showHelp("Forgotten. Nothing was changed.");
}

void MissionReplay::putBack() {
    if (!isPending()) {
        showHelp("No mission is replayed.");
        return;
    }
    if (readPart().isRunning) {
        showHelp("Leave the mission first.");
        return;
    }
    const ScriptScope script;
    if (!script) {
        showHelp("The game is busy. Try again.");
        return;
    }
    log("mission: about to put it back");
    if (!part_.isOpen()) {
        /* Another save was loaded, in which it was not reached yet. */
        forget();
        showHelp("The game changed this mission since. It stays as it is.");
        return;
    }
    showHelp(markDone() ? "The mission is as it was." : "The game did not accept it. Try again.");
}

/* Needs a script. It stays pending when the game does not take it, so that the mission is never left undone. */
bool MissionReplay::markDone() {
    if (isUndone() && !part_.isDone()) {
        menu::natives::missionFlagSet.call(part_.record, doneFlag);
        if (!readPart().isDone()) {
            return false;
        }
    }
    if (part_.isOffered) {
        switchScript(part_, false);
    }
    end(hasRun_);
    return true;
}

/* It is over, and the rest of the story is looked at. */
void MissionReplay::end(bool tell) {
    if (isFromBefore()) {
        watch_.giveUp(); /* this is not the save in which it was offered */
    } else if (isOfStory()) {
        watch_.compareSoon(tell);
    }
    pending_[RecordField] = 0;
    pending_[UndoneField] = 0;
    forgetRun();
}

/* It ran, and now it does not: the player failed or left it. The game may still ask whether to try again, so this waits
 * until no mission has run for a while. After a loading screen a story mission is left alone until it is proven to be
 * the same save, as it may be one of an older save that is played for the first time. */
void MissionReplay::endWhenLeft() {
    constexpr int32_t enoughChecks = 20; /* one a second */
    if (isFromBefore() || !hasRun_ || part_.isRunning || !part_.isOpen() || !isInPlay() || isMissionOn() ||
        isAnyMissionRunning()) {
        quietChecks_ = 0;
        return;
    }
    if (++quietChecks_ < enoughChecks) {
        return;
    }
    const ScriptScope script;
    if (script && markDone()) {
        log("mission: left, and put back");
        showHelp("You left the replayed mission. It counts as done again.");
    }
}

/* After a loading screen, such as when the player quits the mission in the pause menu. */
void MissionReplay::lookForSameSave() {
    if (isSameSave_) {
        same_.see(watch_, hasRun_);
        return;
    }
    if (!isInPlay() || !part_.isOpen() || part_.isDone() || !isUndone() || !same_.isProven(watch_)) {
        return;
    }
    log("mission: still the same save after a loading screen");
    isSameSave_ = true;
    hasRun_ = hasRun_ || hadRun_;
}

/* It may be another save, and then to mark it as done would be wrong. So the player decides. */
void MissionReplay::tellOnce() {
    constexpr int32_t enoughChecks = 20;
    if (isTold_ || !isFromBefore() || same_.isLooking() || !isUndone() || part_.isDone() || !part_.isOpen() ||
        part_.isRunning || !isInPlay() || isMissionOn() || isAnyMissionRunning()) {
        waitedToTell_ = 0;
        return;
    }
    if (++waitedToTell_ < enoughChecks) {
        return;
    }
    isTold_ = true;
    log("mission: maybe another save, so it stays pending");
    showHelp("The story mission you replay still counts as not done. If this is the save you replay it in, go to Missions, "
             "\"Put it back as it was\". If it is another save, choose \"Forget it\" there.");
}

/* A story mission that was offered is always open in the save it was offered in. */
bool MissionReplay::endInOtherSave() {
    constexpr int32_t enoughChecks = 5; /* the game may still be filling its lists */
    const bool isOther = isFromBefore() && isInPlay() && part_.isKnown && !part_.isOpen() && !part_.isRunning;
    lockedChecks_ = isOther ? lockedChecks_ + 1 : 0;
    if (lockedChecks_ < enoughChecks) {
        return false;
    }
    log("mission: another save, forgotten");
    forget();
    showHelp("Another save was loaded, so the replay is forgotten.");
    return true;
}

/* One that was undone stays pending until it is done again, so that it can be put back. The game goes on offering it
 * then, until it is switched off. One that was left is put back. When it is done without having run, another save was
 * loaded, in which nothing is changed. */
void MissionReplay::update() {
    constexpr uint32_t checkFrames = 30;
    constexpr uint32_t learnEvery = 5; /* checks */
    if (!isEvery(checkFrames)) {
        return;
    }
    watch_.update();
    if (!isPending()) {
        return;
    }
    const MissionPart &part = readPart();
    hasRun_ = hasRun_ || part.isRunning;
    if (restartChecks_ > 0) {
        restartChecks_ = part.isRunning ? 0 : restartChecks_ - 1;
        isSameSave_ = isSameSave_ || part.isRunning;
    }
    if (isOfStory()) {
        lookForSameSave();
    }
    if (isOfStory() && isSameSave_ && !hasRun_ && ++learnChecks_ % learnEvery == 0) {
        watch_.learnOwnChanges();
    }
    if (part.isDone() && !part.isRunning && (isUndone() || !part.isOffered)) {
        if (part.isOffered && hasRun_) {
            const ScriptScope script;
            if (!script) {
                return; /* the next time */
            }
            switchScript(part, false);
        }
        if (hasRun_) {
            showHelp("The replay is over.");
        }
        end(hasRun_);
        return;
    }
    if (!endInOtherSave()) {
        endWhenLeft();
        tellOnce();
    }
}

void MissionReplay::writeStatus(TextWriter &out) {
    if (!isPending()) {
        out.append("none");
        return;
    }
    const MissionPart &part = readPart();
    if (part.isRunning) {
        out.append("running");
    } else if (part.isWaiting) {
        out.append("waits at its start");
    } else {
        const MissionNeeds needs = needsOf(part);
        out.append(needs.isAnything() ? "not now. Needs: " : "not now: other time or character");
        needs.write(out);
    }
    if (isFromBefore()) {
        out.append(". A save was loaded or the menu started since");
    }
}

/* The script is looked up once, also after the menu started again. */
const MissionPart &MissionReplay::readPart() {
    const bool isFound = part_.record == pending_[RecordField] && part_.script != 0;
    part_ = isFound ? readAgain(part_) : findPart(pending_[RecordField]);
    return part_;
}

void MissionReplay::forget() {
    pending_[RecordField] = 0;
    pending_[UndoneField] = 0;
    forgetRun();
    if (!watch_.isComparing()) {
        watch_.drop();
    }
}
