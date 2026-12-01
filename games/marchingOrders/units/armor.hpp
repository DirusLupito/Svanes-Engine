#pragma once

#include "../unit.hpp"

namespace svanes {
struct Color;
}

namespace marching_orders {

struct UnitVisual;

// Unit rules for armor.
inline constexpr UnitRules ArmorRules{.base_speed = 24.0F,
                                      .uphill_penalty = 0.04F,
                                      .control_strength = 2.0F,
                                      .max_health = 150.0F,
                                      .attack_damage = 1.875F,
                                      .production_time =
                                          30 * svanes::TicsPerSecond,
                                      .cost = 150};

/**
 * Creates the armor symbol for the client's map.
 *
 * @param color The team's color inside the frame.
 *
 * @return The armor visual in local coordinates.
 */
UnitVisual CreateArmorVisual(svanes::Color color);

} // namespace marching_orders
