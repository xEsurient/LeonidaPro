#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/host.hpp"

/* Themes and a header picture that the player put on the console. Everything in the files is checked, and what is wrong is
 * left out, so that the menu has its built-in look then. */

namespace ol::loader {

struct OwnLook {
    std::vector<OwnTheme> themes;
    std::vector<uint8_t> header; /* as in Picture, or empty */
    std::string problem;         /* of the last file that was left out */

    static constexpr int32_t headerWidth = 806; /* of the built-in ones too */
    static constexpr int32_t headerHeight = 218;
};

/* From themes.txt and header.bmp in a folder. A header of more bytes than that gets fewer colors, down to 16. */
OwnLook readOwnLook(const std::string &folder, size_t mostInHeader);

} // namespace ol::loader
