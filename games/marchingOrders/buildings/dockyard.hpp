#pragma once

#include <svanes/geometry/composite_geometry.hpp>

namespace marching_orders {

/**
 * Builds one layer of the ship's wheel used by the dockyard and ship icons.
 * The fill is eight separated slices, so the outline drawn behind it shows
 * as the rim and the lines between slices.
 *
 * @param radius The outer radius of the wheel, in world units.
 * @param outline Whether to build the solid disc behind the fill.
 *
 * @return The layer centered at the marker's local origin.
 */
svanes::CompositeShape2D CreateShipWheel(float radius, bool outline);

} // namespace marching_orders
