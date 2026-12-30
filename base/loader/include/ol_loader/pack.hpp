#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace ol::loader {

/* Makes bytes smaller, in the form that core/unpack.hpp reads (deflate, looking back at most 2048 bytes). Never fails:
 * bytes without any order come out a little larger. */
std::vector<uint8_t> packed(std::span<const uint8_t> bytes);

} // namespace ol::loader
