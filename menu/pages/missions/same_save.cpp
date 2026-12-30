#include "missions/same_save.hpp"

#include "fitness/records.hpp"

using namespace ol;

namespace {

int32_t clockOfSave() {
    using fitness::AppRecord;
    using fitness::Who;
    const AppRecord jason = AppRecord::of(Who::Jason);
    return jason ? jason.time() : AppRecord::of(Who::Lucia).time();
}

} // namespace

SameSave::Marks SameSave::read(const StoryWatch &story) {
    const Player player = Player::current();
    if (!areKnown(needs<Player::moneyNeeds>) || player.inventory().data() == nullptr) {
        return {};
    }
    return {.clock = clockOfSave(),
            .missions = story.missionsNow(),
            .cash = player.money(Account::Cash),
            .bank = player.money(Account::Bank)};
}

void SameSave::see(const StoryWatch &story, bool hasRun) {
    const Marks now = read(story);
    if (now.clock <= 0) {
        return;
    }
    start_ = start_ > 0 ? start_ : now.clock;
    last_ = now;
    before_ = hasRun && before_.clock > 0 ? before_ : now;
}

void SameSave::playEnded() {
    constexpr int32_t checks = 20;
    checksLeft_ = last_.clock > 0 ? checks : 0;
    fitting_ = 0;
    clockSeen_ = 0;
    isRunning_ = false;
}

/* What is left of the world from before the loading screen would fit too, so the clock must be running. */
bool SameSave::isProven(const StoryWatch &story) {
    constexpr int32_t enough = 5;
    constexpr int32_t hour = 3600; /* two minutes for the player */
    if (checksLeft_ == 0) {
        return false;
    }
    checksLeft_--;
    const Marks now = read(story);
    const bool isInTime = now.clock > 0 && now.clock >= start_ && now.clock <= last_.clock + hour;
    fitting_ = isInTime && (now.isLike(last_) || now.isLike(before_)) ? fitting_ + 1 : 0;
    isRunning_ = isRunning_ || (clockSeen_ > 0 && now.clock > clockSeen_);
    clockSeen_ = now.clock;
    if (fitting_ < enough || !isRunning_) {
        return false;
    }
    checksLeft_ = 0;
    return true;
}
