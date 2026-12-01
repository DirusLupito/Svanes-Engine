#include "FogOfWar.hpp"
#include "../city.hpp"
#include "../scenario.hpp"

#include <svanes/render/texture_manager.hpp>
#include <svanes/tilemaps/tilemap.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace marching_orders {

// Fog opacity at a sample that lies outside friendly sight.
constexpr std::uint8_t kFogOpacity = 144;

// Number of alpha samples along each edge of a fog atlas tile.
constexpr std::int32_t kFogTilePixels = 16;

// Number of possible fog tile patterns.
constexpr std::uint32_t kFogPatternCount = 16;

// Alternate pattern tiles with gaps for the edge texels used by filtering.
constexpr std::uint32_t kFogAtlasColumns = 2 * kFogPatternCount - 1;

/**
 * Returns the fog atlas tile ID for the given hidden corners.
 *
 * @param hidden_corners The top-left, top-right, bottom-left, and bottom-right
 * hidden bits, from least to most significant.
 *
 * @return Zero for a clear tile or the one-based ID of the fog pattern.
 */
static svanes::TileId FogTileId(std::uint32_t hidden_corners) {
    if (hidden_corners == 0) {
        return 0;
    }
    return static_cast<svanes::TileId>(2 * hidden_corners + 1);
}

/**
 * Builds opacity gradients between the four samples that bound each tile.
 *
 * @return The RGBA atlas in fog pattern order, with a filtering gutter on
 * each side that borders another pattern.
 */
static svanes::ImageData MakeFogAtlas() {
    svanes::ImageData atlas{
        .width = static_cast<std::int32_t>(kFogAtlasColumns) * kFogTilePixels,
        .height = kFogTilePixels};
    atlas.rgba_pixels.resize(static_cast<std::size_t>(atlas.width) *
                             atlas.height * 4);

    for (std::uint32_t pattern = 0; pattern < kFogPatternCount; ++pattern) {
        const auto corner_alpha = [pattern](std::uint32_t bit) {
            return (pattern & (1U << bit)) != 0
                       ? static_cast<float>(kFogOpacity)
                       : 0.0F;
        };
        const auto start_x =
            static_cast<std::int32_t>(2 * pattern) * kFogTilePixels;
        const auto first_x = std::max(0, start_x - 1);
        const auto end_x = std::min(atlas.width, start_x + kFogTilePixels + 1);
        for (std::int32_t y = 0; y < atlas.height; ++y) {
            const float v = static_cast<float>(y) / (kFogTilePixels - 1);
            for (auto x = first_x; x < end_x; ++x) {
                // Extend each edge into the gutter so linear filtering does
                // not sample an unrelated pattern at the tile boundary.
                const auto local_x =
                    std::clamp(x - start_x, 0, kFogTilePixels - 1);
                const float u =
                    static_cast<float>(local_x) / (kFogTilePixels - 1);
                const float top =
                    std::lerp(corner_alpha(0), corner_alpha(1), u);
                const float bottom =
                    std::lerp(corner_alpha(2), corner_alpha(3), u);
                const auto pixel =
                    static_cast<std::size_t>(y) * atlas.width + x;
                atlas.rgba_pixels[pixel * 4 + 3] = static_cast<std::uint8_t>(
                    std::lround(std::lerp(top, bottom, v)));
            }
        }
    }
    return atlas;
}

/**
 * Marks cells whose centers fall within an observer's sight radius.
 *
 * @param control The grid that defines cell positions and dimensions.
 * @param center The observer's position in world coordinates.
 * @param sight_radius The distance the observer can see, in world units.
 * @param visible_cells The row-major visibility values to update.
 */
static void StampSight(const ControlGrid &control, svanes::Vector2D center,
                       float sight_radius,
                       std::span<std::uint8_t> visible_cells) {
    if (sight_radius <= 0.0F) {
        return;
    }
    // Express the circle in grid units relative to the first cell center.
    const double cell_size = control.cell_size;
    const double x =
        (static_cast<double>(center.x) - control.origin.x) / cell_size - 0.5;
    const double y =
        (static_cast<double>(center.y) - control.origin.y) / cell_size - 0.5;
    const double radius = sight_radius / cell_size;
    const auto clamp_index = [](double index, std::uint32_t limit) {
        return static_cast<std::uint32_t>(
            std::clamp(index, 0.0, static_cast<double>(limit)));
    };

    const auto first_row = clamp_index(std::ceil(y - radius), control.rows);
    const auto end_row = clamp_index(std::floor(y + radius) + 1, control.rows);
    for (auto row = first_row; row < end_row; ++row) {
        const double dy = row - y;
        // A circle intersects each covered row in a single horizontal span.
        const double half_span =
            std::sqrt(std::max(0.0, radius * radius - dy * dy));
        const auto first_column =
            clamp_index(std::ceil(x - half_span), control.columns);
        const auto end_column =
            clamp_index(std::floor(x + half_span) + 1, control.columns);
        const auto start =
            static_cast<std::size_t>(row) * control.columns + first_column;
        std::ranges::fill(
            visible_cells.subspan(start, end_column - first_column), 1);
    }
}

/**
 * Reveals each owned cell and its immediate neighbors, including diagonals.
 *
 * @param control The grid containing the territory cells.
 * @param territory The ownership of each control cell in row-major order.
 * @param team The viewing team, or empty to use every team's territory.
 * @param visible_cells The row-major visibility values to update.
 */
