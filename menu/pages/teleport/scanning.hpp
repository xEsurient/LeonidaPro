#pragma once

#include "teleport/scan_list.hpp"

#include "ol/ol.hpp"

/* Going through what the phone can scan, and scanning it with the player's phone. */

namespace places {

inline constexpr int32_t scanKinds = 6;
inline constexpr const char *scanNames[] = {"Landmarks",       "Curiosities", "Sculptures",
                                            "No Flusher Tags", "Billboards",  "Street Art", nullptr};
extern int32_t scanKind;
extern uint32_t scanNow[scanKinds]; /* from 1; 0 before the first one */

inline constexpr const char *waitNames[] = {"Wait for my R1", "Go on by itself", nullptr};
extern int32_t scanWait;

/* The game opens the app while this button is held. The menu learns which one it is from the player. */
inline constexpr const char *phoneNames[] = {"Learn it from me", "Up", "Right", "Down", "Left", "Touchpad", nullptr};
extern int32_t phoneButton;

/* The chosen one, or nullptr. */
const ScanTarget *scanTarget();

/* Call it in every frame. */
void scan();

/* Without a word: the player goes somewhere else. */
void leaveScanning();

/* The same, and it does not know any more which way the sticks go. */
void resetScanning();

extern const ol::Page scanPage;

} // namespace places
