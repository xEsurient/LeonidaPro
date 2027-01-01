#pragma once

#include "common/common.hpp"

/* What somebody is doing at the moment, as the game keeps it. */

/* They hold their phone, on foot or in a vehicle. */
bool isUsingPhone(const ol::Person &person);

inline constexpr auto taskNeeds = ol::listOf<menu::addresses::personTasks, menu::addresses::taskFind>;
