#pragma once

#include "ol/ol.hpp"

/* What the quick wheel of this menu has to offer: rows to tick, ready-made wheels, and slow motion while it is open. */

namespace wheelOffer {

extern int32_t slowness; /* index into slowNames */
extern const char *const slowNames[];

extern const ol::List<const ol::WheelGroup> groups;
extern const ol::List<const ol::WheelSet> sets;

extern const ol::Feature feature; /* before that of the moves, which slows the game down */

} // namespace wheelOffer
