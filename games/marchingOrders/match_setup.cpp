#include "match_setup.hpp"
#include "city.hpp"
#include "scenario.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <numeric>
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
    if (count == 0 || city_count < count || city_count > kMaxCities) {
        throw std::invalid_argument(
            "City count must be between the player count and " +
            std::to_string(kMaxCities) + ".");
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
    std::mt19937 generator{std::random_device{}()};
    std::ranges::shuffle(cities, generator);

    // Starting cities keep every building. On each coast where none of them
    // has a dockyard, one other dockyard city keeps only its dockyard.
    std::array<bool, kCoastCount> coast_has_starting_dockyard{};
    std::array<std::vector<std::size_t>, kCoastCount> stripped_dockyards;
    for (std::size_t index = 0; index < cities.size(); ++index) {
        const auto coast = CityCoast(terrain, cities[index]);
        if (!coast || !HasDockyard(cities[index])) {
            continue;
        }
        if (index < teams.size()) {
            coast_has_starting_dockyard[*coast] = true;
        } else {
            stripped_dockyards[*coast].push_back(index);
        }
    }
    std::vector<std::size_t> dockyard_keepers;
    for (std::size_t coast = 0; coast < kCoastCount; ++coast) {
        const auto &candidates = stripped_dockyards[coast];
        if (!coast_has_starting_dockyard[coast] && !candidates.empty()) {
            dockyard_keepers.push_back(
                candidates[std::uniform_int_distribution<std::size_t>{
                    0, candidates.size() - 1}(generator)]);
        }
    }

    for (std::size_t index = teams.size(); index < cities.size(); ++index) {
        auto &city = cities[index];
        const auto building =
            std::ranges::find(dockyard_keepers, index) != dockyard_keepers.end()
                ? *std::ranges::find(city.buildings, BuildingType::Dockyard,
                                     &Building::type)
                : city.buildings[std::uniform_int_distribution<std::size_t>{
                      0, city.buildings.size() - 1}(generator)];
        city.buildings = {building};
    }

    const auto silo = MakeCityBuilding(BuildingType::NuclearSilo);
    const auto silo_count =
        (cities.size() + kCitiesPerSilo - 1) / kCitiesPerSilo;
    std::vector<std::size_t> silo_sites(cities.size());
    std::iota(silo_sites.begin(), silo_sites.end(), std::size_t{0});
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
        const auto position =
            scenario->GetCities()[index].position + kStartingReconOffset;
        scenario->SpawnUnit(position, UnitType::Recon, team);
    }
    for (std::size_t index = 0; index < slots.size(); ++index) {
        slots[index].bot_team = bot_teams[index];
    }
    return scenario;
}

} // namespace marching_orders
