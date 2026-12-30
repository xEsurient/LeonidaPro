#pragma once

#include "ol/ol.hpp"

/* Clothes, hair, make-up and tattoos for the player, piece by piece. */
extern const ol::Page clothesPage;
extern const ol::Feature wardrobeFeature;

/* The fat and muscle of the player, which the game wears like clothes. */
extern const ol::Page bodyShapePage;
extern const ol::Feature bodyShapeFeature;

/* Hats, glasses, masks, ties and more that only people in the street have. */
extern ol::Page streetClothesPage;
extern const ol::Feature streetClothesFeature;

/* Takes off the ties that the menu borrowed for the player. */
void returnTies();

/* Puts a tie on Jason that the menu borrows, by its number in lent_ties.hpp. It comes back after a load. */
void wearTie(int32_t tie);

/* What Lucia and Jason wore, to put it on again. */
extern ol::Page outfitsPage;
extern const ol::Feature outfitsFeature;

/* Whether clothes go on somebody else first: see common/double.hpp. */
bool isOnSomebodyElse();

/* Whose clothes the rows are about: theirs while they are there, or else the player's. */
ol::Clothes shownClothes();

/* Who the player is: 0 for Lucia, 1 for Jason, or -1 for anybody else. */
int32_t storyPersonNow();

/* The rows of one list of clothes at a time, in the room of ol::longList. */
namespace clothesRows {

inline constexpr int32_t labelSize = 128; /* a letter may take 3 bytes, as in Japanese */

static_assert(ol::mostClothesInSlot <= ol::longList::mostRows && ol::mostClothesInSlot * labelSize <= ol::longList::textRoom);

extern ol::ClothesPiece pieces[ol::mostClothesInSlot];

inline char *labelAt(int32_t row) {
    return &ol::longList::texts[row * labelSize];
}

} // namespace clothesRows
