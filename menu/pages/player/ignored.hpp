#pragma once

#include "ol/ol.hpp"

/* Nobody minds the player, and nothing they do is a crime. */
extern bool worldIgnores;
extern bool policeIgnores;
extern bool noCrimes;

/* How good the police are, 0 for what the game chooses. */
extern int32_t policeChoice;
inline constexpr const char *policeNames[] = {"Normal", "Very easy", "Easy", "Medium", "Hard", "Very hard", nullptr};
inline constexpr auto policeSkillNeeds = ol::listOf<menu::natives::policeDifficulty>;

/* At a loading screen: the person it was for is gone. */
void forgetPoliceSkill();

inline constexpr auto policeIgnoresNeeds = ol::listOf<menu::natives::policeIgnore, menu::natives::crimesIgnore>;
inline constexpr auto worldIgnoresNeeds =
    ol::listOf<policeIgnoresNeeds, ol::Player::wantedNeeds, menu::natives::peopleIgnore, menu::natives::pedIgnoreEvents,
               menu::natives::alarmsClear, menu::natives::alarmsOff, menu::natives::angerOff, ol::nearbyNeeds>;

/* In every frame, also while all of it is off. */
void updateIgnored(const ol::Player &player);
