#include "city.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <optional>
#include <queue>
#include <random>
#include <stdexcept>
#include <utility>

namespace marching_orders {

constexpr float kStartRingRadius = 250.0F;

constexpr std::int32_t kMinimumShoreDistance = 25;

/**
 * Measures how far each terrain cell is from the nearest water cell.
 *
 * @param terrain The map to measure.
 *
 * @return Row-major distances in cells, counted in steps along rows and
 * columns. Water cells are zero.
 */
static std::vector<std::int32_t> MeasureShoreDistances(const Terrain &terrain) {
    const auto width = terrain.Width();
    const auto height = terrain.Height();
    std::vector<std::int32_t> distances(
        static_cast<std::size_t>(width) * height, -1);
    std::queue<TerrainCell> pending;
    for (std::int32_t y = 0; y < height; ++y) {
        for (std::int32_t x = 0; x < width; ++x) {
            if (terrain.IsWaterAt(x, y)) {
                distances[static_cast<std::size_t>(y) * width + x] = 0;
                pending.push({x, y});
            }
        }
    }
    while (!pending.empty()) {
        const auto [x, y] = pending.front();
        pending.pop();
        const auto next_distance =
            distances[static_cast<std::size_t>(y) * width + x] + 1;
        for (const auto [dx, dy] : {std::pair{1, 0}, std::pair{-1, 0},
                                    std::pair{0, 1}, std::pair{0, -1}}) {
            const auto next_x = x + dx;
            const auto next_y = y + dy;
            if (next_x < 0 || next_x >= width || next_y < 0 ||
                next_y >= height) {
                continue;
            }
            auto &distance =
                distances[static_cast<std::size_t>(next_y) * width + next_x];
            if (distance < 0) {
                distance = next_distance;
                pending.push({next_x, next_y});
            }
        }
    }
    return distances;
}

/**
 * Moves a ring position inland when it is too close to water.
 *
 * @param terrain The map on which the city is placed.
 * @param distances The shore distance of each terrain cell.
 * @param target The ring position in world coordinates.
 *
 * @return The target if it is far enough from water, otherwise the center of
 * the nearest cell that is.
 *
 * @throws std::runtime_error if no cell is far enough from water.
 */
static svanes::Vector2D MoveInland(const Terrain &terrain,
                                   std::span<const std::int32_t> distances,
                                   svanes::Vector2D target) {
    const auto width = terrain.Width();
    const auto cell = terrain.CellAt(target);
    if (cell && distances[static_cast<std::size_t>(cell->second) * width +
                          cell->first] >= kMinimumShoreDistance) {
        return target;
    }
    const svanes::Vector2D origin{-0.5F * width, -0.5F * terrain.Height()};
    std::optional<svanes::Vector2D> nearest;
    float nearest_distance = std::numeric_limits<float>::infinity();
    for (std::int32_t y = 0; y < terrain.Height(); ++y) {
        for (std::int32_t x = 0; x < width; ++x) {
            if (distances[static_cast<std::size_t>(y) * width + x] <
                kMinimumShoreDistance) {
                continue;
            }
            const svanes::Vector2D center =
                origin + svanes::Vector2D{x + 0.5F, y + 0.5F};
            const float distance =
                std::hypot(center.x - target.x, center.y - target.y);
            if (distance < nearest_distance) {
                nearest_distance = distance;
                nearest = center;
            }
        }
    }
    if (!nearest) {
        throw std::runtime_error("No land is far enough from water for a "
                                 "starting city.");
    }
    return *nearest;
}

std::vector<Building> StartingBuildings() {
    return {MakeCityBuilding(BuildingType::Barracks),
            MakeCityBuilding(BuildingType::Factory)};
}

void City::Capture(std::optional<std::uint32_t> team) {
    if (team && team != owner) {
        owner = team;

        // Cancel any production in progress when a city changes hands.
        for (auto &building : buildings) {
            building.production_queue.clear();
            building.production_remaining = 0;
            building.missile_target.reset();
        }
    }
}

std::vector<City> CreateStartingCities(const Terrain &terrain,
                                       std::uint32_t count) {
    if (count == 0) {
        throw std::invalid_argument("A match needs at least one city.");
    }
    const auto distances = MeasureShoreDistances(terrain);
    std::random_device seed;
    std::mt19937 generator(seed());
    const float rotation = std::uniform_real_distribution<float>(
        0.0F, 2.0F * std::numbers::pi_v<float>)(generator);
    std::vector<City> cities;
    cities.reserve(count);
    for (std::uint32_t index = 0; index < count; ++index) {
        const float angle = rotation + 2.0F * std::numbers::pi_v<float> *
                                           static_cast<float>(index) /
                                           static_cast<float>(count);
        const svanes::Vector2D target{kStartRingRadius * std::cos(angle),
                                      kStartRingRadius * std::sin(angle)};
        const auto position = MoveInland(terrain, distances, target);
        auto buildings = StartingBuildings();
        for (const auto &building : buildings) {
            const auto building_cell =
                terrain.CellAt(building.WorldPosition(position));
            if (!building_cell || terrain.IsWaterAt(building_cell->first,
                                                    building_cell->second)) {
                throw std::runtime_error("Building must be placed on land.");
            }
        }
        cities.push_back({.position = position,
                          .owner = std::nullopt,
                          .buildings = std::move(buildings)});
    }
    return cities;
}

bool ClaimStartingCity(std::span<City> cities, std::uint32_t team) {
    const auto city = std::ranges::find_if(
        cities, [](const City &candidate) { return !candidate.owner; });
    if (city == cities.end()) {
        return false;
    }
    city->owner = team;
    return true;
}

} // namespace marching_orders
