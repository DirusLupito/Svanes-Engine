#pragma once

#include "../unit.hpp"

namespace svanes {
struct Color;
}

namespace marching_orders {

struct UnitVisual;

// Unit rules for reconnaissance.
inline constexpr UnitRules ReconRules{.base_speed = 12.0F,
                                      .uphill_penalty = 0.001F,
                                      .control_strength = 0.5F,
                                      .sight_radius =
                                          2.0F * UnitRules{}.sight_radius,
                                      .max_health = 70.0F,
                                      .attack_damage = 0.375F,
                                      .cost = 15};

/**
 * Creates the reconnaissance symbol for the client's map.
 *
 * @param color The team's color inside the frame.
 *
 * @return The reconnaissance visual in local coordinates.
 */
UnitVisual CreateReconVisual(svanes::Color color);

} // namespace marching_orders
