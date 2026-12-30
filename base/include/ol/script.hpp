#pragma once

#include "ol/offsets.hpp"

/*
 * Some of the game's functions belong to a script: what they make is that script's, and they crash when none is running.
 * The menu may run at a time when none is. For those functions, take part in the game's main script:
 *
 *     const ScriptScope script;
 *     if (script) {
 *         menu::natives::soundCreate.call(...);
 *     }
 *
 * Keep it short, and only call natives in it.
 */

namespace ol {

class ScriptScope {
  public:
    ScriptScope();
    ~ScriptScope();

    ScriptScope(const ScriptScope &) = delete;
    ScriptScope &operator=(const ScriptScope &) = delete;

    /* Whether a script is running now, this one or one that was running already. */
    explicit operator bool() const { return isOn_; }

  private:
    uintptr_t slot_ = 0; /* what this has to clear again */
    bool isOn_ = false;
};

/* The number of the script that is running, or 0. */
uint32_t runningScript();

} // namespace ol
