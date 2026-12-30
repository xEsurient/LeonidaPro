#pragma once

#include "ol/ol.hpp"

/* Keys of settings that differ by a number at their end: garage0 to garage99. */
template <int32_t most> struct NumberedKeys {
    char text[most][20] = {};

    consteval explicit NumberedKeys(const char *name) {
        for (int32_t i = 0; i < most; i++) {
            char *out = text[i];
            for (const char *letter = name; *letter != '\0'; letter++) {
                *out++ = *letter;
            }
            if (i >= 10) {
                *out++ = static_cast<char>('0' + (i / 10));
            }
            *out = static_cast<char>('0' + (i % 10));
        }
    }
};

/* Shown when something new has no room in the file any more, see ol::doSettingsFit(). */
inline constexpr const char *settingsAreFull =
    "Not saved: the settings file is full. Delete a saved vehicle, outfit or loadout first.";
