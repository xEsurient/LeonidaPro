#include "ol_loader/pack.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <queue>
#include <utility>

namespace ol::loader {

namespace {

constexpr size_t farthest = 2048; /* the window of core/unpack.cpp */
constexpr size_t shortestMatch = 3;
constexpr size_t longestMatch = 258;
constexpr size_t endOfBlock = 256;
constexpr size_t literalCount = 286;
constexpr size_t distanceCount = 30;
constexpr size_t lengthWordCount = 19;

/* A byte as it is, or what to repeat from before. */
struct Token {
    uint16_t length;   /* 0 for a byte */
    uint16_t distance; /* or the byte */
};

/* A number as a word and some more bits. */
struct Split {
    size_t word;
    uint32_t extra;
    uint32_t bits;
};

/* The first words stand for one number each. After them, each `step` words have one more bit. */
Split split(uint32_t number, uint32_t step) {
    uint32_t bits = 0;
    while ((number >> bits) >= step * 2) {
        bits++;
    }
    const uint32_t top = number >> bits;
    return {.word = (size_t{bits} * step) + top, .extra = number - (top << bits), .bits = bits};
}

Split splitLength(uint32_t length) {
    constexpr size_t lastWord = 285;
    if (length == longestMatch) {
        return {.word = lastWord, .extra = 0, .bits = 0};
    }
    Split part = split(length - shortestMatch, 4);
    part.word += endOfBlock + 1;
    return part;
}

Split splitDistance(uint32_t distance) {
    return split(distance - 1, 2);
}

std::vector<Token> tokensOf(std::span<const uint8_t> bytes) {
    constexpr size_t hashCount = 1U << 14U;
    constexpr int mostTries = 64;
    constexpr size_t none = SIZE_MAX;
    std::vector<size_t> newest(hashCount, none);
    std::vector<size_t> before(bytes.size(), none);
    const auto hashAt = [&](size_t at) { return ((bytes[at] * 0x9E5U) ^ (bytes[at + 1] * 0x3BU) ^ (bytes[at + 2] * 0x1F7U)) % hashCount; };
    const auto remember = [&](size_t at) {
        if (at + shortestMatch <= bytes.size()) {
            before[at] = std::exchange(newest[hashAt(at)], at);
        }
    };
    std::vector<Token> tokens;
    for (size_t at = 0; at < bytes.size();) {
        const size_t most = std::min(longestMatch, bytes.size() - at);
        size_t best = 0;
        size_t distance = 0;
        size_t from = most >= shortestMatch ? newest[hashAt(at)] : none;
        for (int i = 0; i < mostTries && from != none && at - from <= farthest && best < most; i++, from = before[from]) {
            size_t length = 0;
            while (length < most && bytes[from + length] == bytes[at + length]) {
                length++;
            }
            if (length > best) {
                best = length;
                distance = at - from;
            }
        }
        const bool isMatch = best >= shortestMatch;
        tokens.push_back(isMatch ? Token{.length = static_cast<uint16_t>(best), .distance = static_cast<uint16_t>(distance)}
                                 : Token{.length = 0, .distance = bytes[at]});
        for (const size_t end = at + (isMatch ? best : 1); at < end; at++) {
            remember(at);
        }
    }
    return tokens;
}

/* How many bits each word gets: fewer for those that come often. */
template <size_t count> std::array<uint8_t, count> lengthsFor(std::array<uint32_t, count> uses, uint8_t longest) {
    using Node = std::pair<uint64_t, size_t>; /* uses and number. Those from `count` on have two below them */
    while (true) {
        std::priority_queue<Node, std::vector<Node>, std::greater<>> open;
        std::vector<size_t> above(count * 2);
        for (size_t i = 0; i < count; i++) {
            if (uses[i] != 0) {
                open.emplace(uses[i], i);
            }
        }
        std::array<uint8_t, count> lengths = {};
        if (open.size() == 1) {
            lengths[open.top().second] = 1;
            return lengths;
        }
        size_t next = count;
        while (open.size() > 1) {
            const Node first = open.top();
            open.pop();
            const Node second = open.top();
            open.pop();
            above[first.second] = above[second.second] = next;
            open.emplace(first.first + second.first, next++);
        }
        size_t most = 0;
        for (size_t i = 0; i < count; i++) {
            size_t length = 0;
            for (size_t node = i; uses[i] != 0 && node != next - 1; node = above[node]) {
                length++;
            }
            lengths[i] = static_cast<uint8_t>(std::min<size_t>(length, UINT8_MAX));
            most = std::max(most, length);
        }
        if (most <= longest) {
            return lengths;
        }
        for (uint32_t &use : uses) { /* less different, so that the longest gets shorter */
            use = (use + 1) / 2;
        }
    }
}

class BitWriter {
  public:
    void put(uint32_t value, uint32_t count) {
        for (uint32_t i = 0; i < count; i++) {
            if (used_ == 0) {
                bytes.push_back(0);
            }
            bytes.back() |= static_cast<uint8_t>(((value >> i) & 1U) << used_);
            used_ = (used_ + 1) % 8;
        }
    }

