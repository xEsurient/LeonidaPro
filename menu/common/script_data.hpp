#pragma once

#include "ol/ol.hpp"

/* What a script gives to the game's own menus and its HUD, such as whether a mission can be left. It is there for as
 * long as the script wants. From OpenLeonidaMenu. */
class ScriptData {
  public:
    /* By the name of its class. Only from the tick, which may take the lock of the scripts. */
    static ScriptData find(uint32_t name);

    explicit operator bool() const { return values_ != 0; }

    /* Whether this bool is on. False when there is none. */
    [[nodiscard]] bool isOn(uint32_t field) const;

  private:
    uintptr_t fields_ = 0; /* a hash table with where each of them is */
    uintptr_t values_ = 0;
};

/* The game's hash for what is in a script, such as its classes and their fields. As textKeyOf, but capital letters count. */
constexpr uint32_t scriptNameOf(const char *name) {
    uint32_t hash = 0;
    for (; *name != '\0'; name++) {
        hash += static_cast<uint8_t>(*name);
        hash += hash << 10U;
        hash ^= hash >> 6U;
    }
    hash += hash << 3U;
    hash ^= hash >> 11U;
    return hash + (hash << 15U);
}
static_assert(scriptNameOf("QuitInstancedMission") == 0xa8cac2a0);

inline constexpr auto scriptDataNeeds =
    ol::listOf<menu::addresses::scriptData, menu::addresses::scriptClasses, menu::addresses::scriptObjects,
               ol::addresses::inventoryLock, ol::addresses::lockEnter, ol::addresses::lockLeave>;
