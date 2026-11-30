#include "city.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <stdexcept>

namespace marching_orders {

void City::Capture(std::optional<std::uint32_t> team) {
    if (team) {
        owner = team;
    }
}

std::vector<City> CreateStartingCities(const Terrain &terrain) {
    // Starting cities and their fixed building sites, in snapshot order.
    std::vector<City> cities{
        {.position = {-289.5F, -269.5F},
         .buildings = {{BuildingType::Barracks, {-18.0F, -7.0F}},
                       {BuildingType::Factory, {18.0F, -7.0F}}}},
        {.position = {-209.5F, 220.5F},
         .buildings = {{BuildingType::Barracks, {-15.0F, 10.0F}}}},
        {.position = {120.5F, 360.5F},
         .buildings = {{BuildingType::Factory, {15.0F, 10.0F}}}},
        {.position = {-31.5F, -90.5F}, .buildings = {}}};
    for (const auto &city : cities) {
        const auto cell = terrain.CellAt(city.position);
        if (!cell) {
            throw std::out_of_range("City is placed outside the map.");
        }
        if (terrain.IsWaterAt(cell->first, cell->second)) {
            throw std::runtime_error("City is placed on water.");
        }
        for (const auto &building : city.buildings) {
            const auto building_cell =
                terrain.CellAt(building.WorldPosition(city.position));
            if (!building_cell || terrain.IsWaterAt(building_cell->first,
                                                    building_cell->second)) {
                throw std::runtime_error("Building must be placed on land.");
            }
        }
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
