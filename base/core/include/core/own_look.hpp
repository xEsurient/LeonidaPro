#pragma once

#include "ol/theme.hpp"

namespace ol {

/* Takes the player's themes from the host. */
void startOwnLook();

/* The colors that a theme starts from: of one of the player's own, or of the accent. */
const Accent &accentOf(const Theme &theme);

/* Whether these are colors of the player, and not one of our themes. */
bool isOwnAccent(const Theme &theme);

/* Gives the names of made_theme.hpp and the colors of the chosen one what the player made of them. For each tick. */
void updateMadeTheme();

/* Every number for the pictures of a look is below it. */
inline constexpr int32_t mostLooks = 100'000'000;

/* A number for the pictures that a theme has. It is another one for each change of what they show. */
int32_t lookOf(const Theme &theme);

struct LookParts {
    const Accent *accent = nullptr; /* nullptr for a number that is of no look */
    Banner banner = Banner::MapLines;
    bool hasOwnHeader = false;
};
LookParts partsOf(int32_t look);

/* Whether it is of a theme that the player makes, and so changes with each step of a color. */
bool isMadeLook(int32_t look);

} // namespace ol
