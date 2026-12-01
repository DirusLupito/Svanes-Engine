#pragma once

#include "../unit.hpp"

namespace svanes {
struct Color;
}

namespace marching_orders {

struct UnitVisual;

// Movement and territorial control rules for field artillery.
inline constexpr UnitRules FieldArtilleryRules{
    .control_strength = 0.75F, .production_time = 20 * svanes::TicsPerSecond};

/**
 * Creates the field artillery symbol for the client's map.
 *
 * @param color The team's color inside the frame.
 *
 * @return The field artillery visual in local coordinates.
 */
UnitVisual CreateFieldArtilleryVisual(svanes::Color color);

} // namespace marching_orders
