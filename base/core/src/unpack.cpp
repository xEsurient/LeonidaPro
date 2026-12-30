#include "core/unpack.hpp"

namespace ol {

namespace {

constexpr int32_t longestCode = 15;
constexpr int32_t mostLiterals = 288;
constexpr int32_t mostDistances = 32;
constexpr int32_t endOfBlock = 256;

/* A code that is made of the lengths of its words only: how many words have each length, and the symbols in order. */
template <int32_t most> struct Code {
    uint16_t counts[longestCode + 1];
    uint16_t symbols[most];

    /* False when there are more words than there can be. */
    bool make(const uint8_t *lengths, int32_t used) {
        uint16_t starts[longestCode + 1] = {};
        __builtin_memset(counts, 0, sizeof counts);
        for (int32_t i = 0; i < used; i++) {
            counts[lengths[i]]++;
        }
        int32_t free = 1;
        for (int32_t length = 1; length <= longestCode; length++) {
            free = (free * 2) - counts[length];
            if (free < 0) {
                return false;
            }
            starts[length] = static_cast<uint16_t>(length == 1 ? 0 : starts[length - 1] + counts[length - 1]);
        }
        for (int32_t i = 0; i < used; i++) {
            if (lengths[i] != 0) {
                symbols[starts[lengths[i]]++] = static_cast<uint16_t>(i);
            }
        }
        return true;
    }
};

class Unpacking {
  public:
    Unpacking(const uint8_t *packed, size_t size, TakeByte *take, void *context)
        : next_(packed), end_(packed + size), take_(take), context_(context) {}

    bool run() {
        bool isLast = false;
        while (!isLast && !failed_) {
            isLast = bits(1) != 0;
            switch (bits(2)) {
            case 0:
                copyStored();
                break;
            case 1:
                useFixedCodes();
                unpackBlock();
                break;
            case 2:
                if (readCodes()) {
                    unpackBlock();
                }
                break;
            default:
                failed_ = true;
            }
        }
        return !failed_;
    }

  private:
    static constexpr uint32_t windowSize = 2048;

    uint32_t bits(int32_t count) {
        while (held_ < count) {
            if (next_ == end_) {
                failed_ = true;
                return 0;
            }
            buffer_ |= static_cast<uint32_t>(*next_++) << static_cast<uint32_t>(held_);
            held_ += 8;
        }
        const uint32_t value = buffer_ & ((1U << static_cast<uint32_t>(count)) - 1U);
        buffer_ >>= static_cast<uint32_t>(count);
        held_ -= count;
        return value;
    }

    template <int32_t most> int32_t symbol(const Code<most> &code) {
        int32_t word = 0;
        int32_t first = 0;
        int32_t index = 0;
        for (int32_t length = 1; length <= longestCode && !failed_; length++) {
            word |= static_cast<int32_t>(bits(1));
            const int32_t count = code.counts[length];
            if (word - count < first) {
                return code.symbols[index + (word - first)];
            }
            index += count;
            first = (first + count) * 2;
            word *= 2;
        }
        failed_ = true;
        return endOfBlock;
    }

    void put(uint8_t byte) {
        window_[written_++ % windowSize] = byte;
        failed_ = failed_ || !take_(context_, byte);
    }

    void copyStored() {
        buffer_ = 0;
        held_ = 0;
        const uint32_t size = bits(16);
        const uint32_t inverse = bits(16);
        failed_ = failed_ || size != (inverse ^ 0xFFFFU);
        for (uint32_t i = 0; i < size && !failed_; i++) {
            put(static_cast<uint8_t>(bits(8)));
        }
    }

    void useFixedCodes() {
        uint8_t lengths[mostLiterals];
        for (int32_t i = 0; i < mostLiterals; i++) {
            lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
        }
        literals_.make(lengths, mostLiterals);
        __builtin_memset(lengths, 5, mostDistances);
        distances_.make(lengths, mostDistances);
    }

