#include "ol/feature.hpp"

namespace ol {

void turnSwitchesOff(bool alsoLooks) {
    for (const Feature *const feature : menuDefinition.features) {
        if (feature->switches == Switches::EndLooks && !alsoLooks) {
            continue;
        }
        for (const Setting &setting : feature->settings) {
            if (bool *const on = setting.toggle(); on && feature->switches != Switches::Stay && !setting.isOnAtFirst()) {
                *on = false;
            }
        }
        if (feature->clear) {
            feature->clear();
        }
    }
}

void turnFeaturesOff() {
    turnSwitchesOff(true); /* first, so that nothing of it is on when a feature stops */
    for (const Feature *const feature : menuDefinition.features) {
        if (feature->stop) {
            feature->stop();
        }
    }
}

} // namespace ol
