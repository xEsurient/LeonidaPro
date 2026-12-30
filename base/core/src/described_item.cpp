#include "core/described_item.hpp"

#include "ol/memory.hpp"
#include "ol/native.hpp"

namespace ol {

namespace {

/* Where the catalog has them, sorted by id. */
constexpr uintptr_t describedItems = 0x110;
constexpr uintptr_t describedCount = 0x118;

} // namespace

DescribedItem describedItem(uint32_t id) {
    const uintptr_t catalog = memory::readPointer(addresses::itemCatalog.get());
    const uintptr_t items = catalog ? memory::readPointer(catalog + describedItems) : 0;
    uint32_t first = 0;
    uint32_t end = items ? memory::read<uint16_t>(catalog + describedCount) : 0;
    while (first < end) {
        const uint32_t middle = first + ((end - first) / 2);
        const auto found = memory::read<DescribedItem>(items + (middle * sizeof(DescribedItem)));
        if (found.id == id) {
            return found;
        }
        if (found.id < id) {
            first = middle + 1;
        } else {
            end = middle;
        }
    }
    return {};
}

} // namespace ol
