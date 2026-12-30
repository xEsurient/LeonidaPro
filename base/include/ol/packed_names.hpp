#pragma once

#include "ol/types.hpp"

/*
 * The names of a long table, one after the other in one text and each of them once. A place in it takes 2 or 4 bytes,
 * and a pointer 8. All of it is worked out while building, so the table itself can be written with plain names:
 *
 *     constexpr NamePlaces places = placesOf(table);            // of anything with a `name`
 *     constexpr NameText names = textOf<places.size>(table, places);
 *
 *     names.at(places.at[3])                                    // table[3].name
 */

namespace ol {

template <int32_t count> struct NamePlaces {
    uint32_t at[count] = {};
    bool isFirst[count] = {}; /* no entry before it has the same name */
    uint32_t size = 0;
};

template <uint32_t size> struct NameText {
    char text[size] = {};

    [[nodiscard]] constexpr const char *at(uint32_t place) const { return &text[place]; }
};

template <typename Entry, int32_t count> consteval NamePlaces<count> placesOf(const Entry (&table)[count]) {
    constexpr uint32_t slots = 16384; /* a hash table with the number of an entry and 1, or 0 */
    static_assert(count < slots / 2);
    NamePlaces<count> places;
    uint16_t seen[slots] = {};
    for (int32_t i = 0; i < count; i++) {
        const char *const name = table[i].name;
        const auto length = static_cast<uint32_t>(__builtin_strlen(name));
        const auto letter = [name](uint32_t at) { return static_cast<uint32_t>(static_cast<uint8_t>(name[at])); };
        uint32_t slot = length;
        if (length > 0) {
            slot = (slot * 31) + letter(0);
            slot = (slot * 31) + letter(length / 3);
            slot = (slot * 31) + letter(length / 2);
            slot = (slot * 31) + letter(length - (length > 1 ? 2 : 1));
            slot = (slot * 31) + letter(length - 1);
        }
        slot %= slots;
        while (seen[slot] != 0 && __builtin_strcmp(table[seen[slot] - 1].name, name) != 0) {
            slot = (slot + 1) % slots;
        }
        if (seen[slot] != 0) {
            places.at[i] = places.at[seen[slot] - 1];
            continue;
        }
        seen[slot] = static_cast<uint16_t>(i + 1);
        places.at[i] = places.size;
        places.isFirst[i] = true;
        places.size += length + 1;
    }
    return places;
}

template <uint32_t size, typename Entry, int32_t count>
consteval NameText<size> textOf(const Entry (&table)[count], const NamePlaces<count> &places) {
    NameText<size> names;
    for (int32_t i = 0; i < count; i++) {
        if (places.isFirst[i]) {
            __builtin_memcpy(&names.text[places.at[i]], table[i].name, __builtin_strlen(table[i].name) + 1);
        }
    }
    return names;
}

} // namespace ol
