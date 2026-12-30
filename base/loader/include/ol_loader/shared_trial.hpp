#pragma once

#include <cstdint>
#include <optional>
#include <string>

/* A file that is only there while the menu is tried in shared memory. When the game crashes in that time, the file stays. It also stays when
 * the player closes the game too early, so one more try is allowed. After that the loader uses the old way, until another version of the
 * menu comes. So a console on which it does not work has two crashes at most. */

namespace ol::loader {

class SharedTrial {
  public:
    static constexpr int32_t mostTries = 2;

    explicit SharedTrial(const std::string &folder);

    [[nodiscard]] const std::string &path() const { return path_; }

    /* What was being tried when it ended badly for the last time, or nothing while there may be another try. */
    [[nodiscard]] std::optional<std::string> failed() const;

    /* Whether it could be written down, without which nothing may be tried. */
    [[nodiscard]] bool begin(const char *step) const;

    void end() const;

  private:
    std::string path_;
    std::string left_;   /* what an earlier try left behind */
    int32_t tries_ = 1; /* with this one */
};

/* Ends the trial once the menu has worked for a while. */
class SharedTrialEnd {
  public:
    static constexpr int32_t enoughSeconds = 10;
    static constexpr int32_t pollsPerSecond = 20;

    /* `isShared`: whether the menu that this loader put in is in shared memory. Another one does not end the trial. */
    SharedTrialEnd(const std::string &folder, bool isShared) : trial_(folder), isOpen_(isShared) {}

    /* Every 50 ms, with the number of times that the menu has worked. */
    void poll(uint32_t ticks);

    /* The menu left on purpose. */
    void leave();

  private:
    SharedTrial trial_;
    bool isOpen_;
    uint32_t ticks_ = 0;
    int32_t polls_ = 0;
    int32_t seconds_ = 0;
};

} // namespace ol::loader
