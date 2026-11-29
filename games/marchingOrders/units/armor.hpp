#pragma once

#include "../unit.hpp"

namespace svanes {
struct Color;
}

namespace marching_orders {

struct UnitVisual;

// Movement and territorial control rules for armor.
inline constexpr UnitRules ArmorRules{};

/**
 * Creates the armor symbol for the client's map.
 *
 * @param color The team's color inside the frame.
 *
 * @return The armor visual in local coordinates.
 */
UnitVisual CreateArmorVisual(svanes::Color color);

} // namespace marching_orders
