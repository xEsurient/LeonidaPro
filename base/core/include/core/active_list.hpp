#pragma once

#include "ol/feature.hpp"

/* Which features are on, by name. These are the switches that "Turn everything off" ends, and a few that the menu adds, but
 * none that only change how something looks, and no option of a switch that is off. */

namespace ol {

struct ActiveList {
    static constexpr int32_t mostNames = 24; /* more than there is room for */

    int32_t count = 0;                  /* also of those without a name here */
    const char *names[mostNames] = {}; /* in the order of the pages */
};

/* Goes through the pages once and keeps their switches. Call it after the settings are loaded. */
void findSwitches();

/* Those that are on now, whatever turned them on. */
void fillActive(ActiveList &list);

/* All that can be in the list. */
int32_t switchCount();

} // namespace ol
