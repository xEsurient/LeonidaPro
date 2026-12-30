#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

#include "core/host.hpp"
#include "ui_images.hpp"

/* The pictures of the banners, of which only one has room in the game, see core/banner_box.hpp. */

namespace ol::loader {

constexpr std::span<const uint8_t> pictureBytes(const Picture &picture) {
    return {picture.data, picture.size};
}

/* In the room, the header is at the start and the footer at the end. */
constexpr size_t bannerSize(int32_t banner) {
    return size_t{artwork::headers[banner].size} + artwork::footers[banner].size;
}

inline constexpr size_t bannerRoom = [] {
    size_t most = 0;
    for (int32_t i = 0; i < bannerCount; i++) {
        most = std::max(most, bannerSize(i));
    }
    return most;
}();

/* The header of the player is shown with the footer of any banner. */
inline constexpr size_t footerRoom = [] {
    size_t most = 0;
    for (const Picture &footer : artwork::footers) {
        most = std::max(most, size_t{footer.size});
    }
    return most;
}();

constexpr size_t roomWith(size_t ownHeader) {
    return ownHeader == 0 ? bannerRoom : std::max(bannerRoom, ownHeader + footerRoom);
}

constexpr uint64_t footerPlace(uint64_t room, size_t roomSize, int32_t banner) {
    return room + roomSize - artwork::footers[banner].size;
}

} // namespace ol::loader
