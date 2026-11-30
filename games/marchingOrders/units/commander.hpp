#pragma once

#include "infantry.hpp"

namespace marching_orders {

inline constexpr UnitRules CommanderRules = InfantryRules;

float CommanderMoraleBonus(const svanes::Registry &world, const Unit &unit);

}
