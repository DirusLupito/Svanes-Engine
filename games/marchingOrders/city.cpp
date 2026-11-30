#include "city.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>

namespace marching_orders {

// Starting city positions in world coordinates, in snapshot order.
constexpr std::array<svanes::Vector2D, 4> kCityPositions{
    svanes::Vector2D{-289.5F, -269.5F}, svanes::Vector2D{-209.5F, 220.5F},
    svanes::Vector2D{120.5F, 360.5F}, svanes::Vector2D{-31.5F, -90.5F}};

void City::Capture(std::optional<std::uint32_t> team) {
    if (team) {
        owner = team;
    }
}

std::vector<City> CreateStartingCities(const Terrain &terrain) {
    std::vector<City> cities;
    cities.reserve(kCityPositions.size());
    for (const auto &position : kCityPositions) {
        const auto cell = terrain.CellAt(position);
        if (!cell) {
            throw std::out_of_range("City is placed outside the map.");
        }
        if (terrain.IsWaterAt(cell->first, cell->second)) {
            throw std::runtime_error("City is placed on water.");
        }
        cities.push_back({.position = position, .owner = std::nullopt});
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
