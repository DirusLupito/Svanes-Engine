#include "city.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <utility>

namespace marching_orders {

// Preferred minimum separation between city centers, in world units.
constexpr float kCityDistanceEpsilon = 40.0F;

// Extra samples allowed after a city site fails the separation check.
constexpr std::uint32_t kCityPlacementRetries = 10;

// Distance from a city center to its dockyard, in world units.
constexpr float kDockyardDistance = 50.0F;

// Evenly spaced directions checked for a dockyard site around a city.
constexpr std::uint32_t kDockyardDirections = 360;

/**
 * Places a dockyard in the main sea at a random direction from a city.
 *
 * @param terrain The map containing the city.
 * @param city_position The city's center in world coordinates.
 * @param generator The source of the random direction.
 *
 * @return The dockyard, or empty if no direction reaches the main sea at the
 * dockyard distance.
 */
static std::optional<Building> FindDockyard(const Terrain &terrain,
                                            svanes::Vector2D city_position,
                                            std::mt19937 &generator) {
    std::vector<svanes::Vector2D> offsets;
    for (std::uint32_t direction = 0; direction < kDockyardDirections;
         ++direction) {
        const float angle =
            2.0F * std::numbers::pi_v<float> * direction / kDockyardDirections;
        const svanes::Vector2D offset{kDockyardDistance * std::cos(angle),
                                      kDockyardDistance * std::sin(angle)};
        const auto cell = terrain.CellAt(city_position + offset);
        if (cell && terrain.IsSeaAt(cell->first, cell->second)) {
            offsets.push_back(offset);
        }
    }
    if (offsets.empty()) {
        return std::nullopt;
    }
    std::uniform_int_distribution<std::size_t> pick{0, offsets.size() - 1};
    return Building{.type = BuildingType::Dockyard,
                    .offset = offsets[pick(generator)]};
}

/**
 * Counts the cities with a dockyard on each coast.
 *
 * @param terrain The map containing the cities.
 * @param cities The cities to count.
 *
 * @return The number of dockyard cities, indexed by coast.
 */
static std::array<std::size_t, kCoastCount>
CountDockyardCities(const Terrain &terrain, std::span<const City> cities) {
    std::array<std::size_t, kCoastCount> counts{};
    for (const auto &city : cities) {
        const auto coast = CityCoast(terrain, city);
        if (coast && HasDockyard(city)) {
            ++counts[*coast];
        }
    }
    return counts;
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

bool HasDockyard(const City &city) {
    return std::ranges::find(city.buildings, BuildingType::Dockyard,
                             &Building::type) != city.buildings.end();
}

std::optional<std::size_t> CityCoast(const Terrain &terrain, const City &city) {
    const auto cell = terrain.CellAt(city.position).value();
    return terrain.CoastAt(cell.first, cell.second);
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
        if (auto dockyard =
                FindDockyard(terrain, sites[best_site], generator)) {
            cities.back().buildings.push_back(*dockyard);
        }
        sites[best_site] = sites.back();
        sites.pop_back();
    }

    if (count < kCoastCount) {
        return cities;
    }

    // Move a city to each coast that lacks a dockyard, without taking the
    // only dockyard city from another coast.
    for (std::size_t coast = 0; coast < kCoastCount; ++coast) {
        const auto dockyard_cities = CountDockyardCities(terrain, cities);
        if (dockyard_cities[coast] != 0) {
            continue;
        }

        std::vector<std::size_t> replaceable;
        for (std::size_t index = 0; index < cities.size(); ++index) {
            const auto other = CityCoast(terrain, cities[index]);
            if (!other || !HasDockyard(cities[index]) ||
                dockyard_cities[*other] > 1) {
                replaceable.push_back(index);
            }
        }
        if (replaceable.empty()) {
            throw std::logic_error(
                "Every city holds the only dockyard on its coast.");
        }
        const auto replaced =
            replaceable[std::uniform_int_distribution<std::size_t>{
                0, replaceable.size() - 1}(generator)];

        std::vector<std::size_t> candidates;
        for (std::size_t site = 0; site < sites.size(); ++site) {
            const auto cell = terrain.CellAt(sites[site]).value();
            if (terrain.CoastAt(cell.first, cell.second) == coast) {
                candidates.push_back(site);
            }
        }
        std::ranges::shuffle(candidates, generator);

        // Prefer a site clear of the other cities. Fall back to the first site
        // near the sea if none is.
        std::optional<std::pair<std::size_t, Building>> fallback;
        std::optional<std::pair<std::size_t, Building>> chosen;
        for (const auto site : candidates) {
            const auto dockyard = FindDockyard(terrain, sites[site], generator);
            if (!dockyard) {
                continue;
            }
            if (!fallback) {
                fallback.emplace(site, *dockyard);
            }
            bool separated = true;
            for (std::size_t index = 0; index < cities.size(); ++index) {
                const auto delta = sites[site] - cities[index].position;
                if (index != replaced &&
                    delta.x * delta.x + delta.y * delta.y <
                        kCityDistanceEpsilon * kCityDistanceEpsilon) {
                    separated = false;
                    break;
                }
            }
            if (separated) {
                chosen.emplace(site, *dockyard);
                break;
            }
        }
        if (!chosen) {
            chosen = fallback;
        }
        if (!chosen) {
            throw std::runtime_error(
                "No city site on a coast can fit a dockyard.");
        }

        auto &city = cities[replaced];
        city.position = sites[chosen->first];
        city.buildings = buildings;
        city.buildings.push_back(chosen->second);
        sites[chosen->first] = sites.back();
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
