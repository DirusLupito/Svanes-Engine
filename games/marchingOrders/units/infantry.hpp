#pragma once

#include "../unit.hpp"

namespace svanes {
struct Color;
}

namespace marching_orders {

struct UnitVisual;

// Movement and territorial control rules for infantry.
inline constexpr UnitRules InfantryRules{.base_speed = 80.0F,
                                         .uphill_penalty = 0.005F,
                                         .can_cross_water = false,
                                         .control_strength = 1.0F,
                                         .control_radius = 80.0F};

/**
 * Creates the infantry symbol for the client's map.
 *
 * @param color The team's color inside the frame.
 *
 * @return The infantry visual in local coordinates.
 */
UnitVisual CreateInfantryVisual(svanes::Color color);

} // namespace marching_orders