    /* The lengths of both codes are packed with a small code of their own. */
    bool readCodes() {
        constexpr uint8_t order[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        constexpr int32_t lengthWords = 19;
        uint8_t lengths[mostLiterals + mostDistances] = {};
        const auto literals = static_cast<int32_t>(bits(5)) + 257;
        const auto distances = static_cast<int32_t>(bits(5)) + 1;
        const auto words = static_cast<int32_t>(bits(4)) + 4;
        for (int32_t i = 0; i < words; i++) {
            lengths[order[i]] = static_cast<uint8_t>(bits(3));
        }
        failed_ = failed_ || literals > mostLiterals || !distances_.make(lengths, lengthWords);
        const int32_t all = literals + distances;
        __builtin_memset(lengths, 0, sizeof lengths);
        for (int32_t i = 0; i < all && !failed_;) {
            const int32_t word = symbol(distances_);
            if (word < 16) {
                lengths[i++] = static_cast<uint8_t>(word);
                continue;
            }
            failed_ = failed_ || (word == 16 && i == 0);
            const uint8_t repeated = word == 16 && !failed_ ? lengths[i - 1] : 0;
            const auto times = static_cast<int32_t>(word == 16 ? 3 + bits(2) : word == 17 ? 3 + bits(3) : 11 + bits(7));
            failed_ = failed_ || i + times > all;
            for (int32_t end = i + times; i < end && !failed_;) {
                lengths[i++] = repeated;
            }
        }
        failed_ = failed_ || !literals_.make(lengths, literals) || !distances_.make(lengths + literals, distances);
        return !failed_;
    }

    void unpackBlock() {
        constexpr int32_t mostLengths = 29;
        constexpr int32_t usedDistances = 30;
        while (!failed_) {
            const int32_t word = symbol(literals_);
            if (failed_ || word == endOfBlock) {
                return;
            }
            if (word < endOfBlock) {
                put(static_cast<uint8_t>(word));
                continue;
            }
            const int32_t length = word - endOfBlock - 1;
            const uint32_t times = length < mostLengths ? lengthOf(length) : 0;
            const int32_t far = symbol(distances_);
            const uint32_t distance = far < usedDistances ? distanceOf(far) : 0;
            failed_ = failed_ || times == 0 || distance == 0 || distance > written_ || distance > windowSize;
            for (uint32_t i = 0; i < times && !failed_; i++) {
                put(window_[(written_ - distance) % windowSize]);
            }
        }
    }

    /* 3 to 10 one by one, and then four steps for each more bit. The last is 258. */
    uint32_t lengthOf(int32_t word) {
        if (word < 8) {
            return static_cast<uint32_t>(word) + 3;
        }
        if (word == 28) {
            return 258;
        }
        const int32_t extra = (word / 4) - 1;
        return ((4U + (static_cast<uint32_t>(word) % 4)) << static_cast<uint32_t>(extra)) + 3 + bits(extra);
    }

    uint32_t distanceOf(int32_t word) {
        if (word < 4) {
            return static_cast<uint32_t>(word) + 1;
        }
        const int32_t extra = (word / 2) - 1;
        return ((2U + (static_cast<uint32_t>(word) % 2)) << static_cast<uint32_t>(extra)) + 1 + bits(extra);
    }

    const uint8_t *next_;
    const uint8_t *end_;
    TakeByte *take_;
    void *context_;
    uint32_t buffer_ = 0;
    int32_t held_ = 0; /* bits in the buffer */
    uint32_t written_ = 0;
    bool failed_ = false;
    Code<mostLiterals> literals_;
    Code<mostDistances> distances_;
    uint8_t window_[windowSize];
};

} // namespace

bool unpack(const uint8_t *packed, size_t size, TakeByte *take, void *context) {
    return Unpacking(packed, size, take, context).run();
}

} // namespace ol
