#pragma once

#include "terrain.hpp"

#include <vector>

namespace marching_orders {

/**
 * Finds a route between two positions. A clear segment goes directly
 * to the destination. Otherwise, A* searches the terrain grid for a detour.
 *
 * @param terrain The map whose cells of the other kind block the route.
 * @param from The start position in world coordinates.
 * @param to The destination in world coordinates.
 * @param kind The kind of cell the moving unit can occupy.
 * @param can_enter An optional restriction on each cell transition.
 *
 * @return Waypoints in reverse travel order, including the exact destination.
 * The result is empty if no route reaches the destination.
 */
std::vector<svanes::Vector2D>
FindTerrainPath(const Terrain &terrain, svanes::Vector2D from,
                svanes::Vector2D to, TerrainKind kind,
                const TerrainCellEntry &can_enter = {});

} // namespace marching_orders
