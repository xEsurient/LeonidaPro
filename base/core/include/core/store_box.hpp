#pragma once

#include "ol/types.hpp"

namespace ol {

/* How the core asks the loader about the copies of the menu that the console keeps. Each part is written by one side
 * only. */
struct StoreBox {
    enum class What : uint32_t { Look, Update };
    enum class Stage : uint32_t { None, Looking, Updating, Known };

    /* By the core. */
    struct Wanted {
        What what;
        uint32_t keepsFile; /* also one of our own, see Setting update_keep_file */
        uint32_t number;    /* rises with each question, and is written last */
    };

    /* By the loader, the texts first. They always end within their room. */
    struct Texts {
        char row[48];        /* what there is, as the value of a row */
        char text[300];      /* the same in full, with what to do */
        char places[160];    /* what an update changes, or empty when there is nothing to update */
        uint32_t canUpdate;  /* something is there that is older. When not, `places` is where a first one would go */
        char followers[160]; /* what follows when a newer version is installed */
    };
    struct Answer {
        uint32_t number; /* what it is about */
        Stage stage;
    };

    Wanted wanted;
    Texts texts;
    Answer answer;
    uint64_t askedAt; /* on the clock of the core, which nobody else looks at */
};

} // namespace ol
