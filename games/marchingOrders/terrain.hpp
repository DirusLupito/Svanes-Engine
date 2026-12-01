#pragma once

#include <svanes/vector2d.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace marching_orders {

// Zero-based column and row of a cell in the terrain grid.
using TerrainCell = std::pair<std::int32_t, std::int32_t>;

// Decides whether a step may enter the second terrain cell from the first.
using TerrainCellEntry = std::function<bool(TerrainCell, TerrainCell)>;

// Number of land masses bordering the map's main sea.
inline constexpr std::size_t kCoastCount = 2;

/**
 * Identifies the kind of terrain cell a mover can occupy.
 *
 * MEMBERS:
 * - Land allows only land cells.
 * - Water allows only water cells.
 */
enum class TerrainKind : std::uint8_t { Land, Water };

/**
 * Represents the terrain and general environment of a scenario.
 */
class Terrain {
public:
    /**
     * Loads the terrain on first use and shares it for the life of the process.
     *
     * @return The shared terrain for the map.
     *
     * @throws std::runtime_error if the terrain data is unavailable or
     * invalid, or the map lacks a sea and its coasts.
     * @throws std::length_error if the terrain data is too large to load.
     */
    static const Terrain &Get();

    /**
     * Reports the horizontal extent of the grid.
     *
     * @return The number of columns.
     */
    std::int32_t Width() const;

    /**
     * Reports the vertical extent of the grid.
     *
     * @return The number of rows.
     */
    std::int32_t Height() const;

    /**
     * Finds the terrain cell containing a world position.
     *
     * @param position The position in world coordinates.
     *
     * @return The cell, or an empty optional for a position outside the map
     * or with nonfinite coordinates.
     */
    std::optional<TerrainCell> CellAt(svanes::Vector2D position) const;

    /**
     * Checks whether movement can follow the segment through the terrain.
     * At a cell corner both neighboring cells must allow passage.
     *
     * @param from The start position in world coordinates.
     * @param to The end position in world coordinates.
     * @param kind The kind of cell the moving unit can occupy.
     * @param can_enter An optional restriction on each cell transition.
     *
     * @return True if both endpoints and the intervening cells allow passage.
     */
    bool CanTraverse(svanes::Vector2D from, svanes::Vector2D to,
                     TerrainKind kind,
                     const TerrainCellEntry &can_enter = {}) const;

    /**
     * Reads the elevation of a terrain cell.
     *
     * @param x Zero-based column in the grid.
     * @param y Zero-based row in the grid.
     *
     * @return Signed elevation in meters relative to sea level.
     *
     * @throws std::out_of_range if either coordinate is outside the grid.
     */
    std::int16_t ElevationAt(std::int32_t x, std::int32_t y) const;

    /**
     * Reports whether a terrain cell is water.
     *
     * @param x Zero-based column in the grid.
     * @param y Zero-based row in the grid.
     *
     * @return True if the cell is water, false if it is land.
     *
     * @throws std::out_of_range if either coordinate is outside the grid.
     */
    bool IsWaterAt(std::int32_t x, std::int32_t y) const;

    /**
     * Reports whether a terrain cell belongs to the main sea, the largest
     * body of water connected through cell edges.
     *
     * @param x Zero-based column in the grid.
     * @param y Zero-based row in the grid.
     *
     * @return True if the cell is part of the main sea.
     *
     * @throws std::out_of_range if either coordinate is outside the grid.
     */
    bool IsSeaAt(std::int32_t x, std::int32_t y) const;

    /**
     * Identifies the coast that a land cell belongs to. The coasts are the
     * two largest land masses connected through cell edges.
     *
     * @param x Zero-based column in the grid.
     * @param y Zero-based row in the grid.
     *
     * @return The coast's index below kCoastCount, or empty for water and
     * smaller islands.
     *
     * @throws std::out_of_range if either coordinate is outside the grid.
     */
    std::optional<std::size_t> CoastAt(std::int32_t x, std::int32_t y) const;

    /**
     * Reports whether a path of the same kind of cell, stepping across cell
     * edges, joins two terrain cells.
     *
     * @param from The first cell.
     * @param to The second cell.
     *
     * @return True if both cells belong to the same connected region.
     *
     * @throws std::out_of_range if either cell is outside the grid.
     */
    bool AreConnected(TerrainCell from, TerrainCell to) const;

private:
    /**
     * Loads the map's elevations and water mask, then finds its main sea and
     * coasts.
     *
     * @throws std::runtime_error if the map has no water or fewer land masses
     * than kCoastCount.
     */
    Terrain();

    /**
     * Deleted copy constructor to keep readers from duplicating the shared
     * elevation grid.
     *
     * This prevents something like:
     * Terrain copy = Terrain::Get();
     */
    Terrain(const Terrain &) = delete;

    /**
     * Deleted copy assignment operator to prevent replacing a terrain's
     * elevation grid with a copy.
     *
     * This prevents something like:
     * void CopyTerrain(Terrain &target, const Terrain &source) {
     *     target = source;
     * }
     */
    Terrain &operator=(const Terrain &) = delete;

    // Elevations in meters, stored row by row. Cell (0, 0) is at the top
    // left. Columns increase to the right and rows increase downward.
    std::vector<std::int16_t> elevations;

    // One byte per terrain cell in row-major order. One marks water.
    std::vector<std::byte> water_mask;

    // Connected region of each terrain cell in row-major order. Cells share a
    // region when an edge path of the same kind of cell joins them.
    std::vector<std::uint32_t> regions;

    // Region of the largest body of water.
    std::uint32_t sea_region = 0;

    // Regions of the largest land masses, in descending order of size.
    std::array<std::uint32_t, kCoastCount> coast_regions{};
};

} // namespace marching_orders
