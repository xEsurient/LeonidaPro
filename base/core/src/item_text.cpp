#include "core/item_text.hpp"

#include "core/described_item.hpp"
#include "ol/memory.hpp"

namespace ol {

namespace {

struct ItemField {
    ItemText kind;
    uintptr_t values;
    uint16_t count;
};

static_assert(sizeof(ItemField) == 0x18, "the fields of items must match the game");

uint32_t textKeyIn(const DescribedItem &item, ItemText text) {
    for (uint32_t i = 0; i < item.textCount; i++) {
        const auto field = memory::read<ItemField>(item.texts + (i * sizeof(ItemField)));
        if (field.kind == text && field.count != 0) {
            return memory::read<uint32_t>(field.values);
        }
    }
    return 0;
}

} // namespace

uint32_t itemTextKey(uint32_t item, ItemText text) {
    return textKeyIn(describedItem(item), text);
}

} // namespace ol
