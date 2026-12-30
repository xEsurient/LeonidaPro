#include "ol/made_theme.hpp"

#include "core/own_look.hpp"
#include "ol/text.hpp"

namespace ol {

namespace {

/* A shade in one number, with a bit that tells it from none. */
constexpr uint32_t isMade = 1U << 23U;

} // namespace

MadeTheme madeThemes[mostMade];
char madeNames[mostMade][sizeof MadeTheme::name] = {"My theme", "My theme 2"};

Shade MadeTheme::color(MadeColor which) const {
    const uint32_t color = colors[static_cast<int32_t>(which)];
    if ((color & isMade) != 0) {
        return {.hue = static_cast<int32_t>((color >> 14U) & 0x1FFU) % 360,
                .strength = clamp(static_cast<int32_t>((color >> 7U) & 0x7FU), 0, 100),
                .brightness = clamp(static_cast<int32_t>(color & 0x7FU), 0, 100)};
    }
    const Accent &first = accents[0];
    const uint32_t usual[] = {first.left, first.right, first.background, first.text, first.light};
    static_assert(count(usual) == madeColorCount);
    return shadeOf(usual[static_cast<int32_t>(which)]);
}

void MadeTheme::setColor(MadeColor which, const Shade &shade) {
    colors[static_cast<int32_t>(which)] = isMade | (static_cast<uint32_t>(shade.hue) << 14U) |
                                          (static_cast<uint32_t>(shade.strength) << 7U) | static_cast<uint32_t>(shade.brightness);
}

void MadeTheme::copy(const Accent &accent) {
    setColor(MadeColor::Main, shadeOf(accent.left));
    setColor(MadeColor::Second, shadeOf(accent.right));
    setColor(MadeColor::Background, shadeOf(accent.background));
    setColor(MadeColor::Text, shadeOf(accent.text));
    setColor(MadeColor::Highlight, shadeOf(accent.light != 0 ? accent.light : accent.text));
}

void MadeTheme::copyTheme(int32_t accent) {
    const int32_t made = madePlaceOf(accent);
    if (made < 0) {
        copy(accents[accent]);
        return;
    }
    for (int32_t i = 0; i < madeColorCount; i++) {
        colors[i] = madeThemes[made].colors[i];
    }
}

void MadeTheme::copyFileTheme(int32_t own) {
    Theme theme = {};
    theme.own = own;
    copy(accentOf(theme));
}

Accent MadeTheme::accent() const {
    const uint32_t background = colorOf(color(MadeColor::Background));
    return {
        .left = colorOf(color(MadeColor::Main)),
        .right = colorOf(color(MadeColor::Second)),
        .background = background,
        .text = readable(colorOf(color(MadeColor::Text)), background, readableText),
        .light = colorOf(color(MadeColor::Highlight)) | 1U, /* 0 would show the banner as it is */
    };
}

int32_t madePlaceOf(int32_t accent) {
    for (int32_t i = 0; i < mostMade; i++) {
        if (accentNames[accent] == madeNames[i]) {
            return i;
        }
    }
    return -1;
}

void useMadeTheme(int32_t place) {
    for (int32_t i = 0; accentNames[i]; i++) {
        if (madePlaceOf(i) == place) {
            config.theme.accent = i;
            config.theme.own = 0;
        }
    }
    updateMadeTheme();
}

void updateMadeTheme() {
    constexpr const char *usual[] = {"My theme", "My theme 2"};
    static_assert(count(usual) == mostMade);
    for (int32_t i = 0; i < mostMade; i++) { /* nothing else may change a name, as the choice of a theme shows them */
        copyText(madeNames[i], madeThemes[i].name[0] != '\0' ? madeThemes[i].name : usual[i]);
    }
    const int32_t place = madePlaceOf(config.theme.accent);
    config.theme.made = place >= 0 ? madeThemes[place].accent() : Accent{};
}

} // namespace ol
