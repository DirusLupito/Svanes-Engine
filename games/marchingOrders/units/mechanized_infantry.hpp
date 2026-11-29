#pragma once

#include "../unit.hpp"

namespace svanes {
struct Color;
}

namespace marching_orders {

struct UnitVisual;

// Movement and territorial control rules for mechanized infantry.
inline constexpr UnitRules MechanizedInfantryRules{.base_speed = 200.0F,
                                                   .uphill_penalty = 0.03F};

/**
 * Creates the mechanized infantry symbol for the client's map.
 *
 * @param color The team's color inside the frame.
 *
 * @return The mechanized infantry visual in local coordinates.
 */
UnitVisual CreateMechanizedInfantryVisual(svanes::Color color);

} // namespace marching_orders
