#include "city.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <random>
#include <stdexcept>

namespace marching_orders {

// Preferred minimum separation between city centers, in world units.
constexpr float kCityDistanceEpsilon = 40.0F;

// Extra samples allowed after a city site fails the separation check.
constexpr std::uint32_t kCityPlacementRetries = 10;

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

    const auto buildings = StartingBuildings();
    const auto silo = MakeCityBuilding(BuildingType::NuclearSilo);
    const auto is_land = [&terrain](svanes::Vector2D position) {
        const auto cell = terrain.CellAt(position);
        return cell && !terrain.IsWaterAt(cell->first, cell->second);
    };
    const auto width = terrain.Width();
    const auto height = terrain.Height();
    const svanes::Vector2D origin{-0.5F * width, -0.5F * height};
    std::vector<svanes::Vector2D> sites;
    for (std::int32_t y = 0; y < height; ++y) {
        for (std::int32_t x = 0; x < width; ++x) {
            if (terrain.IsWaterAt(x, y)) {
                continue;
            }
            const auto position = origin + svanes::Vector2D{x + 0.5F, y + 0.5F};
            if (is_land(position + kStartingReconOffset) &&
                is_land(silo.WorldPosition(position)) &&
                std::ranges::all_of(buildings, [&](const Building &building) {
                    return is_land(building.WorldPosition(position));
                })) {
                sites.push_back(position);
            }
        }
    }
    if (sites.size() < count) {
        throw std::runtime_error("Too few land tiles can fit the city layout.");
    }

    std::mt19937 generator{std::random_device{}()};
    std::vector<City> cities;
    cities.reserve(count);
    for (std::uint32_t index = 0; index < count; ++index) {
        std::uniform_int_distribution<std::size_t> sample{0, sites.size() - 1};
        std::size_t best_site = 0;
        float best_distance_squared = -1.0F;
        for (std::uint32_t attempt = 0; attempt <= kCityPlacementRetries;
             ++attempt) {
            const auto site = sample(generator);
            float nearest_distance_squared =
                std::numeric_limits<float>::infinity();
            for (const auto &city : cities) {
                const auto delta = sites[site] - city.position;
                nearest_distance_squared =
                    std::min(nearest_distance_squared,
                             delta.x * delta.x + delta.y * delta.y);
            }
            if (nearest_distance_squared > best_distance_squared) {
                best_site = site;
                best_distance_squared = nearest_distance_squared;
            }
            if (nearest_distance_squared >=
                kCityDistanceEpsilon * kCityDistanceEpsilon) {
                break;
            }
        }
        cities.push_back(
            {.position = sites[best_site], .buildings = buildings});
        sites[best_site] = sites.back();
        sites.pop_back();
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
