#pragma once

#include "ol/types.hpp"

namespace ol {

/* The game has room for the pictures of one banner only. The loader keeps all of them, and brings the one that the core
 * asks for. */
struct BannerBox {
    static constexpr int32_t none = -1;
    static constexpr int32_t ownHeader = 100; /* on top of a Banner: the header of the player, and the footer of that banner */

    /* By the loader, before the core starts. */
    uint64_t room;
    uint32_t size;

    int32_t wanted; /* by the core, a Banner, maybe with `ownHeader` */
    int32_t there;  /* by the loader: whose pictures are in the room, or none while it writes them */

    /* By the loader. The header of the player goes to the start of the room, as the others do. */
    uint32_t ownRoom;   /* that it may take, or 0 when there was none at the start */
    uint32_t isOwnGone; /* a later loader could not read it again, so the menu does without */
};

} // namespace ol
