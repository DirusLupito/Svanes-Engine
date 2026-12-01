#include "terrain.hpp"

#include <svanes/asset_path.hpp>
#include <svanes/utility/file_io.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace marching_orders {

// Path to the grid of terrain elevations, relative to the executable.
constexpr std::string_view kElevationGridPath =
    "assets/marchingOrders/southern_red_sea.bil";

// Path to the water mask aligned with the elevation grid, relative to the
// executable.
constexpr std::string_view kWaterMaskPath =
    "assets/marchingOrders/southern_red_sea_water.mask";

// Samples along each edge of the packaged square elevation grid.
constexpr std::int32_t kTerrainSide = 880;

/**
 * Locates a terrain cell in the row-major grid storage.
 *
 * @param x Zero-based column in the grid.
 * @param y Zero-based row in the grid.
 *
 * @return The cell's index in row-major order.
 *
 * @throws std::out_of_range if either coordinate is outside the grid.
 */
static std::size_t CellIndex(std::int32_t x, std::int32_t y) {
    if (x < 0 || x >= kTerrainSide || y < 0 || y >= kTerrainSide) {
        throw std::out_of_range(
            "Terrain cell coordinates are outside the grid.");
    }
    return static_cast<std::size_t>(y) * kTerrainSide + x;
}

Terrain::Terrain() {
    const auto bytes = svanes::ReadFile(svanes::AssetPath(kElevationGridPath));
    const auto cells = static_cast<std::size_t>(Width()) * Height();
    if (bytes.size() != sizeof(std::int16_t) * cells) {
        throw std::runtime_error(
            "Unexpected size for the terrain elevation grid.");
    }

    // The Oceania/generic mapping tools data apparently stores signed
    // 16-bit elevations, low byte first so we decode them explicitly here
    // just in case other clients/the server would disagree on endianness.

    elevations.resize(cells);
    for (std::size_t i = 0; i < cells; ++i) {
        const auto offset = sizeof(std::int16_t) * i;
        const auto low_byte = std::to_integer<std::uint8_t>(bytes[offset]);
        const auto high_byte = std::to_integer<std::uint8_t>(bytes[offset + 1]);
        const auto value = static_cast<std::uint16_t>(
            low_byte |
            (high_byte << std::numeric_limits<std::uint8_t>::digits));
        elevations[i] = std::bit_cast<std::int16_t>(value);
    }

    water_mask = svanes::ReadFile(svanes::AssetPath(kWaterMaskPath));
    if (water_mask.size() != cells) {
        throw std::runtime_error(
            "Water mask size does not match the elevation grid.");
    }
    if (std::ranges::any_of(
            water_mask, [](std::byte value) { return value > std::byte{1}; })) {
        throw std::runtime_error("Water mask cells must be 0 or 1.");
    }

    const auto unlabeled = std::numeric_limits<std::uint32_t>::max();
    regions.assign(cells, unlabeled);
    std::vector<std::size_t> region_sizes;
    std::vector<bool> region_is_water;
    std::vector<std::size_t> pending;
    for (std::size_t start = 0; start < cells; ++start) {
        if (regions[start] != unlabeled) {
            continue;
        }
        const auto region = static_cast<std::uint32_t>(region_sizes.size());
        const auto kind = water_mask[start];
        std::size_t size = 0;
        regions[start] = region;
        pending.push_back(start);
        while (!pending.empty()) {
            const auto index = pending.back();
            pending.pop_back();
            ++size;
            const auto x = static_cast<std::int32_t>(index % kTerrainSide);
            const auto y = static_cast<std::int32_t>(index / kTerrainSide);
            const auto visit = [&](std::int32_t next_x, std::int32_t next_y) {
                if (next_x < 0 || next_x >= kTerrainSide || next_y < 0 ||
                    next_y >= kTerrainSide) {
                    return;
                }
                const auto next = CellIndex(next_x, next_y);
                if (regions[next] == unlabeled && water_mask[next] == kind) {
                    regions[next] = region;
                    pending.push_back(next);
                }
            };
            visit(x + 1, y);
            visit(x - 1, y);
            visit(x, y + 1);
            visit(x, y - 1);
        }
        region_sizes.push_back(size);
        region_is_water.push_back(kind == std::byte{1});
    }

    std::optional<std::uint32_t> sea;
    std::vector<std::uint32_t> land;
    for (std::uint32_t region = 0; region < region_sizes.size(); ++region) {
        if (!region_is_water[region]) {
            land.push_back(region);
        } else if (!sea || region_sizes[region] > region_sizes[*sea]) {
            sea = region;
        }
    }
    if (!sea || land.size() < kCoastCount) {
        throw std::runtime_error(
            "The map needs a sea and a land mass for each coast.");
    }
    std::ranges::partial_sort(
        land, land.begin() + kCoastCount, std::greater<>{},
        [&](std::uint32_t region) { return region_sizes[region]; });
    sea_region = *sea;
    std::ranges::copy_n(land.begin(), kCoastCount, coast_regions.begin());
}

