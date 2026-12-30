#include "core/preview.hpp"

#include "core/panel.hpp"
#include "ol/game.hpp"
#include "ol/memory.hpp"
#include "ol/native.hpp"

namespace ol {

namespace {

/* The game's list of textures to load, here always with one. */
struct TextureRequest {
    uint64_t reserved;
    uint32_t count;
    uint32_t reserved2;
    uint32_t stride;
    uint32_t reserved3[5];
    uint64_t texture;
};

static_assert(offsetof(TextureRequest, texture) == 0x28, "texture requests must match the game");

/* A texture that the game has loaded. */
struct GameTexture {
    uint8_t unknown[0x38];
    uint16_t width;
    uint16_t height;
};

static_assert(offsetof(GameTexture, width) == 0x38, "textures must match the game");

/* The textures that the menu asked the game to load. */
class TextureCache {
  public:
    /* Keeps the texture loaded for now, asking for it the first time. */
    void use(uint64_t texture) {
        Slot *slot = find(texture);
        if (texture == 0 || slot) {
            if (slot) {
                slot->lastUsed = frameNumber();
            }
            return;
        }
        if (Slot *free = find(0)) {
            const TextureRequest list = {.count = 1, .stride = sizeof texture, .texture = texture};
            const int32_t request = addresses::textureRequest.function<int32_t(const TextureRequest *)>()(&list);
            if (request >= 0) {
                *free = {.texture = texture, .request = request, .lastUsed = frameNumber()};
            }
        }
    }

    [[nodiscard]] bool isLoaded(uint64_t texture) {
        return find(texture) && natives::textureLoaded.call<bool>(texture);
    }

    /* A texture must outlive the frames that were drawn with it. */
    void releaseUnused() {
        constexpr uint32_t keepFrames = 5;
        for (Slot &slot : slots_) {
            if (slot.texture != 0 && frameNumber() - slot.lastUsed > keepFrames) {
                addresses::textureRelease.function<void(int32_t request)>()(slot.request);
                slot = {};
            }
        }
    }

    void forget() {
        for (Slot &slot : slots_) {
            slot = {};
        }
    }

  private:
    struct Slot {
        uint64_t texture = 0; /* 0 when the slot is free */
        int32_t request = 0;
        uint32_t lastUsed = 0;
    };

    Slot *find(uint64_t texture) {
        for (Slot &slot : slots_) {
            if (slot.texture == texture) {
                return &slot;
            }
        }
        return nullptr;
    }

    Slot slots_[8];
};

TextureCache cache;
Texture wanted;   /* the selected item's */
Texture shown;    /* the last one that was ready */
float shownRatio; /* how much wider than high it is */
Drawing lastDrawing;
bool drawn;

Texture pictureAt(const Page &page, int32_t index) {
    if (!page.picture || !page.items.contains(index) || page.items[index].kind() == ItemKind::Section) {
        return {};
    }
    return page.picture(page.items[index]);
}

/* The largest box of this shape in the middle of a place. */
Box fitted(const Box &place, float ratio) {
    const bool isWide = ratio * place.height >= place.width;
    const float width = isWide ? place.width : place.height * ratio;
    const float height = isWide ? place.width / ratio : place.height;
    return {
        .x = place.x + ((place.width - width) * 0.5F),
        .y = place.y + ((place.height - height) * 0.5F),
        .width = width,
        .height = height,
    };
}

/* What it added to the game's list, or nullptr. */
const Drawing *draw(uint64_t texture, const Box &place, int32_t opacity) {
    const DrawList &list = drawListOf(addresses::frameIndex);
    const uint32_t before = list.count;
    /* The dictionary and the only texture in it have the same name. */
    natives::drawTexture.call(texture, texture, (place.x + (place.width * 0.5F)) / stageWidth,
                              (place.y + (place.height * 0.5F)) / stageHeight, place.width / stageWidth,
                              place.height / stageHeight, 0.0F, 255, 255, 255, opacity, 0.0F, 0.0F, 1.0F, 1.0F);
    return before < DrawList::capacity && list.count == before + 1 ? &list.drawings[before] : nullptr;
}

/* For one that is loaded. The game looks a texture up to draw it, and the first number of what it adds to its list is
 * where the texture is, so an invisible one tells the size. */
float ratioOf(const Texture &texture) {
    constexpr float wide = 2.0F;
    constexpr uint16_t largest = 0x2000;
    if (!texture.ownShape) {
        return texture.square ? 1.0F : wide;
    }
    constexpr Box anywhere = {.x = 0.0F, .y = 0.0F, .width = 1.0F, .height = 1.0F};
    constexpr int32_t invisible = 0;
    const Drawing *const drawing = draw(texture.name, anywhere, invisible);
    const auto size = memory::read<GameTexture>(drawing ? drawing->data[0] : 0);
    const bool isKnown = size.width != 0 && size.height != 0 && size.width <= largest && size.height <= largest;
    return isKnown ? static_cast<float>(size.width) / static_cast<float>(size.height) : 1.0F;
}

} // namespace

void resetPreview() {
    cache.forget();
    wanted = {};
    shown = {};
    drawn = false;
}

bool isPreviewVisible() {
    return wanted.name != 0;
}

bool isPreviewOfUsual() {
    return wanted.isOfUsual;
}

bool lastPreviewDrawing(Drawing &out) {
    if (drawn) {
        out = lastDrawing;
    }
    return drawn;
}

/* The game empties the list of a frame before it runs the scripts, but some of them run earlier, and sometimes the
 * frame hook is not called at all. What the tick drew is then missing in that frame. */
void restorePreview(const Drawing &drawing) {
    DrawList &list = drawListOf(addresses::frameDrawn);
    const uint32_t count = list.count;
    for (uint32_t i = 0; i < count && i < DrawList::capacity; i++) {
        if (__builtin_memcmp(&list.drawings[i], &drawing, sizeof drawing) == 0) {
            return;
        }
    }
    if (count < DrawList::capacity) {
        list.drawings[count] = drawing;
        list.count = count + 1;
    }
}

void updatePreview(const Navigation &navigation, const Theme &theme) {
    if (!areKnown(needs<addresses::textureRequest, addresses::textureRelease, natives::textureLoaded,
                        natives::drawTexture, addresses::drawLists, addresses::frameIndex, addresses::frameDrawn>)) {
        return;
    }
    const Navigation::Level &level = navigation.top();
    wanted = navigation.isOpen() && theme.showsPictures ? pictureAt(*level.page, level.cursor) : Texture{};
    if (wanted.name == 0) {
        shown = {};
    } else {
        cache.use(wanted.name);
        cache.use(pictureAt(*level.page, level.cursor + 1).name);
        cache.use(pictureAt(*level.page, level.cursor - 1).name);
        if (shown.name != wanted.name && cache.isLoaded(wanted.name)) {
            shown = wanted;
            shownRatio = ratioOf(shown);
        }
        cache.use(shown.name);
    }
    cache.releaseUnused();
    drawn = drawn && shown.name != 0;
    if (shown.name != 0) {
        constexpr int32_t opaque = 255;
        const Box place = Card(theme, Panel(theme, navigation.visibleRows())).picture;
        if (const Drawing *const drawing = draw(shown.name, fitted(place, shownRatio), opaque)) {
            lastDrawing = *drawing;
            drawn = true;
        }
    }
}

} // namespace ol
