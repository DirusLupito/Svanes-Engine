#pragma once

#include "../unit.hpp"

namespace svanes {
struct Color;
}

namespace marching_orders {

struct UnitVisual;

// Production cost, time, and combat rules for a missile built by a silo.
inline constexpr UnitRules NuclearMissileRules{.base_speed = 0.0F,
                                               .control_strength = 0.0F,
                                               .sight_radius = 0.0F,
                                               .attack_damage = 0.0F,
                                               .production_time =
                                                   60 * svanes::TicsPerSecond,
                                               .cost = 900};

// Missile travel speed in world units per second.
inline constexpr float kNuclearMissileSpeed = 180.0F;

// Maximum distance from impact that a blast can destroy units, in world units.
inline constexpr float kNuclearBlastRadius = 75.0F;

// Time, in simulation tics, for a blast to reach its maximum radius.
inline constexpr svanes::TicCount kNuclearBlastExpansion =
    svanes::TicsPerSecond;

// Identifier for a nuclear missile impact message used to distinguish it from
// other server messages.
inline constexpr std::uint8_t kNuclearImpactMessage = 2;

/**
 * Builds the nuclear missile's circular trefoil marker.
 *
 * @param color The owning team's color inside the circular frame.
 *
 * @return The missile visual in local coordinates.
 */
UnitVisual CreateNuclearMissileVisual(svanes::Color color);

} // namespace marching_orders
