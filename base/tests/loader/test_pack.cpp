#include "check.hpp"
#include "core/unpack.hpp"
#include "ol_loader/pack.hpp"

#include <utility>
#include <vector>

/* What the loader packs, the core has to read. */

using namespace ol;
using namespace ol::loader;

namespace {

/* How large it is packed, after a look at whether it comes back the same. */
size_t sizeOf(const std::vector<uint8_t> &bytes) {
    const std::vector<uint8_t> small = packed(bytes);
    std::vector<uint8_t> back;
    CHECK(unpack(small.data(), small.size(),
                 [](void *context, uint8_t byte) {
                     static_cast<std::vector<uint8_t> *>(context)->push_back(byte);
                     return true;
                 },
                 &back));
    CHECK(back == bytes);
    return small.size();
}

std::vector<uint8_t> noise(size_t size, uint32_t kinds) {
    std::vector<uint8_t> bytes;
    uint32_t state = 12345;
    for (size_t i = 0; i < size; i++) {
        state = (state * 1103515245U) + 12345U;
        bytes.push_back(static_cast<uint8_t>((state >> 16U) % kinds));
    }
    return bytes;
}

} // namespace

TEST(packsAnything) {
    constexpr size_t large = 175'708;
    CHECK(sizeOf({}) < 200);
    CHECK(sizeOf({7}) < 200);
    CHECK(sizeOf({1, 2, 3, 1, 2, 3, 1}) < 200);
    CHECK(sizeOf(std::vector<uint8_t>(large, 90)) < 1000);
    CHECK(sizeOf(noise(large, 256)) < large + 2500); /* nothing to gain */
    CHECK(sizeOf(noise(large, 16)) < large * 6 / 10);
    for (uint32_t kinds = 2; kinds < 256; kinds += 9) {
        sizeOf(noise(size_t{kinds} * 40, kinds));
    }
}

TEST(packsRepeatsOfEachLengthAndDistance) {
    std::vector<uint8_t> bytes = noise(3000, 256);
    for (size_t length = 3; length <= 300; length++) {
        const size_t distance = 1 + ((length * 37) % 2048);
        for (size_t i = 0; i < length; i++) {
            bytes.push_back(bytes[bytes.size() - distance]);
        }
        bytes.push_back(static_cast<uint8_t>(length));
    }
    for (const size_t distance : {size_t{2047}, size_t{2048}, size_t{2049}, size_t{4096}}) {
        for (size_t i = 0; i < 40; i++) {
            bytes.push_back(bytes[bytes.size() - distance]);
        }
    }
    CHECK(sizeOf(bytes) < bytes.size() / 4);
}

/* Some words that come far more often than others would need more bits than there can be. */
TEST(packsVeryUnevenBytes) {
    std::vector<uint8_t> bytes;
    size_t times = 1;
    size_t last = 1;
    for (uint8_t kind = 0; kind < 22; kind++) {
        for (size_t i = 0; i < times; i++) {
            bytes.push_back(kind);
            bytes.push_back(static_cast<uint8_t>(100 + (bytes.size() * 2654435761U >> 20U) % 100));
        }
        times += std::exchange(last, times);
    }
    sizeOf(bytes);
}
