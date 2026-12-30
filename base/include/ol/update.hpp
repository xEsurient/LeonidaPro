#pragma once

#include "ol/text.hpp"
#include "ol/types.hpp"

/* Whether there is a newer version of the menu. The loader asks for it once, as the game may not. */

namespace ol {

/* What newestVersion() returns when it is no version. */
namespace newest {

inline constexpr int32_t notKnownYet = 0;
inline constexpr int32_t notReached = -1;
inline constexpr int32_t notAsked = -2; /* turned off, or a build that does not know where to look */

} // namespace newest

/* "1.40.2" as 1'040'002, so that a later version is a higher number. Blanks may follow. 0 for anything else. */
constexpr int32_t versionNumber(const char *text, size_t length) {
    constexpr int32_t partsNeeded = 3;
    constexpr int32_t most = 999;
    int32_t number = 0;
    size_t at = 0;
    for (int32_t i = 0; i < partsNeeded; i++) {
        int32_t part = 0;
        const size_t start = at;
        for (; at < length && text[at] >= '0' && text[at] <= '9'; at++) {
            part = (part * 10) + (text[at] - '0');
            if (part > most) {
                return 0;
            }
        }
        const bool isLast = i == partsNeeded - 1;
        if (at == start || (!isLast && (at >= length || text[at++] != '.'))) {
            return 0;
        }
        number = (number * (most + 1)) + part;
    }
    for (; at < length; at++) {
        if (text[at] != ' ' && text[at] != '\n' && text[at] != '\r' && text[at] != '\t') {
            return 0;
        }
    }
    return number;
}

template <size_t size> constexpr int32_t versionNumber(const char (&text)[size]) {
    return versionNumber(text, size - 1);
}

inline TextWriter &appendVersion(TextWriter &out, int32_t number) {
    constexpr int32_t each = 1000;
    return out.append(number / each / each, '.', number / each % each, '.', number % each);
}

/* Whether the build ID is that of a commit, as every release has it. A build from a computer has another one, such as
 * "local" or one with -changed, and can be older or newer than the release with the same version. */
constexpr bool isReleaseBuild(const char *build) {
    constexpr int32_t shortest = 7;
    int32_t length = 0;
    for (; build[length] != '\0'; length++) {
        const char letter = build[length];
        if (!(letter >= '0' && letter <= '9') && !(letter >= 'a' && letter <= 'f')) {
            return false;
        }
    }
    return length >= shortest;
}

/* As a number, or one of `newest`. */
int32_t newestVersion();

} // namespace ol
