#pragma once

#include "ol/color.hpp"
#include "ol/theme.hpp"

/* Themes that the player makes in the menu. A menu that wants them ends accentNames with madeNames, and has no colors for
 * them in `accents`. */

namespace ol {

enum class MadeColor : int32_t { Main, Second, Background, Text, Highlight };
inline constexpr int32_t madeColorCount = static_cast<int32_t>(MadeColor::Highlight) + 1;

struct MadeTheme {
    char name[24]; /* empty for its usual one */
    uint32_t colors[madeColorCount]; /* by MadeColor, in their own form. 0 for the one of the first theme */

    [[nodiscard]] Shade color(MadeColor which) const;
    void setColor(MadeColor which, const Shade &shade);

    /* By the index into accentNames, and into ownThemeNames. */
    void copyTheme(int32_t accent);
    void copyFileTheme(int32_t own);

    /* As the menu shows it: a text that could not be read is lighter or darker than it was made. */
    [[nodiscard]] Accent accent() const;

  private:
    void copy(const Accent &accent);
};

/* The settings file has them, so the player keeps them. */
inline constexpr int32_t mostMade = 2;
extern MadeTheme madeThemes[mostMade];

/* What they are called now. */
extern char madeNames[mostMade][sizeof MadeTheme::name];

/* Which of them a theme is by its index into accentNames, or -1 for another one. */
int32_t madePlaceOf(int32_t accent);

/* Makes the menu show it, in place of a theme from a file too. */
void useMadeTheme(int32_t place);

} // namespace ol
