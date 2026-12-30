#include "core/images.hpp"

#include "core/host.hpp"
#include "core/own_look.hpp"
#include "core/unpack.hpp"
#include "ol/color.hpp"
#include "ol/log.hpp"
#include "ol/text.hpp"
#include "ol/theme.hpp"

namespace ol {

namespace {

/* The game passes it by value as two packed floats in one register. */
struct Vec2 {
    float x, y;
};

struct ImageSize {
    uint32_t width;
    uint32_t height;
};

using CreateImage = void *(uint64_t, uint64_t, ImageSize *size, uint64_t, uint64_t, uint64_t);

/* Wraps a texture the game already has, named by hash, as a GFx image. */
using WrapTexture = void *(uint64_t manager, uint64_t dictionary, uint32_t texture, uint32_t flags, uint32_t, uint32_t,
                           Vec2 origin, Vec2 size);

uint64_t field(const void *object, ValueId place) {
    return *reinterpret_cast<const uint64_t *>(static_cast<const uint8_t *>(object) + place.get());
}

void releaseImage(void *image) {
    using Release = void(void *image);
    Release *const *functions = *static_cast<Release *const *const *>(image);
    functions[values::imageReleaseSlot.get()](image);
}

constexpr char numberedUrl[] = "img://0/";
constexpr int32_t firstBanner = 1869375500;

/* How a picture gets the colors of a theme. */
enum class Coloring : uint8_t {
    None,
    Shares,     /* it has the share of the left color in place of red, of the right one of green, and of a third one of blue */
    Brightness, /* it has colors, and their brightness gives such shares */
};

/* What to show, and the colors for it. */
struct Look {
    Picture picture = {};
    Coloring coloring = Coloring::None;
    uint32_t parts[3] = {};           /* left, right and the third color */
    int32_t inRoom = BannerBox::none; /* what has to be in the room for it, see BannerBox */
};

/* For a picture with colors: dark places get the right color, an evening sky the left one, and lettering and lamps the
 * light one. */
struct Tint {
    uint8_t brightness;
    uint8_t shares[3];
};
constexpr Tint tints[] = {
    {.brightness = 0, .shares = {0, 40, 0}},     {.brightness = 40, .shares = {6, 170, 0}},
    {.brightness = 75, .shares = {62, 205, 0}},  {.brightness = 125, .shares = {160, 90, 0}},
    {.brightness = 178, .shares = {225, 10, 60}}, {.brightness = 205, .shares = {90, 0, 190}},
    {.brightness = 225, .shares = {14, 0, 241}}, {.brightness = 255, .shares = {0, 0, 255}},
};

void toShares(uint8_t *color) {
    const uint32_t brightness = ((77U * color[0]) + (150U * color[1]) + (29U * color[2])) >> 8U; /* at most 255 */
    int32_t above = 1;
    while (tints[above].brightness < brightness) {
        above++;
    }
    const Tint &low = tints[above - 1];
    const Tint &high = tints[above];
    const uint32_t span = high.brightness - low.brightness;
    const uint32_t at = brightness - low.brightness;
    for (int32_t i = 0; i < 3; i++) {
        color[i] = static_cast<uint8_t>(((low.shares[i] * (span - at)) + (high.shares[i] * at)) / span);
    }
}

/* So one scene suits every theme. */
void mix(uint8_t *color, const uint32_t (&parts)[3]) {
    const uint8_t shares[] = {color[0], color[1], color[2]};
    for (int32_t i = 0; i < 3; i++) {
        uint32_t sum = 127;
        for (int32_t part = 0; part < 3; part++) {
            sum += shares[part] * ((parts[part] >> static_cast<uint32_t>(16 - (i * 8))) & 0xFFU);
        }
        color[i] = static_cast<uint8_t>(sum < 255U * 255U ? sum / 255U : 255U);
    }
}

/* Puts one pixel after the other into a texture. */
struct Pixels {
    uint8_t colors[Picture::colors][4];
    uint8_t *line;
    uint64_t pitch;
    int32_t width;
    int32_t lines; /* that are still missing */
    int32_t x = 0;

