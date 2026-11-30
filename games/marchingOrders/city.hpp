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
 * Creates the cities present at the start of the match.
 *
 * @param terrain The map on which the cities are placed.
 * @return Unclaimed cities in the same order on every peer.
 *
 * @throws std::out_of_range if a city is placed outside the map.
 * @throws std::runtime_error if a city is placed on water or a building is
 * placed outside the map or on water.
 */
std::vector<City> CreateStartingCities(const Terrain &terrain);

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
