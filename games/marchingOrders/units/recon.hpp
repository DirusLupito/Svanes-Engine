#pragma once

#include "../unit.hpp"

namespace svanes {
struct Color;
}

namespace marching_orders {

struct UnitVisual;

// Movement and territorial control rules for reconnaissance.
inline constexpr UnitRules ReconRules{};

/**
 * Creates the reconnaissance symbol for the client's map.
 *
 * @param color The team's color inside the frame.
 *
 * @return The reconnaissance visual in local coordinates.
 */
UnitVisual CreateReconVisual(svanes::Color color);

} // namespace marching_orders
