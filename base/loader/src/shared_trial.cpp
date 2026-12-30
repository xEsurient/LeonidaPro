#include "ol_loader/shared_trial.hpp"

#include <charconv>
#include <cstdio>

#include "ol_loader/files.hpp"
#include "ol_loader/log.hpp"
#include "ol_version.hpp"

namespace ol::loader {

namespace {

/* "<tries> <version> <what was tried>" */
std::string line(int32_t tries, const char *step) {
    return std::to_string(tries) + " " + version::menu + " " + step;
}

} // namespace

SharedTrial::SharedTrial(const std::string &folder) : path_(folder + "/loader.shared") {
    const std::string text = readFile(path_.c_str()).value_or("");
    int32_t before = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), before);
    const std::string own = std::string(" ") + version::menu + " ";
    const std::string rest(end, text.data() + text.size() - end);
    if (error == std::errc() && before > 0 && rest.starts_with(own)) { /* what another version left says nothing about this one */
        tries_ = before < mostTries ? before + 1 : mostTries + 1;
        left_ = rest.substr(own.size());
    }
}

std::optional<std::string> SharedTrial::failed() const {
    return tries_ > mostTries ? std::optional(left_) : std::nullopt;
}

bool SharedTrial::begin(const char *step) const {
    const std::string text = line(tries_, step);
    return replaceFile(path_, text.c_str()) && readFile(path_.c_str()) == text;
}

void SharedTrial::end() const {
    static_cast<void>(std::remove(path_.c_str()));
}

void SharedTrialEnd::poll(uint32_t ticks) {
    if (!isOpen_ || ++polls_ % pollsPerSecond != 0) {
        return;
    }
    seconds_ += ticks != ticks_ ? 1 : 0;
    ticks_ = ticks;
    if (seconds_ >= enoughSeconds) {
        log("shared: the menu works in it");
        leave();
    }
}

void SharedTrialEnd::leave() {
    if (isOpen_) {
        trial_.end();
        isOpen_ = false;
    }
}

} // namespace ol::loader
