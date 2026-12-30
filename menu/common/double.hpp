#pragma once

#include "ol/ol.hpp"

/* Somebody who looks like the player and shows a weapon or clothes for as long as the menu is open. The player gets and wears
 * nothing of it, so there is nothing to put back and nothing of it can get into the save. There is one at a time. */
namespace showing {

/* In their hands, with its own look. Says why not. */
void weapon(const ol::WeaponVariant &variant);

/* On top of what the player wears. A piece that they wear already comes off, unless it stays. `changed` runs a moment after each
 * change, and when they are gone. Says why not. */
void clothes(const ol::ClothesPiece &piece, bool stays, void (*changed)());

/* Several pieces, or one that needs more than that: `dress` gets them once they wear what the player wears. */
void clothes(bool (*dress)(const ol::Person &person), void (*changed)());

/* For a list of weapons, in every frame: who stays on a row for a moment sees that one, until they go to another row. An empty one
 * for every other row. Says nothing when it cannot be. */
void ofRow(const ol::WeaponVariant &weapon);

/* Whether ofRow() does that. */
extern bool isRowShown;

/* Who wears the clothes, or an empty one. */
ol::Person model();

void sendAway();

/* Whether the menu is closed, a mission began, or the player went away: then what is only there to look at goes. */
bool isOver(const ol::Entity &shown);

/* Whether something can be shown now. Says why not. */
bool canStart();

inline constexpr auto needs = ol::listOf<ol::personNeeds, ol::Entity::removeNeeds, ol::natives::entityFreeze>;

extern const ol::Feature feature;

} // namespace showing
