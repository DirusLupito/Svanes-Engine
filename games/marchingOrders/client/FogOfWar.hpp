#pragma once

#include <svanes/entity.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <unordered_set>
#include <vector>

namespace svanes {
class TextureManager;
struct TileMap;
} // namespace svanes

namespace marching_orders {

struct ControlGrid;
struct TerritoryOwnership;
struct UnitState;
struct City;

/**
 * Holds the local team's visibility for one snapshot.
 *
 * FIELDS:
 * - visible_cells marks each control cell visible or hidden in row-major order.
 * - visible_enemies holds the IDs of enemy units centered in visible cells.
 *   Without a team, it holds every unit centered in a visible cell.
 */
struct FogOfWarView {
    std::vector<std::uint8_t> visible_cells;
    std::unordered_set<svanes::Entity> visible_enemies;
};

/**
 * Combines sight from living units, owned cities, and controlled territory.
 * Without a team, sight is combined across all teams.
 *
 * @param control The grid that defines cell positions and dimensions.
 * @param units The current unit roster, keyed by entity ID.
 * @param cities The match's cities and their owners.
 * @param territory The owner of each control cell, in row-major order.
 * @param team The local team's ID, or empty to combine the sight of every
 * team.
 *
 * @return The visible cells and the unit IDs this view reveals through fog.
 */
FogOfWarView
ComputeFogOfWarView(const ControlGrid &control,
                    const std::map<svanes::Entity, UnitState> &units,
                    const std::vector<City> &cities,
                    std::span<const TerritoryOwnership> territory,
                    std::optional<std::uint32_t> team);

/**
 * Creates a fog tile map whose tile corners line up with control cell centers.
 *
 * @param textures The manager that owns the fog atlas.
 * @param control The grid that provides the dimensions and tile size.
 *
 * @return A fully fogged tile map. Place its origin half a cell above and to
 * the left of the control origin and clip it to the terrain bounds.
 */
svanes::TileMap CreateFogTileMap(svanes::TextureManager &textures,
                                 const ControlGrid &control);

/**
 * Selects the fog atlas tile for each group of neighboring visibility samples.
 *
 * @param fog The tile map created for this control grid.
 * @param control The grid whose cell centers provide the sample positions.
 * @param visible_cells One visibility value per control cell in row-major
 * order.
 */
void UpdateFogTiles(svanes::TileMap &fog, const ControlGrid &control,
                    std::span<const std::uint8_t> visible_cells);

} // namespace marching_orders