    std::vector<uint8_t> bytes;

  private:
    uint32_t used_ = 0; /* bits of the last byte */
};

/* The words themselves follow from their lengths. */
template <size_t count> class Code {
  public:
    explicit Code(const std::array<uint8_t, count> &lengths) : lengths_(lengths) {
        uint32_t word = 0;
        for (uint8_t length = 1; length <= longest; length++) {
            word <<= 1U;
            for (size_t i = 0; i < count; i++) {
                if (lengths_[i] == length) {
                    words_[i] = word++;
                }
            }
        }
    }

    /* The highest bit goes first. */
    void write(BitWriter &out, size_t symbol) const {
        for (uint32_t i = lengths_[symbol]; i > 0; i--) {
            out.put(words_[symbol] >> (i - 1), 1);
        }
    }

  private:
    static constexpr uint8_t longest = 15;
    std::array<uint8_t, count> lengths_;
    std::array<uint32_t, count> words_ = {};
};

void writeBlock(BitWriter &out, std::span<const Token> tokens, bool isLast) {
    constexpr uint8_t longest = 15;
    constexpr uint8_t longestOfLengths = 7;
    constexpr std::array<uint8_t, lengthWordCount> order = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    std::array<uint32_t, literalCount> literalUses = {};
    std::array<uint32_t, distanceCount> distanceUses = {};
    literalUses[endOfBlock] = 1;
    for (const Token &token : tokens) {
        literalUses[token.length == 0 ? token.distance : splitLength(token.length).word]++;
        if (token.length != 0) {
            distanceUses[splitDistance(token.distance).word]++;
        }
    }
    const auto literals = lengthsFor(literalUses, longest);
    const auto distances = lengthsFor(distanceUses, longest);
    std::array<uint32_t, lengthWordCount> lengthUses = {};
    for (const uint8_t length : literals) {
        lengthUses[length]++;
    }
    for (const uint8_t length : distances) {
        lengthUses[length]++;
    }
    const auto lengths = lengthsFor(lengthUses, longestOfLengths);

    out.put(isLast ? 1 : 0, 1);
    out.put(2, 2); /* with codes of its own */
    out.put(literalCount - 257, 5);
    out.put(distanceCount - 1, 5);
    out.put(lengthWordCount - 4, 4);
    for (const uint8_t word : order) {
        out.put(lengths[word], 3);
    }
    const Code lengthCode(lengths);
    for (const uint8_t length : literals) {
        lengthCode.write(out, length);
    }
    for (const uint8_t length : distances) {
        lengthCode.write(out, length);
    }
    const Code literalCode(literals);
    const Code distanceCode(distances);
    for (const Token &token : tokens) {
        if (token.length == 0) {
            literalCode.write(out, token.distance);
            continue;
        }
        const Split length = splitLength(token.length);
        const Split distance = splitDistance(token.distance);
        literalCode.write(out, length.word);
        out.put(length.extra, length.bits);
        distanceCode.write(out, distance.word);
        out.put(distance.extra, distance.bits);
    }
    literalCode.write(out, endOfBlock);
}

} // namespace

std::vector<uint8_t> packed(std::span<const uint8_t> bytes) {
    constexpr size_t mostInBlock = 1U << 14U; /* so that each part of a picture gets codes that suit it */
    const std::vector<Token> tokens = tokensOf(bytes);
    BitWriter out;
    size_t at = 0;
    do {
        const size_t size = std::min(mostInBlock, tokens.size() - at);
        writeBlock(out, std::span(tokens).subspan(at, size), at + size == tokens.size());
        at += size;
    } while (at < tokens.size());
    return out.bytes;
}

} // namespace ol::loader
