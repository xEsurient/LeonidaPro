#pragma once

#include "ol/ol.hpp"

/* Lets the game's garage script take a car that the game keeps for itself, such as the one-of-a-kind ones. Only while one
 * such car is added: the script is changed in memory, never in a file, and has to be put back right after. */
namespace standout {

/* Whether the places in the script are known for this version of the game. */
bool isPossible();

/* `code` is where the program of the garage script begins. Returns false, with the script as the game has it, when any of
 * the places is not as expected. */
bool allow(uintptr_t code);

/* Puts back what is changed, also by a menu that was there before. Returns false when that has to be tried again. */
bool putBack(uintptr_t code);

} // namespace standout
