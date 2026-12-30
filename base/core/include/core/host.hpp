#pragma once

#include "core/shared.hpp"
#include "ol/input.hpp"
#include "ol/native.hpp"
#include "ol/theme.hpp"
#include "ol/types.hpp"

/*
 * What the loader hands to the core, and the functions its hooks call. The loader fills the table
 * for the running game, so the core never depends on a game version or on where the game is mapped.
 */

namespace ol {

/* Stands for an entry the running game version does not have. */
inline constexpr uint64_t unknownOffset = UINT64_MAX;

/* The data starts with 256 RGB colours. After them is the number of its colour for each pixel, packed as in unpack.hpp. */
struct Picture {
    static constexpr uint64_t colors = 256;

    const uint8_t *data;
    uint32_t size; /* of the data */
    int32_t width;
    int32_t height;
};

/* The colors of one of the player's own themes, as in Accent. */
struct OwnTheme {
    char name[24];
    uint32_t left;
    uint32_t right;
    uint32_t background;
    uint32_t text;
};

struct Host {
    uint64_t offsets[offsetCount]; /* live addresses and plain values, by OffsetId::index */
    uint64_t imageBase;

    uint64_t (*clock)(); /* microseconds; may be nullptr */

    /* The system's sceKernelQueryMemoryProtection: 0 when the address is mapped. May be nullptr. */
    int32_t (*queryMemory)(uintptr_t address, uintptr_t *start, uintptr_t *end, uint32_t *protection);

    /* The system's sceKernelVirtualQuery, only to tell the log what it says. May be nullptr. */
    int32_t (*describeMemory)(uintptr_t address, int32_t flags, void *info, size_t size);

    /* By Banner, all in the same room, the headers at its start and the footers at its end: see BannerBox for whose are there. */
    Picture headers[bannerCount];
    Picture footers[bannerCount];

    /* What the player put on the console. Not there, or wrong, is empty. */
    OwnTheme ownThemes[mostOwnThemes];
    int32_t ownThemeCount;
    Picture ownHeader; /* in the same room. Its size is what it may take there */
    char ownLookProblem[96];

    const char *gameVersion;
    const char *gameTitle;

    const char *settings; /* the saved text, or nullptr */
    size_t settingsLength;

    SharedBlock *shared;
};

/* The table given to startCore, or nullptr before it. */
const Host *host();

void startCore(const Host *host);

/* Forgets the last help text. */
void resetHelp();

/* The loader finds these by name. */
extern "C" {

/* Does the work of one game frame, on the first call in it. Natives must be allowed on this thread at this time. */
void ol_core_tick();

/* What the game gets to see of the controller. The trampoline writes the sticks over the ones it read. */
struct PadAnswer {
    uint32_t flipped; /* buttons: held ones that the game does not see, and others that it sees as held */
    uint8_t leftX;    /* centered at 128 */
    uint8_t leftY;
    uint8_t rightX;
    uint8_t rightY;
};
static_assert(sizeof(PadAnswer) == sizeof(uint64_t), "it must fit into one register");
static_assert(offsetof(PadAnswer, leftX) == 4 && offsetof(PadAnswer, rightY) == 7, "it must match the trampoline");

/* Possibly on another thread than the tick. Sticks are signed and centered at 0. */
PadAnswer ol_core_pad(uint32_t held, int8_t leftX, int8_t leftY, int8_t rightX, int8_t rightY);

/* From the controller hook: ol_core_pad and then, unless the game loads or is paused, ol_core_tick. The game reads the
 * controller once per frame. */
PadAnswer ol_core_controller(uint32_t held, int8_t leftX, int8_t leftY, int8_t rightX, int8_t rightY);

/* From the render thread's Acquire hook, with the render holder. */
void ol_core_render(void *holder);

/* From the ImageCreator hook. Returns a GFx image for one of the menu's own URLs, or nullptr to let
 * the game handle it. */
void *ol_core_image(void *creator, void *args, void *url);

/* From the hook on every playing sound of the game, on its audio threads. `hasSamples` is what the game's own routine
 * returned. */
void ol_core_sound(void *sound, bool hasSamples);

/* The loader writes the address of the host table here once everything is in place, and the first hook that runs
 * starts the core. */
extern const Host *ol_boot_host;
}

} // namespace ol
