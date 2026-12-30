#pragma once

#include "ol/ol.hpp"

/* For an action that cannot be undone, so its first press only asks. */
class SecondPress {
  public:
    /* True for a press that comes soon after another one. Shows the question for the others. */
    bool confirms(const char *question) {
        if (isSecond()) {
            return true;
        }
        ol::showHelp(question);
        return false;
    }

    /* The same for who asks in another way. */
    bool isSecond() {
        const bool isIt = isWaiting();
        askedAt_ = isIt ? 0 : ol::pacedFrames();
        askedIn_ = save_;
        return isIt;
    }

    /* Whether the next press counts as the second one. */
    [[nodiscard]] bool isWaiting() const {
        constexpr uint32_t patience = 150; /* frames */
        return askedAt_ != 0 && askedIn_ == save_ && ol::pacedFrames() - askedAt_ <= patience;
    }

    /* When another save may be loaded: a first press only counts for the one it was made in. */
    static void forgetAll() { save_++; }

  private:
    static inline uint32_t save_;
    uint32_t askedAt_ = 0;
    uint32_t askedIn_ = 0;
};