const Terrain &Terrain::Get() {
    static const Terrain terrain;
    return terrain;
}

std::int32_t Terrain::Width() const { return kTerrainSide; }

std::int32_t Terrain::Height() const { return kTerrainSide; }

std::optional<TerrainCell> Terrain::CellAt(svanes::Vector2D position) const {
    const double x = static_cast<double>(position.x) + Width() * 0.5;
    const double y = static_cast<double>(position.y) + Height() * 0.5;
    if (!std::isfinite(x) || !std::isfinite(y) || x < 0.0 || y < 0.0 ||
        x >= Width() || y >= Height()) {
        return std::nullopt;
    }
    return TerrainCell{static_cast<std::int32_t>(std::floor(x)),
                       static_cast<std::int32_t>(std::floor(y))};
}

bool Terrain::CanTraverse(svanes::Vector2D from, svanes::Vector2D to,
                          TerrainKind kind,
                          const TerrainCellEntry &can_enter) const {
    const auto start = CellAt(from);
    const auto end = CellAt(to);
    if (!start || !end) {
        return false;
    }

    const bool water = kind == TerrainKind::Water;
    auto [column, row] = *start;
    if (IsWaterAt(column, row) != water ||
        IsWaterAt(end->first, end->second) != water) {
        return false;
    }

    const auto allows_step = [&](TerrainCell from_cell, TerrainCell to_cell) {
        return IsWaterAt(to_cell.first, to_cell.second) == water &&
               (!can_enter || can_enter(from_cell, to_cell));
    };
    const double x = static_cast<double>(from.x) + Width() * 0.5;
    const double y = static_cast<double>(from.y) + Height() * 0.5;
    const double dx = static_cast<double>(to.x) - from.x;
    const double dy = static_cast<double>(to.y) - from.y;
    const std::int32_t step_x = dx > 0.0 ? 1 : -1;
    const std::int32_t step_y = dy > 0.0 ? 1 : -1;
    const double infinity = std::numeric_limits<double>::infinity();

    // Compare where the segment crosses each axis's next cell boundary.
    while (column != end->first || row != end->second) {
        const double next_x =
            column == end->first ? infinity : (column + (step_x > 0) - x) / dx;
        const double next_y =
            row == end->second ? infinity : (row + (step_y > 0) - y) / dy;
        const TerrainCell current{column, row};
        if (next_x == next_y &&
            (!allows_step(current, {column + step_x, row}) ||
             !allows_step(current, {column, row + step_y}))) {
            return false;
        }

        if (next_x <= next_y) {
            column += step_x;
        }

        if (next_y <= next_x) {
            row += step_y;
        }

        if (!allows_step(current, {column, row})) {
            return false;
        }
    }
    return true;
}

std::int16_t Terrain::ElevationAt(std::int32_t x, std::int32_t y) const {
    return elevations[CellIndex(x, y)];
}

bool Terrain::IsWaterAt(std::int32_t x, std::int32_t y) const {
    return water_mask[CellIndex(x, y)] == std::byte{1};
}

bool Terrain::IsSeaAt(std::int32_t x, std::int32_t y) const {
    return regions[CellIndex(x, y)] == sea_region;
}

std::optional<std::size_t> Terrain::CoastAt(std::int32_t x,
                                            std::int32_t y) const {
    const auto coast =
        std::ranges::find(coast_regions, regions[CellIndex(x, y)]);
    if (coast == coast_regions.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(coast - coast_regions.begin());
}

bool Terrain::AreConnected(TerrainCell from, TerrainCell to) const {
    return regions[CellIndex(from.first, from.second)] ==
           regions[CellIndex(to.first, to.second)];
}

} // namespace marching_orders
