#pragma once

#include "teleport/map_mark.hpp"

#include "ol/ol.hpp"

namespace places {

inline constexpr const char *nearestNames[] = {"Your last list", "All that the game records", nullptr};

/* Keeps a mark of its own on the map at the nearest place that is not done yet. */
class NearestLeft {
  public:
    static inline bool isOn;
    static inline int32_t which;

    /* Call it in every frame. */
    void update();

    /* Also takes the mark away. The game may refuse that a few times, and then keeps it. */
    void stop();

    /* The next look finds the one in the save that is loaded. */
    void forget();

    void write(ol::TextWriter &out) const;

  private:
    void look();

    const ol::CatalogEntry *target_ = nullptr;
    MapMark mark_;
    int32_t tries_ = 0; /* of the game that made no mark */
};

extern NearestLeft nearest;

inline constexpr auto nearestNeeds = ol::listOf<menu::addresses::discoverables, menu::natives::mapMarkAdd,
                                                menu::natives::mapMarkMove, menu::natives::markRemove>;

} // namespace places
