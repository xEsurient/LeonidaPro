#pragma once

#include "game.hpp"
#include "ol/ol.hpp"

#include <cstring>

namespace ol::test {

/* What the game's shops show for items, in a table with two groups. */
class FakeSwatches {
  public:
    /* As the game has it: 0xAABBGGRR. */
    struct Look {
        uint32_t color = 0;
        uint32_t secondColor = 0;
        const void *pictures = nullptr;
        uint32_t flags = 0;
        uint64_t picture = 0;
    };

    FakeSwatches() {
        for (Group &group : groups_) {
            std::memset(group.tags, 0x80, sizeof group.tags);
        }
        table_.first = static_cast<const Group *>(groups_);
        test::put(addresses::itemSwatches, &pointer_);
    }

    FakeSwatches(const FakeSwatches &) = delete;
    FakeSwatches &operator=(const FakeSwatches &) = delete;

    void add(uint32_t item, const Look &look) {
        Group &group = groups_[(item >> 7U) & 1U];
        int32_t slot = 0;
        while (group.tags[slot] != 0x80) {
            slot++;
        }
        group.tags[slot] = item & 0x7fU;
        group.slots[slot] = {.item = item,
                             .color = look.color,
                             .secondColor = look.secondColor,
                             .picture = look.picture,
                             .pictures = look.pictures,
                             .material = 0,
                             .flags = look.flags};
        table_.entries++;
    }

    void unload() { pointer_ = nullptr; }

  private:
    struct Slot {
        uint64_t item;
        uint32_t color;
        uint32_t secondColor;
        uint64_t picture;
        const void *pictures;
        uint32_t material;
        uint32_t flags;
    };

    struct Group {
        uint8_t tags[16];
        Slot slots[16];
    };

    struct Table {
        uint32_t groups;
        uint32_t entries;
        const Group *first;
    };

    Group groups_[2] = {};
    Table table_ = {.groups = 2, .entries = 0, .first = nullptr};
    const Table *pointer_ = &table_;
};

} // namespace ol::test
