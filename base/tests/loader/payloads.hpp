#pragma once

#include <cstdint>
#include <cstring>
#include <span>
#include <string>

#include "ol_loader/mark.hpp"

/* A payload of the menu, as far as it is looked at: one part, loaded elsewhere than it is in the file, with a mark. */
inline std::string markedPayload(const std::string &version, const std::string &id = "leonidapro", char fill = 'x',
                                 size_t size = 100'000, const std::string &build = "") {
    std::string data(size, fill);
    const auto put = [&data](size_t at, uint64_t value, size_t length) {
        std::memcpy(data.data() + at, &value, length);
    };
    constexpr uint64_t moved = 0x4000; /* from the file to the memory */
    constexpr size_t mark = 40'000;
    constexpr size_t text = 50'000;
    const uint64_t entry = 0x5000;
    put(0, 0x00010102464c457f, 8);
    put(16, 3, 2);
    put(18, 62, 2);
    put(24, entry, 8);
    put(32, 64, 8);
    put(54, 56, 2);
    put(56, 1, 2);
    put(64, 1, 4);
    put(64 + 8, 0x1000, 8);
    put(64 + 16, 0x1000 + moved, 8);
    put(64 + 32, size - 0x1000, 8);
    data.replace(mark, ol::loader::markSize, ol::loader::markStart());
    const uint64_t first = mark + ol::loader::markSize + moved;
    put(first - moved, entry - first, 4);
    put(first - moved + 4, text + moved - (first + 4), 4);
    const std::string words = id + " " + version + (build.empty() ? "" : std::string(1, '\0') + "build=" + build);
    std::memcpy(data.data() + text, words.c_str(), words.size() + 1);
    std::memcpy(data.data() + 60'000, version.c_str(), version.size() + 1);
    data[59'999] = '\0';
    return data;
}

inline std::span<const uint8_t> bytesOfPayload(const std::string &text) {
    return {reinterpret_cast<const uint8_t *>(text.data()), text.size()};
}
