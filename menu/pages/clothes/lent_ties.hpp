#pragma once

#include "ol/ol.hpp"

/* Ties for men, which no shop has. The game only knows one while an outfit of somebody else that it belongs to is loaded, so
 * that outfit is borrowed for as long as the tie is worn. From OpenLeonidaMenu (MIT). */
namespace ties {

inline constexpr int32_t count = 13;

/* From 0. */
const char *nameOf(int32_t tie);
uint32_t idOf(int32_t tie);

/* Which one it is, or -1. */
int32_t find(uint32_t id);

/* Puts one on the player as soon as the game has it, or takes it off with -1. */
void wear(int32_t tie);

/* The same for somebody else. Returns false when the game refuses to take it off. */
bool wear(int32_t tie, const ol::Person &person);

/* Whether one is still on its way. */
bool isWaiting();

/* Whether one is on its way or borrowed. */
bool isBusy();

/* Takes off what is borrowed, also from somebody who is not played now. */
void takeBack();

/* In each frame of play. */
void update();

/* Before the first frame: the game has unloaded everything by itself. */
void forget();

inline constexpr auto needs = ol::listOf<ol::Clothes::needs, ol::outfitNeeds>;

} // namespace ties
