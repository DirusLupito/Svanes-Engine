#include "match_setup.hpp"
#include "city.hpp"
#include "scenario.hpp"

#include <random>
#include <stdexcept>
#include <utility>

namespace marching_orders {

std::unique_ptr<Scenario> CreateMatch(const Terrain &terrain,
                                      svanes::Registry &world,
                                      std::span<const std::uint32_t> players,
                                      std::uint32_t city_count) {
    if (players.empty() || city_count < players.size() ||
        city_count > 3 * players.size()) {
        throw std::invalid_argument(
            "City count must be between one and three per player.");
    }
    auto cities = CreateStartingCities(terrain, city_count);
    for (std::size_t index = 0; index < players.size(); ++index) {
        std::swap(cities[index],
                  cities[index * cities.size() / players.size()]);
    }
    std::mt19937 generator{std::random_device{}()};
    for (std::size_t index = players.size(); index < cities.size(); ++index) {
        auto &city = cities[index];
        const auto building =
            city.buildings[std::uniform_int_distribution<std::size_t>{
                0, city.buildings.size() - 1}(generator)];
        city.buildings = {building};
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
