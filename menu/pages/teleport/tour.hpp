#pragma once

#include "teleport/place_search.hpp"

#include "ol/ol.hpp"

/* Going through a list, one place after the other. */

namespace places {

/* The list that was used last, and the place in each of them. Both from 1; 0 before the first one. */
extern uint32_t tourList[1];
extern uint32_t tourNow[mostLists];

/* The same as the ids of the entries plus 1, or 0. Another version of the menu may have its places in another order, so
 * these are what counts in a saved file. */
extern uint32_t tourLastId[1];
extern uint32_t tourIds[mostLists];

/* The list that goes on from the place that was chosen last, or nullptr. */
const ol::CatalogGroup *tourGroup();

void rememberPlace(const ol::CatalogEntry &entry);

/* After loading: finds the saved places in the lists of this version. */
void findTourPlaces();

void writeTourList(ol::TextWriter &out);

extern const ol::Page tourPage;

} // namespace places
