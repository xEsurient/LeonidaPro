#pragma once

#include "ol/install.hpp"
#include "ol/types.hpp"

namespace ol {

/* How the core asks the loader for another version of the menu. Each part is written by one side only. */
struct InstallBox {
    /* By the core. */
    struct Wanted {
        int32_t version; /* as in ol/update.hpp */
        uint32_t number; /* rises with each time that the player asks, and is written last */
        uint32_t isKept; /* the player also wants a file of it in the folder of the menu */
    };

    /* By the loader. */
    struct Answer {
        uint32_t number; /* what it is about */
        InstallStage stage;
        int32_t percent;
    };

    Wanted wanted;
    Answer answer;
    uint64_t askedAt; /* on the clock of the core, which nobody else looks at */
};

} // namespace ol