static void StampTerritorySight(const ControlGrid &control,
                                std::span<const TerritoryOwnership> territory,
                                std::optional<std::uint32_t> team,
                                std::span<std::uint8_t> visible_cells) {
    for (std::uint32_t row = 0; row < control.rows; ++row) {
        const auto top = std::max(row, 1U) - 1;
        const auto bottom = std::min(row + 2, control.rows);
        for (std::uint32_t column = 0; column < control.columns; ++column) {
            const auto index =
                static_cast<std::size_t>(row) * control.columns + column;
            const auto owner = territory[index].team;
            if (!owner || (team && owner != team)) {
                continue;
            }

            const auto left = std::max(column, 1U) - 1;
            const auto right = std::min(column + 2, control.columns);
            for (auto neighbor_row = top; neighbor_row < bottom;
                 ++neighbor_row) {
                const auto start =
                    static_cast<std::size_t>(neighbor_row) * control.columns +
                    left;
                std::ranges::fill(visible_cells.subspan(start, right - left),
                                  1);
            }
        }
    }
}

/**
 * Tests visibility of the cell that contains a unit's center.
 *
 * @param control The grid that defines the map extents and cell boundaries.
 * @param visible_cells The team's row-major visibility values.
 * @param unit The unit whose center is tested.
 *
 * @return True if the center lies in a visible cell of the grid.
 */
static bool IsUnitVisible(const ControlGrid &control,
                          std::span<const std::uint8_t> visible_cells,
                          const UnitState &unit) {
    const double x =
        (static_cast<double>(unit.transform.x) - control.origin.x) /
        control.cell_size;
    const double y =
        (static_cast<double>(unit.transform.y) - control.origin.y) /
        control.cell_size;
    if (x < 0 || y < 0 || x >= control.columns || y >= control.rows) {
        return false;
    }

    const auto index = static_cast<std::size_t>(y) * control.columns +
                       static_cast<std::size_t>(x);
    return visible_cells[index] != 0;
}

FogOfWarView
ComputeFogOfWarView(const ControlGrid &control,
                    const std::map<svanes::Entity, UnitState> &units,
                    const std::vector<City> &cities,
                    std::span<const TerritoryOwnership> territory,
                    std::optional<std::uint32_t> team) {
    FogOfWarView view;
    view.visible_cells.resize(static_cast<std::size_t>(control.columns) *
                              control.rows);

    // Figure out which cells are visible to us. Cargo sees nothing until it
    // lands.
    for (const auto &[id, unit] : units) {
        if ((!team || unit.team == *team) && unit.current_health > 0.0F &&
            !unit.carrier) {
            StampSight(control, {unit.transform.x, unit.transform.y},
                       RulesFor(unit.type).sight_radius, view.visible_cells);
        }
    }
    for (const auto &city : cities) {
        if (city.owner && (!team || city.owner == team)) {
            StampSight(control, city.position, kCitySightRadius,
                       view.visible_cells);
        }
    }
    StampTerritorySight(control, territory, team, view.visible_cells);

    // Given the visible cells, find which enemy units are visible to us.
    for (const auto &[id, unit] : units) {
        if ((!team || unit.team != *team) &&
            IsUnitVisible(control, view.visible_cells, unit)) {
            view.visible_enemies.insert(id);
        }
    }

    return view;
}

svanes::TileMap CreateFogTileMap(svanes::TextureManager &textures,
                                 const ControlGrid &control) {
    svanes::TileMap fog{.atlas = textures.CreateTexture(MakeFogAtlas()),
                        .columns = control.columns + 1,
                        .rows = control.rows + 1,
                        .tile_width = control.cell_size,
                        .tile_height = control.cell_size,
                        .atlas_tile_width = kFogTilePixels,
                        .atlas_tile_height = kFogTilePixels,
                        .atlas_columns = kFogAtlasColumns,
                        .atlas_rows = 1};

    fog.cells.resize(static_cast<std::size_t>(fog.columns) * fog.rows,
                     {.tile_id = FogTileId(kFogPatternCount - 1)});
    return fog;
}

void UpdateFogTiles(svanes::TileMap &fog, const ControlGrid &control,
                    std::span<const std::uint8_t> visible_cells) {
    const auto hidden = [&](std::uint32_t x, std::uint32_t y) -> std::uint32_t {
        const auto index = static_cast<std::size_t>(y) * control.columns + x;
        return visible_cells[index] == 0;
    };
    for (std::uint32_t row = 0; row < fog.rows; ++row) {
        // Repeat the nearest sample at the map boundary so the fade ends at
        // the edge of the available data.
        const auto top = std::max(row, 1U) - 1;
        const auto bottom = std::min(row, control.rows - 1);
        for (std::uint32_t column = 0; column < fog.columns; ++column) {
            const auto left = std::max(column, 1U) - 1;
            const auto right = std::min(column, control.columns - 1);
            const auto pattern = hidden(left, top) | (hidden(right, top) << 1) |
                                 (hidden(left, bottom) << 2) |
                                 (hidden(right, bottom) << 3);
            const auto index =
                static_cast<std::size_t>(row) * fog.columns + column;
            fog.cells[index].tile_id = FogTileId(pattern);
        }
    }
}

} // namespace marching_orders
