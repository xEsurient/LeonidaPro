#pragma once

#include "core/banner_box.hpp"
#include "core/install_box.hpp"
#include "core/music_box.hpp"
#include "core/store_box.hpp"
#include "ol/text.hpp"
#include "ol/types.hpp"

namespace ol {

/* How the loader asks the core to let go of the game, so that another version can take its place. Loaders of other
 * versions read this too: only add to its end. */
struct LeaveBox {
    enum class Stage : uint32_t {
        Here,
        Leaving, /* the loader can take back that it asked until this, but not any more */
        Gone,    /* whatever the game still calls in the core does nothing */
    };

    /* Written by the loader. */
    uint64_t region; /* the memory of the core, with everything that belongs to it */
    uint64_t size;
    uint32_t isAsked;

    /* Written by the core. */
    Stage stage;
    uint32_t pointersLeft; /* what it could not take back, above all pointers to the core. For Gone; if not 0, its memory stays */

    /* Threads of the game in the trampolines, which count themselves. */
    uint32_t inside;
};
static_assert(sizeof(LeaveBox) == 0x20 && offsetof(LeaveBox, inside) == 0x1c);

/*
 * The block the loader maps next to the core. The core writes log lines and saved settings into it;
 * the resident loader polls it through the debugger and does the file I/O. It tells what the
 * sensors of the console say in return.
 */
struct SharedBlock {
    static constexpr uint32_t expectedMagic = 0x4F4C5348; /* "OLSH" */
    static constexpr int32_t logLineCount = 8;
    static constexpr int32_t logLineSize = 256;
    static constexpr int32_t settingsCapacity = 0x28000;

    uint32_t magic;
    volatile uint32_t logTail; /* count of lines written; the slot is index % logLineCount */
    char logLines[logLineCount][logLineSize];
    /* Odd while the in-game core is writing, even when the buffer is stable. */
    volatile uint32_t settingsSequence;
    volatile uint32_t settingsLength;
    char settings[settingsCapacity];
    /* Written by the loader, as the game itself may not ask for them. In degrees Celsius, 0 while not known. */
    volatile int32_t cpuTemperature;
    volatile int32_t chipTemperature;
    volatile int32_t fanSpeed; /* in percent, 0 while not known */
    volatile int32_t newestVersion; /* of the menu, see ol/update.hpp */
    MusicBox music;
    /* For the loader's log, to tell where the menu stands still. */
    volatile uint32_t controllerCalls;
    volatile uint32_t ticksStarted;
    volatile uint32_t ticksDone;
    LeaveBox leave;
    InstallBox install;
    StoreBox store;
    BannerBox banner;

    void log(const char *message);
    /* `write` returns the length of what it wrote. */
    void saveSettings(size_t (*write)(TextWriter &out));
};

} // namespace ol