    bool take(uint8_t color) {
        if (lines == 0) {
            return false;
        }
        __builtin_memcpy(line + (static_cast<uint64_t>(x) * 4), colors[color], 4);
        if (++x == width) {
            x = 0;
            line += pitch;
            lines--;
        }
        return true;
    }
};

bool write(const Look &look, uint8_t *data, uint64_t pitch) {
    constexpr uint64_t paletteSize = Picture::colors * 3;
    const Picture &picture = look.picture;
    Pixels pixels;
    pixels.line = data;
    pixels.pitch = pitch;
    pixels.width = picture.width;
    pixels.lines = picture.height;
    for (uint64_t i = 0; i < Picture::colors; i++) {
        __builtin_memcpy(pixels.colors[i], picture.data + (i * 3), 3);
        pixels.colors[i][3] = 255;
        if (look.coloring == Coloring::Brightness) {
            toShares(pixels.colors[i]);
        }
        if (look.coloring != Coloring::None) {
            mix(pixels.colors[i], look.parts);
        }
    }
    return unpack(picture.data + paletteSize, picture.size - paletteSize,
                  [](void *context, uint8_t color) { return static_cast<Pixels *>(context)->take(color); }, &pixels) &&
           pixels.lines == 0;
}

int32_t roomOf(const LookParts &look) {
    return static_cast<int32_t>(look.banner) + (look.hasOwnHeader ? BannerBox::ownHeader : 0);
}

bool isThere(int32_t inRoom) {
    return __atomic_load_n(&host()->shared->banner.there, __ATOMIC_SEQ_CST) == inRoom;
}

bool isUsable(const Picture &picture) {
    return picture.data && picture.size > Picture::colors * 3 && picture.width > 0 && picture.height > 0;
}

Coloring coloringOf(const LookParts &look) {
    if (look.accent->light == 0) {
        return Coloring::None;
    }
    if (look.banner != Banner::City) {
        return Coloring::Shares;
    }
    return look.accent->keepsCity ? Coloring::None : Coloring::Brightness;
}

/* The third color, of the lettering. Its edge is dark, about as much as this share of the right color, so it must be light also
 * when the player has a theme with dark texts. */
uint32_t letteringOf(const LookParts &look) {
    constexpr float edgeShare = 0.3F;
    constexpr float enough = 10.0F; /* as what is around the edge can be brighter */
    constexpr float lighter = 0.85F;
    const Accent &accent = *look.accent;
    const uint32_t color = look.banner == Banner::MapLines ? accent.text : accent.light;
    return contrastOf(color, mixed(0, accent.right, edgeShare)) >= enough ? color : mixed(color, 0xFFFFFF, lighter);
}

/* The header or the footer of a theme, or nothing for a URL of the game. This is the one place that chooses them. */
Look lookAt(const char *url) {
    constexpr size_t startLength = sizeof numberedUrl - 1;
    constexpr size_t digits = 10;
    if (textLength(url) != startLength + digits || !sameBytes(url, numberedUrl, startLength)) {
        return {};
    }
    int64_t number = 0;
    for (size_t i = 0; i < digits; i++) {
        const char digit = url[startLength + i];
        if (digit < '0' || digit > '9') {
            return {};
        }
        number = (number * 10) + (digit - '0');
    }
    const int64_t place = number - firstBanner;
    if (place < 0 || place >= mostLooks * 2) {
        return {};
    }
    const LookParts look = partsOf(static_cast<int32_t>(place / 2));
    if (!look.accent) {
        return {};
    }
    const Accent &accent = *look.accent;
    if (look.hasOwnHeader && place % 2 == 0) {
        return {.picture = host()->ownHeader, .inRoom = roomOf(look)};
    }
    const auto banner = static_cast<int32_t>(look.banner);
    return {
        .picture = place % 2 == 0 ? host()->headers[banner] : host()->footers[banner],
        .coloring = coloringOf(look),
        .parts = {accent.left, accent.right, letteringOf(look)},
        .inRoom = roomOf(look),
    };
}

void *blurredScene(const void *creator, const void *args) {
    constexpr int32_t largest = 0x2000;
    const uint64_t manager = field(creator, values::creatorTextures);
    const auto *size = reinterpret_cast<const volatile int32_t *>(addresses::blurSize.get());
    const int32_t width = size[0];
    const int32_t height = size[1];
    if (!manager || width <= 0 || height <= 0 || width > largest || height > largest) {
        return nullptr;
    }
    auto *const wrap = addresses::gfxTextureImage.function<WrapTexture>();
    return wrap(manager, 0, static_cast<uint32_t>(values::blurTexture.get()),
                static_cast<uint32_t>(field(args, values::createArgsFlags)), 0x3fffff, 0, {.x = 0.0F, .y = 0.0F},
                {.x = static_cast<float>(width), .y = static_cast<float>(height)});
}

void *newImage(const Look &look) {
    const Picture &picture = look.picture;
    ImageSize size = {
        .width = static_cast<uint32_t>(picture.width),
        .height = static_cast<uint32_t>(picture.height),
    };
    void *image = addresses::gfxCreateImage.function<CreateImage>()(1, 1, &size, 0, 0, 0);
    if (!image) {
        return nullptr;
    }
    const auto *texture = reinterpret_cast<const void *>(field(image, values::imageTexture));
    if (!texture) {
        releaseImage(image);
        return nullptr;
    }
    const uint64_t pitch = field(texture, values::texturePitch);
    auto *data = reinterpret_cast<uint8_t *>(field(texture, values::textureData));
    if (__builtin_memcmp(texture, &size, sizeof size) != 0 || !data || pitch < uint64_t{size.width} * 4 ||
        field(texture, values::textureSize) < pitch * size.height) {
        log("[ol] gfx image texture unexpected");
        releaseImage(image);
        return nullptr;
    }
    const bool isWritten = write(look, data, pitch);
    if (!isThere(look.inRoom)) { /* the loader has begun with another one */
        releaseImage(image);
        return nullptr;
    }
    if (!isWritten) {
        log("[ol] a picture of the menu is damaged");
        releaseImage(image);
        return nullptr;
    }
    return image;
}

/* Whether we hold one of the game's blur requests. */
bool blurWanted;

} // namespace

NumberedUrl::NumberedUrl(const char *start, int32_t number) {
    TextWriter(text_).append(start, number);
}

NumberedUrl headerUrl(int32_t look) {
    return {numberedUrl, firstBanner + (look * 2)};
}

NumberedUrl footerUrl(int32_t look) {
    return {numberedUrl, firstBanner + (look * 2) + 1};
}

/* The dictionary of the game's map icons, and in it a texture as a signed 32-bit number. */
NumberedUrl iconUrl(uint32_t icon) {
    return {"img://7862371198674901435/", static_cast<int32_t>(icon)};
}

bool bringPictures(int32_t look) {
    const LookParts parts = partsOf(look);
    if (!parts.accent) {
        return true; /* there will never be any */
    }
    const int32_t inRoom = roomOf(parts);
    __atomic_store_n(&host()->shared->banner.wanted, inRoom, __ATOMIC_SEQ_CST);
    return isThere(inRoom);
}

void *createImage(const void *creator, const void *args, const void *url) {
    if (!url) {
        return nullptr;
    }
    /* The game's string: a tagged pointer to a header and then the text. */
    const uintptr_t string = *static_cast<const uintptr_t *>(url) & ~uintptr_t{3};
    if (!string) {
        return nullptr;
    }
    const auto *text = reinterpret_cast<const char *>(string + values::stringText.get());
    if (sameText(text, urls::blur)) {
        return blurredScene(creator, args);
    }
    const Look look = lookAt(text);
    return isThere(look.inRoom) && isUsable(look.picture) ? newImage(look) : nullptr;
}

void resetSceneBlur() {
    blurWanted = false;
}

void setSceneBlur(bool wanted) {
    if (wanted == blurWanted) {
        return;
    }
    __atomic_fetch_add(reinterpret_cast<int32_t *>(addresses::blurRequests.get()), wanted ? 1 : -1, __ATOMIC_ACQ_REL);
    blurWanted = wanted;
}

} // namespace ol
