#include "check.hpp"

#include "core/unpack.hpp"

#include <span>
#include <string>
#include <vector>

using namespace ol;

namespace {

/* "palm palm palm palm sea" with the fixed codes, by zlib. */
constexpr uint8_t fixedText[] = {43, 72, 204, 201, 85, 40, 64, 37, 138, 83, 19, 1};

/* patternAt(0) to patternAt(2999) with codes of its own, by zlib. */
constexpr uint8_t packedPattern[] = {237, 148, 201, 149, 197, 64, 8, 3, 145, 4, 228, 31, 86, 183, 215, 182, 35,
    26, 112, 4, 19, 192, 191, 235, 160, 87, 148, 24, 102, 187, 226, 98, 60, 169, 25, 126, 16, 55, 245, 134, 109,
    201, 147, 182, 132, 81, 1, 195, 21, 246, 4, 167, 236, 112, 221, 192, 43, 223, 76, 39, 99, 89, 12, 84, 192,
    46, 232, 49, 78, 230, 97, 113, 139, 47, 184, 121, 156, 202, 21, 28, 161, 14, 152, 61, 138, 201, 56, 82, 119,
    248, 75, 108, 212, 25, 182, 146, 131, 213, 1, 29, 48, 204, 176, 35, 120, 203, 94, 215, 6, 156, 242, 101, 26,
    140, 221, 226, 66, 5, 108, 66, 135, 241, 102, 190, 22, 155, 120, 130, 203, 99, 40, 247, 224, 21, 234, 128,
    217, 161, 184, 25, 111, 106, 11, 63, 137, 69, 141, 176, 61, 121, 177, 58, 160, 3, 134, 59, 236, 13, 110,
    178, 211, 181, 128, 33, 223, 77, 205, 193, 98, 162, 2, 118, 67, 175, 113, 99, 158, 22, 75, 28, 224, 238,
    113, 41, 155, 67, 168, 3, 102, 175, 98, 99, 156, 169, 21, 62, 136, 157, 106, 80, 89, 28, 170, 3, 58, 96,
    216, 194, 206, 224, 146, 13, 215, 14, 92, 242, 199, 212, 28, 10, 20, 42, 96, 27, 116, 26, 23, 115, 88, 236,
    226, 5, 62, 30, 83, 217, 28, 66, 29, 48, 59, 21, 139, 49, 82, 123, 248, 69, 60, 84, 131, 202, 226, 80, 29,
    208, 1, 195, 10, 27, 193, 93, 118, 185, 30, 96, 202, 15, 83, 115, 40, 80, 168, 128, 45, 104, 24, 119, 230,
    101, 241, 136, 19, 60, 188, 142, 149, 205, 33, 212, 1, 179, 161, 216, 25, 87, 234, 9, 159, 196, 65, 53, 168,
    44, 14, 213, 1, 29, 48, 236, 97, 87, 240, 145, 77, 215, 1, 220, 242, 215, 212, 28, 10, 20, 172, 133, 129,
    46, 227, 195, 156, 22, 135, 120, 131, 175, 215, 177, 178, 57, 132, 62, 163, 236, 82, 60, 140, 153, 58, 194,
    111, 226, 165, 26, 84, 22, 135, 234, 128, 79, 24, 60, 97, 51, 120, 200, 110, 215, 11, 108, 242, 211, 212,
    28, 10, 20, 62, 163, 160, 105, 60, 152, 183, 197, 43, 110, 224, 233, 117, 172, 108, 14, 161, 207, 40, 155,
    138, 131, 113, 103, 89, 237, 27, 113, 82, 13, 42, 139, 67, 117, 192, 39, 12, 142, 176, 59, 248, 202, 54,
    215, 9, 44, 249, 48, 53, 135, 2, 133, 207, 40, 232, 54, 190, 204, 205, 202, 106, 46, 112, 120, 29, 43, 155,
    67, 232, 51, 202, 110, 197, 203, 216, 178, 172, 246, 69, 12, 170, 65, 101, 113, 168, 14, 248, 132, 65, 47,
    43, 120, 202, 150, 107, 0, 187, 252, 50, 53, 135, 2, 133, 207, 40, 104, 179, 154, 94, 246, 178, 196, 29,
    188, 188, 142, 149, 205, 33, 244, 25, 101, 155, 162, 167, 151, 101, 181, 239, 196, 69, 53, 168, 44, 14, 213,
    1, 159, 48, 232, 101, 213, 244, 100, 187, 235, 2, 30, 249, 52, 53, 135, 2, 133, 207, 40, 104, 89, 77, 47,
    123, 89, 226, 3, 78, 175, 99, 101, 115, 8, 125, 70, 213, 252, 163, 167, 151, 101, 181, 63, 196, 164, 26, 84,
    22, 135, 234, 128, 79, 24, 244, 178, 106, 122, 178, 199, 53, 129, 67, 126, 155, 154, 67, 129, 194, 103, 20,
    106, 254, 53, 189, 236, 101, 137, 7, 120, 123, 29, 43, 155, 67, 232, 51, 234, 247, 130, 126, 47, 232, 247,
    130, 126, 47, 232, 247, 130, 126, 47, 232, 247, 130, 254, 245, 130, 254, 0};

uint8_t patternAt(int32_t i) {
    return static_cast<uint8_t>(i % 3 != 0 ? (i * i / 5) % 7 : 200 + (i % 11));
}

struct Output {
    std::vector<uint8_t> bytes;
    size_t room = 5000;
};

bool unpackInto(Output &out, std::span<const uint8_t> packed) {
    const std::vector<uint8_t> copy(packed.begin(), packed.end()); /* so that reading past its end is noticed */
    return unpack(copy.data(), copy.size(),
                  [](void *context, uint8_t byte) {
                      auto &to = *static_cast<Output *>(context);
                      if (to.bytes.size() == to.room) {
                          return false;
                      }
                      to.bytes.push_back(byte);
                      return true;
                  },
                  &out);
}

} // namespace

