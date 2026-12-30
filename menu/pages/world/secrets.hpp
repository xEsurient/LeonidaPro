#pragma once

#include "ol/ol.hpp"

/* Locked doors, the codes of safes, and the part of the map that is not discovered yet. */
extern const ol::Feature secretsFeature;

/* Its rows are on the page of the world. */
namespace secrets {

extern bool masterKey;
void learnSafeCodes(); /* both ask for a second press */
void revealMap();

inline constexpr auto masterKeyNeeds =
    ol::listOf<ol::nearbyNeeds, menu::natives::doorLocked, menu::natives::doorSetLocked, menu::addresses::objectMapName,
               menu::addresses::doorNumber, menu::addresses::doorFind, menu::values::doorWish>;
inline constexpr auto safeCodeNeeds =
    ol::listOf<menu::natives::safeCodeKnown, menu::natives::safeCodeLearn, menu::addresses::safeCodes,
               menu::addresses::scriptTexts>;

} // namespace secrets
