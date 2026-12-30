#include "core/texture_names.hpp"

#include "ol/memory.hpp"
#include "ol/native.hpp"

namespace ol {

namespace {

/* What the game has of one kind of file. */
struct FileList {
    uint8_t unknown[0x10];
    uintptr_t names; /* sorted */
    uint64_t unknown2;
    uint32_t count;
};

static_assert(offsetof(FileList, count) == 0x20, "the lists of files must match the game");

} // namespace

bool hasTexture(uint64_t name) {
    const uintptr_t address = memory::readPointer(addresses::textureFiles.get());
    const FileList files = address ? memory::read<FileList>(address) : FileList{};
    uint32_t first = 0;
    uint32_t end = files.names != 0 ? files.count : 0;
    while (first < end) {
        const uint32_t middle = first + ((end - first) / 2);
        const auto found = memory::read<uint64_t>(files.names + (middle * sizeof(uint64_t)));
        if (found == name) {
            return true;
        }
        if (found < name) {
            first = middle + 1;
        } else {
            end = middle;
        }
    }
    return false;
}

} // namespace ol
