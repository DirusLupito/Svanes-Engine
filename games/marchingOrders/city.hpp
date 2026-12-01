#pragma once

#include "building.hpp"

#include <svanes/vector2d.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace marching_orders {

class Terrain;

// Influence contributed at the center of an owned city's stamp.
inline constexpr float kCityControlStrength = 0.1F;

// Maximum distance of a city's influence stamp in world units.
inline constexpr float kCityControlRadius = 40.0F;

// Sight radius of an owned city in world units.
inline constexpr float kCitySightRadius = 40.0F;

// Displacement from the city center to its starting recon unit, in world units.
inline constexpr svanes::Vector2D kStartingReconOffset{0.0F, 12.0F};

/**
 * Describes a city on the map.
 *
 * FIELDS:
 * - position is the city's location in world coordinates.
 * - owner is the team that holds the city and its buildings, or empty while
 *   they are unclaimed.
 * - buildings lists the static building sites associated with the city.
 * - Capture() transfers ownership when one team controls its location.
 */
struct City {
    /**
     * Applies the territory owner's claim to the city.
     *
     * @param team The owner of the territory under the city. An empty value
     * leaves the city with its current owner.
     */
    void Capture(std::optional<std::uint32_t> team);

    svanes::Vector2D position;
    std::optional<std::uint32_t> owner = std::nullopt;
    std::vector<Building> buildings;
};

/**
 * Provides the building sites every starting city begins with.
 *
 * @return The buildings and their offsets from the city center.
 */
std::vector<Building> StartingBuildings();

/**
 * Samples unused land tiles that can fit the buildings and starting recon.
 * Each sample is uniform. Each city gets up to ten retries to meet the
 * preferred separation. If all samples are too close, the site farthest
 * from its nearest city is used.
 *
 * @param terrain The map on which the cities are placed.
 * @param count The number of cities to place.
 * @return Unclaimed cities in placement order.
 *
 * @throws std::invalid_argument if count is zero.
 * @throws std::runtime_error if too few land tiles can fit the city layout.
 */
std::vector<City> CreateStartingCities(const Terrain &terrain,
                                       std::uint32_t count);

/**
 * Assigns an unclaimed city to a team joining the match.
 *
 * @param cities The cities in scenario order.
 * @param team The team receiving the city.
 * @return True if the first unclaimed city was assigned, or false if all
 * cities were already claimed.
 */
bool ClaimStartingCity(std::span<City> cities, std::uint32_t team);

} // namespace marching_orders
