#pragma once

#include "ol/ol.hpp"

/* Collecting a list without the player. */

namespace places {

inline constexpr const char *buttonNames[] = {"Square", "Triangle", "Cross", "Circle", "L1", "Right on the pad", nullptr};
extern int32_t pickUpButton;
inline constexpr const char *amountNames[] = {"3 places", "10 places", "The whole list", nullptr};
extern int32_t amount;

/* Tells how far it got, when it runs. */
void endCollecting();

/* Call it in every frame. */
void collect();

/* Ends it without a word. */
void dropCollecting();

/* The same, for another save. */
void forgetCollecting();

extern const ol::Page collectPage;

} // namespace places
