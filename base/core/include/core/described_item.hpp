#pragma once

#include "ol/types.hpp"

/* What the shops of the game tell about its items: their texts and pictures. */

namespace ol {

struct DescribedItem {
    uint32_t id;
    uint8_t unknown1[0xc];
    uintptr_t texts;
    uint16_t textCount;
    uint8_t unknown2[0x6];
    uintptr_t pictures;
    uint16_t pictureCount;
    uint8_t unknown3[0x6];
};

static_assert(offsetof(DescribedItem, pictures) == 0x20, "described items must match the game");
static_assert(sizeof(DescribedItem) == 0x30, "described items must match the game");

/* Or an empty one. */
DescribedItem describedItem(uint32_t id);

} // namespace ol
