#pragma once

#include "city.hpp"

#include <svanes/vector2d.hpp>

#include <cstdint>
#include <span>
#include <vector>

namespace marching_orders {

class Terrain;
struct ControlGrid;
struct TerritoryOwnership;

/**
 * Tracks which control cells have a land connection to a friendly city.
 */
class SupplySystem {
public:
    /**
     * Prepares a supply grid with no connected cells.
     *
     * @param terrain The terrain used to check land connections.
     * @param control The control grid geometry. Both objects must outlive the
     * supply system, and the grid geometry is fixed for that lifetime.
     */
    SupplySystem(const Terrain &terrain, const ControlGrid &control);

    /**
     * Rebuilds supply from owned cities through uncontested cells linked by
     * land and held by the same team.
     *
     * @param owners The current ownership of each cell in control grid order.
     * @param cities The cities and their current owners.
     */
    void Rebuild(const std::vector<TerritoryOwnership> &owners,
                 std::span<const City> cities);

    /**
     * Checks whether a team's unit can draw supply at a world position.
     *
     * @param owners The current ownership of each cell in control grid order.
     * @param team The team whose supply network to query.
     * @param position The position to check in world coordinates.
     * @return True for land in the team's uncontested territory that was
     * connected to a friendly city by the last rebuild.
     */
    bool IsSupplied(const std::vector<TerritoryOwnership> &owners,
                    std::uint32_t team, svanes::Vector2D position) const;

private:
    // Terrain used to check each connection for water.
    const Terrain &terrain;

    // Geometry used to locate supply cells in the world.
    const ControlGrid &control;

    // Land connections to friendly cities in row-major control grid order.
    std::vector<std::uint8_t> supplied;
};

} // namespace marching_orders
