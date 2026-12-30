#pragma once

#include "ol/ol.hpp"

extern const ol::Page movesPage;
extern const ol::Feature movesFeature;

namespace moves {

/* Slow motion, for the page of the world. */
extern int32_t slowness;
extern const char *const slowNames[];

/* The same for one frame, such as while aiming: part of the normal speed. Call it every frame. The slowest wish counts. */
void slowFor(float speed);

/* Call every frame while the player is on foot, alive and not flying. */
void update(const ol::Player &player);

/* Both every frame before update(), so that they know when a jump or a sprint starts. */

/* Carries each jump of the player that high in metres, or 0 for the game's own. True from the start of such a jump
 * until they are down again. */
bool jumpHigh(const ol::Player &player, float height);

/* The game's own sprint up to that speed in metres per second, or 0 for as it is. It follows the ground, and stops at
 * walls and where there is no ground. */
void sprint(const ol::Player &player, float speed);

/* What the player jumps with, which the control scheme decides, and the other one of Cross and Square. Both are Square
 * until they have jumped. */
uint32_t jumpButton();
uint32_t otherButton();

/* Ends slow motion, the jumps in the air and walking through walls, which are not switches among the settings. */
void stop();

} // namespace moves
