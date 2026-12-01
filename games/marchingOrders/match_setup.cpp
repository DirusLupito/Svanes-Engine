#include "match_setup.hpp"
#include "city.hpp"
#include "scenario.hpp"

#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

namespace marching_orders {

std::unique_ptr<Scenario> CreateMatch(const Terrain &terrain,
                                      svanes::Registry &world,
                                      std::span<const std::uint32_t> players) {
    if (players.empty()) {
        throw std::invalid_argument("A match needs at least one player.");
    }
    auto sites = CreateStartingCities(
        terrain, static_cast<std::uint32_t>(players.size()) * 2);
    std::vector<City> cities;
    cities.reserve(sites.size());
    for (std::size_t index = 0; index < sites.size(); index += 2) {
        cities.push_back(std::move(sites[index]));
    }
    std::mt19937 generator{std::random_device{}()};
    for (std::size_t index = 1; index < sites.size(); index += 2) {
        auto &city = sites[index];
        const auto building =
            city.buildings[std::uniform_int_distribution<std::size_t>{
                0, city.buildings.size() - 1}(generator)];
        city.buildings = {building};
        cities.push_back(std::move(city));
    }
    auto scenario =
        std::make_unique<Scenario>(terrain, world, std::move(cities));
    for (std::size_t index = 0; index < players.size(); ++index) {
        const auto team = players[index];
        if (!scenario->AssignStartingCity(team)) {
            throw std::logic_error("A player has no starting city.");
        }
        const auto position = scenario->GetCities()[index].position +
                              svanes::Vector2D{0.0F, 12.0F};
        scenario->SpawnUnit(position, UnitType::Recon, team);
    }
    return scenario;
}

} // namespace marching_orders
