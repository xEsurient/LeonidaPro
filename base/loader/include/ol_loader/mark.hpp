#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

/*
 * Tells by its content whether a file is a payload of this menu, and of which version. Its name says nothing.
 *
 * Since 1.52.0 each payload has a mark, see mark.cpp. It leads to where the payload starts, so a file that only carries
 * a payload of ours in it, such as an installer, is not taken for one. The releases before that are known by their
 * checksums.
 */

namespace ol::loader {

/* The start of a mark. After it: how far it is from there to the first instruction of the payload, and, from the place
 * of that number plus 4, to a text like "leonidapro 1.52.0". Both are 32 bits with a sign. Behind the end of that text there can be another one
 * with the build ID, like "build=1a2b3c4". */
inline constexpr size_t markSize = 16;
std::string_view markStart();

/* The version as in ol/update.hpp, or nothing for a file that is not ours. `id` is version::menuId. */
std::optional<int32_t> versionOf(std::span<const uint8_t> file, std::string_view id);

/* The build ID in the same file, or empty for one that does not say it. */
std::string buildOf(std::span<const uint8_t> file, std::string_view id);

/* No payload of ours is smaller or larger. */
inline constexpr size_t smallestPayload = size_t{64} * 1024;
inline constexpr size_t largestPayload = size_t{16} * 1024 * 1024;

} // namespace ol::loader
