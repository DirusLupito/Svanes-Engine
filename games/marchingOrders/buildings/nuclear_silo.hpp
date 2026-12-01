#pragma once

#include <svanes/geometry/composite_geometry.hpp>

namespace marching_orders {

/**
 * Builds the trefoil decal used by the silo and missile icons.
 *
 * @param radius The outer radius of the filled symbol, in world units.
 * @param outline Whether to build the larger silhouette behind the fill.
 *
 * @return The trefoil centered at the marker's local origin.
 */
svanes::CompositeShape2D CreateNuclearTrefoil(float radius, bool outline);

} // namespace marching_orders
