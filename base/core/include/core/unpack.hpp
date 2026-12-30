#pragma once

#include "ol/types.hpp"

/* Unpacks what zlib packed as raw deflate data, with a window of 2 KB (wbits=-11). The pictures of the menu are kept like
 * that, as the game has little memory for them. */

namespace ol {

/* Gets one byte after the other. Returns false when it has no room for more. */
using TakeByte = bool(void *context, uint8_t byte);

/* Returns whether all of it was good. It never reads past the end of the data. */
bool unpack(const uint8_t *packed, size_t size, TakeByte *take, void *context);

} // namespace ol
