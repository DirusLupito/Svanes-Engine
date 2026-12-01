#include "terrain.hpp"

#include <svanes/asset_path.hpp>
#include <svanes/utility/file_io.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string_view>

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
                          bool can_cross_water,
                          const TerrainCellEntry &can_enter) const {
    const auto start = CellAt(from);
    const auto end = CellAt(to);
    if (!start || !end) {
        return false;
    }

    if (can_cross_water && !can_enter) {
        return true;
    }

    auto [column, row] = *start;
    if (!can_cross_water &&
        (IsWaterAt(column, row) || IsWaterAt(end->first, end->second))) {
        return false;
    }

    const auto allows_step = [&](TerrainCell from_cell, TerrainCell to_cell) {
        return (can_cross_water || !IsWaterAt(to_cell.first, to_cell.second)) &&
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
    if (x < 0 || x >= Width() || y < 0 || y >= Height()) {
        throw std::out_of_range(
            "Terrain cell coordinates are outside the grid.");
    }
    return elevations[static_cast<std::size_t>(y) * Width() + x];
}

bool Terrain::IsWaterAt(std::int32_t x, std::int32_t y) const {
    if (x < 0 || x >= Width() || y < 0 || y >= Height()) {
        throw std::out_of_range(
            "Terrain cell coordinates are outside the grid.");
    }
    return water_mask[static_cast<std::size_t>(y) * Width() + x] ==
           std::byte{1};
}

} // namespace marching_orders