TEST(unpacksWhatZlibPacked) {
    Output text;
    CHECK(unpackInto(text, fixedText));
    CHECK_EQUAL(std::string(text.bytes.begin(), text.bytes.end()), "palm palm palm palm sea");

    Output pattern;
    CHECK(unpackInto(pattern, packedPattern));
    CHECK_EQUAL(pattern.bytes.size(), size_t{3000});
    for (size_t i = 0; i < pattern.bytes.size(); i++) {
        CHECK_EQUAL(pattern.bytes[i], patternAt(static_cast<int32_t>(i)));
    }

    constexpr uint8_t stored[] = {1, 2, 0, 0xFD, 0xFF, 7, 9};
    Output two;
    CHECK(unpackInto(two, stored));
    CHECK_EQUAL(two.bytes.size(), size_t{2});
    CHECK_EQUAL(two.bytes[1], 9);
}

TEST(noticesWhatIsDamaged) {
    for (size_t size = 0; size < sizeof packedPattern; size++) {
        Output cut;
        CHECK(!unpackInto(cut, std::span(packedPattern).first(size)));
    }
    constexpr uint8_t wrongSize[] = {1, 2, 0, 0xFC, 0xFF, 7, 9};
    constexpr uint8_t noSuchBlock[] = {7, 0, 0};
    constexpr uint8_t beforeTheStart[] = {3, 2, 0, 0}; /* repeats what is one byte back, as the first thing */
    Output none;
    CHECK(!unpackInto(none, wrongSize));
    CHECK(!unpackInto(none, noSuchBlock));
    CHECK(!unpackInto(none, beforeTheStart));

    /* No change of one byte may make it read or write where it must not. */
    for (size_t i = 0; i < sizeof packedPattern; i++) {
        for (const uint8_t change : {uint8_t{1}, uint8_t{0x10}, uint8_t{0x80}, uint8_t{0xFF}}) {
            std::vector<uint8_t> damaged(std::begin(packedPattern), std::end(packedPattern));
            damaged[i] ^= change;
            Output out;
            unpackInto(out, damaged);
            CHECK(out.bytes.size() <= out.room);
        }
    }
}

TEST(stopsWhenThereIsNoRoom) {
    Output small = {.bytes = {}, .room = 10};
    CHECK(!unpackInto(small, packedPattern));
    CHECK_EQUAL(small.bytes.size(), size_t{10});
}
