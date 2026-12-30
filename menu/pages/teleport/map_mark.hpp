#pragma once

#include "ol/ol.hpp"

namespace places {

/* A mark on the map that moves along when it is put somewhere else. */
class MapMark {
  public:
    void put(const ol::Vec3 &place);
    void takeAway();

    /* For another save, where the number means nothing any more. */
    void forget() { number_ = 0; }

    [[nodiscard]] bool isThere() const { return number_ != 0; }

  private:
    uint32_t number_ = 0; /* the game's */
    ol::Vec3 place_;
};

} // namespace places
