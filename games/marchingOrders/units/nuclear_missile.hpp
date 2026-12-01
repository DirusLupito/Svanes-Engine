#pragma once

#include "../unit.hpp"

namespace svanes {
struct Color;
}

namespace marching_orders {

struct UnitVisual;

// Unit rules for a parked nuclear missile.
inline constexpr UnitRules NuclearMissileRules{.base_speed = 0.0F,
                                               .control_strength = 0.0F,
                                               .sight_radius = 0.0F,
                                               .attack_damage = 0.0F,
                                               .production_time =
                                                   60 * svanes::TicsPerSecond,
                                               .cost = 900};

/**
 * Builds the nuclear missile's circular trefoil marker.
 *
 * @param color The owning team's color inside the circular frame.
 *
 * @return The missile visual in local coordinates.
 */
UnitVisual CreateNuclearMissileVisual(svanes::Color color);

} // namespace marching_orders
