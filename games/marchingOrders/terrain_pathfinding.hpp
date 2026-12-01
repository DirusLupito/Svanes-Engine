#pragma once

#include "terrain.hpp"

#include <optional>
#include <vector>

namespace marching_orders {

/**
 * Describes where a land unit crosses the main sea aboard a ship.
 *
 * FIELDS:
 * - pickup is the land point where the unit waits for its ship.
 * - embark is the sea point where the ship meets the unit.
 * - disembark is the sea point where the ship lets the unit off.
 * - dropoff is the land point where the unit reappears.
 */
struct TransportRoute {
    svanes::Vector2D pickup;
    svanes::Vector2D embark;
    svanes::Vector2D disembark;
    svanes::Vector2D dropoff;
};

/**
 * Finds the fastest route to a land destination that crosses the main sea
 * once. A* searches land and sea cells together, costing each step by the
 * time it takes on land at the unit's speed or at sea at the ship's speed.
 * Time spent waiting for a ship is not counted.
 *
 * @param terrain The map containing the route.
 * @param from The start position in world coordinates. A start in the main
 * sea makes the route begin aboard, with pickup and embark both at the start.
 * @param to The land destination in world coordinates.
 * @param land_speed The unit's travel speed on land, in world units per
 * second.
 * @param sea_speed The ship's travel speed, in world units per second.
 * @param can_enter An optional restriction on land steps before the unit
 * boards.
 *
 * @return The boarding and landing points, or empty if the destination is
 * water or no route crosses the main sea to it.
 */
std::optional<TransportRoute>
FindTransportRoute(const Terrain &terrain, svanes::Vector2D from,
                   svanes::Vector2D to, float land_speed, float sea_speed,
                   const TerrainCellEntry &can_enter = {});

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
