#pragma once

#include "infantry.hpp"

namespace marching_orders {

// Gameplay rules for commanders.
inline constexpr UnitRules CommanderRules = [] {
    auto rules = InfantryRules;
    rules.production_time = 25 * svanes::TicsPerSecond;
    rules.cost = 100;
    return rules;
}();

/**
 * Checks whether a living friendly commander is close enough to boost morale.
 * A commander can benefit from its own aura. A commander aboard a ship has no
 * aura.
 *
 * @param world The registry containing units and their positions.
 * @param unit The unit whose morale is being evaluated.
 *
 * @return The bonus in morale points, or zero outside a friendly aura.
 * Overlapping auras grant one bonus.
 */
float CommanderMoraleBonus(const svanes::Registry &world, const Unit &unit);

} // namespace marching_orders
