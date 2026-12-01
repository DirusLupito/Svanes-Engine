#include "match_setup.hpp"
#include "city.hpp"
#include "scenario.hpp"

#include <algorithm>
#include <limits>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

namespace marching_orders {

// Number of cities per silo when calculating the match's silo count.
constexpr std::size_t kCitiesPerSilo = 10;

std::uint32_t CountLobbyPlayers(std::span<const LobbySlot> slots) {
    return static_cast<std::uint32_t>(
        std::count_if(slots.begin(), slots.end(), [](const LobbySlot &slot) {
            return slot.player.has_value() || !slot.bot_name.empty();
        }));
}

std::unique_ptr<Scenario> CreateMatch(const Terrain &terrain,
                                      svanes::Registry &world,
                                      std::span<LobbySlot> slots,
                                      std::uint32_t city_count) {
    const auto count = CountLobbyPlayers(slots);
    if (count == 0 || city_count < count || city_count > 3ULL * count) {
        throw std::invalid_argument(
            "City count must be between one and three per player.");
    }

    std::vector<std::uint32_t> teams;
    teams.reserve(count);
    std::vector<std::optional<std::uint32_t>> bot_teams(slots.size());
    // Network client IDs grow from one. Assign bot teams from the other end
    // so that they do not collide with any client IDs.
    auto next_bot_team = std::numeric_limits<std::uint32_t>::max();
    for (std::size_t index = 0; index < slots.size(); ++index) {
        const auto &slot = slots[index];
        if (slot.player) {
            teams.push_back(*slot.player);
        } else if (!slot.bot_name.empty()) {
            while (std::ranges::any_of(slots, [&](const LobbySlot &candidate) {
                return candidate.player == next_bot_team;
            })) {
                --next_bot_team;
            }
            bot_teams[index] = next_bot_team;
            teams.push_back(next_bot_team--);
        }
    }

    auto cities = CreateStartingCities(terrain, city_count);
    for (std::size_t index = 0; index < teams.size(); ++index) {
        std::swap(cities[index], cities[index * cities.size() / teams.size()]);
    }
    std::mt19937 generator{std::random_device{}()};
    for (std::size_t index = teams.size(); index < cities.size(); ++index) {
        auto &city = cities[index];
        const auto building =
            city.buildings[std::uniform_int_distribution<std::size_t>{
                0, city.buildings.size() - 1}(generator)];
        city.buildings = {building};
    }

    const auto silo = MakeCityBuilding(BuildingType::NuclearSilo);
    const auto silo_count =
        (cities.size() + kCitiesPerSilo - 1) / kCitiesPerSilo;
    std::vector<std::size_t> silo_sites;
    for (std::size_t index = 0; index < cities.size(); ++index) {
        const auto center = cities[index].position;
        const auto site = silo.WorldPosition(center);
        const auto deployment = silo.DeploymentPosition(center);
        if (terrain.CanTraverse(site, site, false) &&
            terrain.CanTraverse(deployment, deployment, false)) {
            silo_sites.push_back(index);
        }
    }
    if (silo_sites.size() < silo_count) {
        throw std::runtime_error(
            "Too few cities have land for a nuclear silo.");
    }
    std::ranges::shuffle(silo_sites, generator);
    for (std::size_t index = 0; index < silo_count; ++index) {
        cities[silo_sites[index]].buildings.push_back(silo);
    }

    auto scenario =
        std::make_unique<Scenario>(terrain, world, std::move(cities));
    for (std::size_t index = 0; index < teams.size(); ++index) {
        const auto team = teams[index];
        if (!scenario->AssignStartingCity(team)) {
            throw std::logic_error("A player has no starting city.");
        }
        const auto position = scenario->GetCities()[index].position +
                              svanes::Vector2D{0.0F, 12.0F};
        scenario->SpawnUnit(position, UnitType::Recon, team);
    }
    for (std::size_t index = 0; index < slots.size(); ++index) {
        slots[index].bot_team = bot_teams[index];
    }
    return scenario;
}

} // namespace marching_orders
