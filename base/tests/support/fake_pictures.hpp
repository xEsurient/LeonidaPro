#pragma once

#include "game.hpp"
#include "ol/ol.hpp"

#include <algorithm>
#include <cstring>
#include <deque>
#include <vector>

namespace ol::test {

/* The textures that the game has, each alone in a dictionary. */
class FakeTextureFiles {
  public:
    explicit FakeTextureFiles(std::vector<uint64_t> names) : names_(std::move(names)) {
        std::ranges::sort(names_);
        files_ = {.names = names_.data(), .count = static_cast<uint32_t>(names_.size())};
        test::put(addresses::textureFiles, &pointer_);
    }

    FakeTextureFiles(const FakeTextureFiles &) = delete;
    FakeTextureFiles &operator=(const FakeTextureFiles &) = delete;

  private:
    struct Files {
        uint8_t unknown[0x10];
        const uint64_t *names;
        uint64_t unknown2;
        uint32_t count;
    };

    std::vector<uint64_t> names_;
    Files files_ = {};
    const Files *pointer_ = &files_;
};

/* An item's pictures, as the catalog of the game has them. */
struct FakePicture {
    static constexpr uint32_t shared = 0xab4b056d; /* by all hats, for example */
    static constexpr uint32_t part = 0x7afda43c;
    static constexpr uint32_t icon = 0x0c7d4b6d;

    uint64_t texture;
    uint64_t unknown = 0;
    uint32_t id = 0;
    uint32_t use = part;
};

/* A catalog in which items have nothing but pictures. */
class FakePictures {
  public:
    FakePictures() { test::put(addresses::itemCatalog, &pointer_); }

    FakePictures(const FakePictures &) = delete;
    FakePictures &operator=(const FakePictures &) = delete;

    void add(uint32_t item, std::vector<FakePicture> pictures) {
        const std::vector<FakePicture> &kept = pictures_.emplace_back(std::move(pictures));
        const auto place = std::ranges::lower_bound(items_, item, {}, &Item::id);
        items_.insert(place, {.id = item, .pictures = kept.data(), .pictureCount = static_cast<uint16_t>(kept.size())});
        const void *items = items_.data();
        const auto count = static_cast<uint16_t>(items_.size());
        std::memcpy(catalog_ + 0x110, &items, sizeof items);
        std::memcpy(catalog_ + 0x118, &count, sizeof count);
    }

    /* What it looks like in the world. */
    void addModel(uint32_t item, uint64_t model) {
        const auto place = std::ranges::lower_bound(models_, item, {}, &Thing::id);
        models_.insert(place, {.id = item, .model = model});
        const void *things = models_.data();
        const auto count = static_cast<uint16_t>(models_.size());
        std::memcpy(catalog_ + 0x58, &things, sizeof things);
        std::memcpy(catalog_ + 0x60, &count, sizeof count);
    }

  private:
    struct Thing {
        uint32_t id;
        uint8_t unknown1[0x24];
        uint64_t model;
        uint8_t unknown2[0x38];
    };

    static_assert(sizeof(Thing) == 0x68);

    struct Item {
        uint32_t id;
        uint8_t unknown1[0x1c];
        const FakePicture *pictures;
        uint16_t pictureCount;
        uint8_t unknown2[0x6];
    };

    static_assert(sizeof(FakePicture) == 0x18 && sizeof(Item) == 0x30);

    std::deque<std::vector<FakePicture>> pictures_;
    std::vector<Item> items_; /* sorted by id */
    std::vector<Thing> models_; /* the same */
    alignas(8) uint8_t catalog_[0x120] = {};
    const uint8_t *pointer_ = catalog_;
};

} // namespace ol::test
