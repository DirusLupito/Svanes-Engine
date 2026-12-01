#pragma once

#include <svanes/geometry/composite_geometry.hpp>

namespace marching_orders {

/**
 * Builds one layer of the factory marker in world units.
 *
 * @param outline Whether to build the larger silhouette behind the fill.
 * @return The layer centered at the marker's local origin.
 */
svanes::CompositeShape2D CreateFactoryShape(bool outline);

} // namespace marching_orders
