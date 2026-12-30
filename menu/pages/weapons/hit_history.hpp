#pragma once

#include "ol/ol.hpp"

/* Whom the bullets of the player really hit. The game remembers the last ten hits of each person: who did it, with what and
 * when. So every pellet and every bullet of a burst is in there. The idea is from OpenLeonidaMenu (MIT). */
class HitHistory {
  public:
    /* Once a frame or less often. Calls `use` for each person that a gun of the player hit since the last time, with all that
     * these hits did together. The first time it only learns what is old. */
    void update(const ol::Player &player, void (*use)(const ol::Person &person, float damage));

    void forget() { *this = {}; }

    static constexpr auto needs =
        ol::listOf<menu::addresses::damageHistory, menu::values::damageHits, menu::values::damageHitCount>;

  private:
    uint32_t seen_ = 0; /* the time of the newest hit, in milliseconds of the game */
    bool isWatching_ = false;
};
