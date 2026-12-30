#include "core/described_item.hpp"
#include "core/hash_table.hpp"
#include "core/texture_names.hpp"
#include "ol/clothes.hpp"
#include "ol/inventory.hpp"
#include "ol/menu.hpp"
#include "ol/vehicle_part.hpp"

/* The pictures that the game shows for the items of its catalog. */

namespace ol {

namespace {

/* What a picture in the catalog is for. The game has more. */
enum class PictureUse : uint32_t {
    Preview = 0x7afda43c, /* of parts of vehicles, hair and tattoos */
    Icon = 0xab4b056d,    /* of what goes in a bag. All hats share one, for example */
};

struct ItemPicture {
    uint64_t texture;
    uint64_t unknown;
    uint32_t id;
    PictureUse use;
};

static_assert(sizeof(ItemPicture) == 0x18, "the pictures of items must match the game");

/* What a shop shows for an item. */
struct Swatch {
    uint64_t key; /* the item */
    uint32_t unknown1[2];
    uint64_t picture; /* a texture, or 0 */
    uint64_t unknown2[2];
};

static_assert(sizeof(HashTable<Swatch>::Group) == 0x290, "a group must match the game");

/* The game does not have all of them. */
uint64_t shopPicture(uint32_t item) {
    const uintptr_t table = memory::readPointer(addresses::itemSwatches.get());
    const uint64_t picture = table ? HashTable<Swatch>(memory::read<HashTablePlace>(table)).find(item).picture : 0;
    return picture != 0 && hasTexture(picture) ? picture : 0;
}

/* A texture that the game has, or 0. */
uint64_t catalogPicture(uint32_t item, PictureUse use) {
    const DescribedItem described = describedItem(item);
    for (uint32_t i = 0; i < described.pictureCount; i++) {
        const auto picture = memory::read<ItemPicture>(described.pictures + (i * sizeof(ItemPicture)));
        if (picture.use == use && hasTexture(picture.texture)) {
            return picture.texture;
        }
    }
    return 0;
}

/* Most are in both places, and a few only in one. */
Texture itemPicture(uint32_t item, PictureUse use) {
    if (item == 0) {
        return {};
    }
    const uint64_t shown = shopPicture(item);
    return {.name = shown != 0 ? shown : catalogPicture(item, use), .ownShape = true};
}

} // namespace

Texture pictureOf(const VehiclePart &part) {
    return itemPicture(part.item, PictureUse::Preview);
}

Texture pictureOf(const ClothesPiece &piece) {
    return itemPicture(piece.id, PictureUse::Preview);
}

Texture pictureOf(ItemId item) {
    return itemPicture(static_cast<uint32_t>(item), PictureUse::Icon);
}

} // namespace ol
