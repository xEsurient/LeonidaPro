#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

/* Reads JSON that another program sent, from its start to its end. After the first thing that is wrong, everything
 * fails. */

namespace ol::loader {

class JsonReader {
  public:
    explicit JsonReader(std::string_view text) : text_(text) {}

    /* Calls `read(key)` for each field, which has to read or skip its value. */
    template <typename Read> bool object(Read read) {
        return list('{', '}', [&] {
            const std::optional<std::string> key = string();
            if (key && take(':')) {
                read(std::string_view(*key));
            }
        });
    }

    /* Calls `read()` for each value, which has to read or skip it. */
    template <typename Read> bool array(Read read) { return list('[', ']', read); }

    /* Letters that are not ASCII come as they are, and written as \u they become a question mark. */
    std::optional<std::string> string();
    std::optional<bool> boolean();
    std::optional<int32_t> integer(); /* not negative */
    bool skip();

    /* Whether nothing was wrong, and nothing is left. */
    bool isDone();

  private:
    static constexpr int32_t deepest = 8;

    template <typename Read> bool list(char start, char end, Read read) {
        if (!take(start) || ++depth_ > deepest) {
            return fail();
        }
        if (!isNext(end)) {
            do {
                const size_t before = at_;
                read();
                if (hasFailed_ || at_ == before) {
                    return fail();
                }
            } while (isNext(',') && take(','));
        }
        depth_--;
        return take(end);
    }

    void skipBlanks();
    bool isNext(char letter);
    bool take(char letter);
    bool word(std::string_view text);
    bool fail() {
        hasFailed_ = true;
        return false;
    }

    std::string_view text_;
    size_t at_ = 0;
    int32_t depth_ = 0;
    bool hasFailed_ = false;
};

} // namespace ol::loader
