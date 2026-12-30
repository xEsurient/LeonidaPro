#pragma once

#include "ol/types.hpp"

namespace ol {

/* Whether the game has a dictionary of textures with this name. The game does not say so when one is requested: it only
 * never loads. Also false when it cannot be told, so that nothing is asked for that may not be there. */
bool hasTexture(uint64_t name);

} // namespace ol
