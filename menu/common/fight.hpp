#pragma once

#include "ol/ol.hpp"

/* Making other people fight. */

/* Who somebody belongs to decides whom they like. */
enum class PersonGroup : uint32_t {
    None = 0,
    Player = 0x6f0783f5,
    Police = 0xa49e591c,
    PoliceOfPlayer = 0x7d0b139e, /* rel_player_cop */
    Military = 0xad7b8c13,
    HatesPlayer = 0x4bad542c,
    Zombies = 0x00f2bfe2,
};

/* What a group thinks of the player. */
enum class Opinion : uint8_t { None = 0, Respect = 1, Like = 2, Dislike = 4, Hate = 5 };

PersonGroup groupOf(const ol::Person &person);
void setGroup(const ol::Person &person, PersonGroup group);

/* Whether they were made to attack the player. */
bool isEnemy(const ol::Person &person);

/* None when it is not known. The gangs dislike the player at first, and only who is made to attack them hates them. */
Opinion opinionOf(PersonGroup group);

/* Whether they are on the side of the player: bodyguards, the hired driver and whoever likes the player, but never the
 * police. Everything in the menu that aims or attacks asks this. */
bool isFriend(const ol::Person &person);

/* Lets them fight anybody instead of running away. */
void makeBrave(const ol::Person &person);

/* Kills a person or blows up a vehicle. */
void killEntity(const ol::Entity &entity);

inline constexpr auto fightNeeds =
    ol::listOf<menu::natives::pedGroup, ol::natives::pedSetGroup, menu::natives::pedCombatFlag,
               menu::natives::pedCombatAbility, menu::natives::pedCombatMovement, menu::natives::pedIgnoreEvents, ol::natives::pedAttack,
               ol::natives::pedStopTasks>;
inline constexpr auto friendNeeds = ol::listOf<menu::natives::pedGroup, menu::addresses::personGroups>;
