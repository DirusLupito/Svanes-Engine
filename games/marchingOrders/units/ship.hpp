#pragma once

#include "../unit.hpp"

namespace svanes {
struct Color;
}

namespace marching_orders {

struct UnitVisual;

// Unit rules for a transport ship. Sea floor elevation does not slow it.
inline constexpr UnitRules ShipRules{.base_speed = 24.0F,
                                     .uphill_penalty = 0.0F,
                                     .terrain = TerrainKind::Water,
                                     .control_strength = 0.0F,
                                     .sight_radius = 30.0F,
                                     .production_time =
                                         30 * svanes::TicsPerSecond,
                                     .cost = 50};

/**
 * Creates the ship symbol for the client's map.
 *
 * @param color The team's color inside the frame.
 *
 * @return The ship visual in local coordinates.
 */
UnitVisual CreateShipVisual(svanes::Color color);

} // namespace marching_orders
