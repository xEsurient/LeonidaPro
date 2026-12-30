#pragma once

#include "ol/ol.hpp"

/* How the speed is shown while the player is in a vehicle: as an instrument that is drawn in the HUD, with the engine and the gear,
 * or as a line of text. */

struct Speedometer {
    enum class Style : int32_t { Street, Slim, Simple, Festival, Classic };

    int32_t style;   /* index into speedometerStyles */
    int32_t place;   /* index into speedometerPlaces */
    int32_t size;    /* index into speedometerSizes */
    int32_t colours; /* index into speedometerColours */
};

extern Speedometer speedometer;

inline constexpr const char *speedUnitNames[] = {"km/h", "mph", nullptr};
inline constexpr const char *speedometerStyles[] = {"Street", "Slim", "Simple", "Festival", "Classic", nullptr};
inline constexpr const char *speedometerPlaces[] = {"Bottom right", "Bottom middle", "Above the minimap", "Top left", "Top right",
                                                    nullptr};
inline constexpr const char *speedometerSizes[] = {"Small", "Normal", "Large", nullptr};
inline constexpr const char *speedometerColours[] = {"Its own", "Menu theme", "Horizon", nullptr};

/* Call it in every frame in which it should be there. `unit` is an index into speedUnitNames. */
void showSpeed(const ol::Vehicle &vehicle, int32_t unit);

extern const ol::Feature speedometerFeature;
