/* The mark of this payload, see mark.hpp. Programs that only look or test have none, so that nothing takes them for the
 * menu. A payload that is stripped keeps it, as it is part of its data. */
#ifndef OL_CHECK_ONLY

#include <array>
#include <cstddef>

#include "ol_build.hpp"
#include "ol_version.hpp"

namespace {

/* "id version", an end, "build=build", and an end. */
template <size_t idSize, size_t versionSize, size_t buildSize>
constexpr auto join(const char (&id)[idSize], const char (&version)[versionSize], const char (&build)[buildSize]) {
    constexpr char before[] = {'b', 'u', 'i', 'l', 'd', '='};
    std::array<char, idSize + versionSize + sizeof before + buildSize> text = {};
    for (size_t i = 0; i < idSize; i++) {
        text[i] = i + 1 < idSize ? id[i] : ' ';
    }
    for (size_t i = 0; i < versionSize; i++) {
        text[idSize + i] = version[i];
    }
    for (size_t i = 0; i < sizeof before; i++) {
        text[idSize + versionSize + i] = before[i];
    }
    for (size_t i = 0; i < buildSize; i++) {
        text[idSize + versionSize + sizeof before + i] = build[i];
    }
    return text;
}

} // namespace

extern "C" {
/* The assembler below asks for it by this name. */
[[gnu::used]] extern constexpr auto olPayloadMarkText = join(ol::version::menuId, ol::version::menu, ol::version::build);
}

asm(".pushsection .rodata.ol_payload_mark,\"a\",@progbits\n"
    ".balign 16\n"
    ".ascii \"OL_PAYLOAD_MARK1\"\n"
    ".long _start - .\n"
    ".long olPayloadMarkText - .\n"
    ".popsection\n");

#endif
