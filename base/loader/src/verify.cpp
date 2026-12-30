#include "ol_loader/verify.hpp"

#include <algorithm>
#include <bit>
#include <cstring>

#include "core/shared.hpp"

namespace ol::loader {

namespace {

int32_t readDistance(const uint8_t *code) {
    int32_t distance = 0;
    std::memcpy(&distance, code, sizeof distance);
    return distance;
}

} // namespace

bool isImportStub(const ImportStub &code, uint64_t address, uint64_t slot) {
    return code[0] == 0xff && code[1] == 0x25 &&
           address + code.size() + static_cast<uint64_t>(int64_t{readDistance(&code[2])}) == slot;
}

bool isImportLoaded(uint64_t slotValue, uint64_t base, uint64_t address) {
    const uint64_t rest = address + sizeof(ImportStub);
    return slotValue != 0 && slotValue != rest && slotValue != rest - base; /* the last one is not relocated yet */
}

bool containsUid(std::span<const uint8_t> code, uint64_t uid) {
    const auto wanted = std::bit_cast<std::array<uint8_t, sizeof uid>>(uid);
    return !std::ranges::search(code, wanted).empty();
}

namespace {

/* Whether the code has these bytes at a place. */
template <size_t size> bool hasAt(std::span<const uint8_t> code, size_t place, const std::array<uint8_t, size> &bytes) {
    return place <= code.size() && code.size() - place >= size && std::ranges::equal(code.subspan(place, size), bytes);
}

/* Where the "js" after the comparison goes, past a few moves of registers. */
std::optional<size_t> negativeBranch(std::span<const uint8_t> code, size_t at) {
    constexpr int mostMoves = 4;
    constexpr size_t longest = 6;
    for (int i = 0; i <= mostMoves && at + longest <= code.size(); i++) {
        const uint8_t *const now = &code[at];
        int64_t target = -1;
        if (now[0] == 0x78) {
            target = static_cast<int64_t>(at) + 2 + static_cast<int8_t>(now[1]);
        } else if (now[0] == 0x0f && now[1] == 0x88) {
            target = static_cast<int64_t>(at) + 6 + readDistance(now + 2);
        } else {
            const bool isMove = (now[0] == 0x48 || now[0] == 0x49 || now[0] == 0x4c || now[0] == 0x4d) && now[1] == 0x89;
            if (!isMove || (now[2] < 0xc0 && (now[2] & 0xc7) != 0x45)) {
                return std::nullopt;
            }
            at += now[2] >= 0xc0 ? 3 : 4;
            continue;
        }
        return target >= 0 && target < static_cast<int64_t>(code.size()) ? std::optional<size_t>(target) : std::nullopt;
    }
    return std::nullopt;
}

/* The uid that the code at a place writes into the first argument, or 0:
 * mov rax, [context]; movabs rcx, uid; (mov rax, [rax];) mov [rax], rcx */
uint64_t uidWrittenAt(std::span<const uint8_t> code, size_t at) {
    constexpr size_t longest = 24;
    if (at + longest > code.size() || (code[at] != 0x48 && code[at] != 0x49) || code[at + 1] != 0x8b) {
        return 0;
    }
    const uint8_t mode = code[at + 2];
    if (mode == 0x04 && code[at + 3] == 0x24) {
        at += 4;
    } else if (mode >= 0x40 && mode < 0x80) {
        at += 4;
    } else if (mode < 0x40) {
        at += 3;
    } else {
        return 0;
    }
    if (!hasAt(code, at, std::to_array<uint8_t>({0x48, 0xb9}))) {
        return 0;
    }
    uint64_t uid = 0;
    std::memcpy(&uid, &code[at + 2], sizeof uid);
    at += 2 + sizeof uid;
    if (hasAt(code, at, std::to_array<uint8_t>({0x48, 0x8b, 0x00}))) {
        at += 3;
    }
    return hasAt(code, at, std::to_array<uint8_t>({0x48, 0x89, 0x08})) ? uid : 0;
}

/* The start of the function that has the comparison at `at`: the nearest place on 16 bytes that sets up a stack frame,
 * or the comparison itself when the function has none. */
std::optional<size_t> startOfHandler(std::span<const uint8_t> code, size_t at) {
    constexpr size_t alignment = 16;
    constexpr size_t farthest = 0x60;
    constexpr auto frame = std::to_array<uint8_t>({0x55, 0x48, 0x89, 0xe5}); /* push rbp; mov rbp, rsp */
    for (size_t start = at / alignment * alignment;; start -= alignment) {
        if (at - start > farthest) {
            return std::nullopt;
        }
        if (hasAt(code, start, frame) || start == at) {
            return start;
        }
        if (start == 0) {
            return std::nullopt;
        }
    }
}

} // namespace

std::vector<FoundNative> findNatives(std::span<const uint8_t> code) {
    constexpr auto comparison = std::to_array<uint8_t>({0x83, 0x7f, 0x10, 0x00}); /* cmp dword [rdi+0x10], 0 */
    std::vector<FoundNative> found;
    for (auto from = code.begin();;) {
        const auto match = std::ranges::search(std::ranges::subrange(from, code.end()), comparison);
        if (match.empty()) {
            return found;
        }
        const auto at = static_cast<size_t>(match.begin() - code.begin());
        from = match.end();
        const std::optional<size_t> target = negativeBranch(code, at + comparison.size());
        const uint64_t uid = target ? uidWrittenAt(code, *target) : 0;
        const std::optional<size_t> start = uid != 0 ? startOfHandler(code, at) : std::nullopt;
        if (start) {
            found.push_back({.uid = uid, .start = *start});
        }
    }
}

bool isInImage(uint64_t base, uint64_t address) {
    constexpr uint64_t span = 0xe880000; /* as much as the largest version needs */
    return address >= base && address < base + span;
}

bool areFromOneMenu(uint64_t base, std::span<const uint64_t> slotValues) {
    constexpr uint64_t near = 0x1000; /* a menu has its trampolines one after the other */
    for (size_t i = 0; i < slotValues.size(); i++) {
        for (size_t k = i + 1; k < slotValues.size(); k++) {
            const uint64_t low = std::min(slotValues[i], slotValues[k]);
            const uint64_t high = std::max(slotValues[i], slotValues[k]);
            if (low != 0 && high - low < near && !isInImage(base, low) && !isInImage(base, high)) {
                return true;
            }
        }
    }
    return false;
}

bool SettingsCopy::isWhole() const {
    const bool isWriting = (sequence & 1U) != 0;
    return magic == SharedBlock::expectedMagic && sequence != 0 && !isWriting && sequence == sequenceAfter &&
           !text.empty() && text.size() <= SharedBlock::settingsCapacity && text.find('\0') == std::string_view::npos;
}

} // namespace ol::loader
