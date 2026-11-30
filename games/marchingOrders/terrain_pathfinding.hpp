#pragma once

#include <svanes/vector2d.hpp>

#include <vector>

namespace marching_orders {

class Terrain;

/**
 * Finds a route between two positions on land. A clear segment goes directly
 * to the destination. Otherwise, A* searches the terrain grid for a detour.
 *
 * @param terrain The map whose water cells block the route.
 * @param from The start position in world coordinates.
 * @param to The destination in world coordinates.
 *
 * @return Waypoints in reverse travel order, including the exact destination.
 * The result is empty if either endpoint is off land or no route exists.
 */
std::vector<svanes::Vector2D> FindLandPath(const Terrain &terrain,
                                           svanes::Vector2D from,
                                           svanes::Vector2D to);

} // namespace marching_orders
