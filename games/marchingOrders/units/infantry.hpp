#pragma once

#include "../unit.hpp"

namespace svanes {
struct Color;
struct CompositeShape2D;
} // namespace svanes

namespace marching_orders {

struct UnitVisual;

// Movement and territorial control rules for infantry.
inline constexpr UnitRules InfantryRules{.control_strength = 1.0F, .cost = 20};

/**
 * Builds the cross shared by infantry symbols.
 *
 * @return The two diagonals in the frame's local coordinates.
 */
svanes::CompositeShape2D CreateInfantryCross();

/**
 * Creates the infantry symbol for the client's map.
 *
 * @param color The team's color inside the frame.
 *
 * @return The infantry visual in local coordinates.
 */
UnitVisual CreateInfantryVisual(svanes::Color color);

} // namespace marching_orders
