#pragma once

#include "../unit.hpp"

namespace svanes {
struct Color;
}

namespace marching_orders {

struct UnitVisual;

// Unit rules for mechanized infantry.
inline constexpr UnitRules MechanizedInfantryRules{.base_speed = 20.0F,
                                                   .uphill_penalty = 0.03F,
                                                   .control_strength = 1.5F,
                                                   .max_health = 110.0F,
                                                   .attack_damage = 0.6875F,
                                                   .cost = 100};

/**
 * Creates the mechanized infantry symbol for the client's map.
 *
 * @param color The team's color inside the frame.
 *
 * @return The mechanized infantry visual in local coordinates.
 */
UnitVisual CreateMechanizedInfantryVisual(svanes::Color color);

} // namespace marching_orders
