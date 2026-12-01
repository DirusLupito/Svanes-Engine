#include "basic_ai.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace marching_orders {

namespace {

/**
 * Tests whether a unit is eligible for the team's garrison or attack orders.
 *
 * @param unit The unit's current state.
 * @param team The ordering team.
 * @return True if the unit is alive and belongs to the ordering team. Ships
 * are left free to carry the team's land units.
 */
bool CanAssignUnit(const UnitState &unit, std::uint32_t team) {
    return unit.team == team && unit.current_health > 0.0F &&
           unit.type != UnitType::NuclearMissile && unit.type != UnitType::Ship;
}

/**
 * Measures the squared distance between a unit and a position.
 *
 * @param unit The unit whose position is measured from.
 * @param position The point to measure to, in world coordinates.
 *
 * @return The squared straight-line distance in world units squared.
 */
float SquaredDistance(const UnitState &unit, svanes::Vector2D position) {
    const float dx = unit.transform.x - position.x;
    const float dy = unit.transform.y - position.y;
    return dx * dx + dy * dy;
}

/**
 * Orders infantry from idle barracks, then ships from idle dockyards, then
 * buys armor from idle factories with the remaining budget.
 *
 * @param scenario The current cities, queues, and balances.
 * @param team The team placing the orders.
 * @param orders The orders to append to for this tick.
 */
void QueueUnits(const Scenario &scenario, std::uint32_t team,
                std::vector<AIOrder> &orders) {
    const auto &balances = scenario.GetMoney();
    const auto balance = balances.find(team);
    if (balance == balances.end()) {
        return;
    }
    auto budget = balance->second;
    const auto &cities = scenario.GetCities();
    // Facility and unit pairs in spending order.
    constexpr std::array production{
        std::pair{BuildingType::Barracks, UnitType::Infantry},
        std::pair{BuildingType::Dockyard, UnitType::Ship},
        std::pair{BuildingType::Factory, UnitType::Armor}};
    for (const auto &[building_type, unit_type] : production) {
        const auto cost = RulesFor(unit_type).cost;
        for (std::uint32_t index = 0; index < cities.size() && budget >= cost;
             ++index) {
            const auto &city = cities[index];
            if (city.owner != team) {
                continue;
            }
            const auto facility = std::ranges::find(
                city.buildings, building_type, &Building::type);
            if (facility != city.buildings.end() &&
                facility->production_queue.empty()) {
                orders.emplace_back(ProductionOrder{.city = index,
                                                    .building = building_type,
                                                    .type = unit_type});
                budget -= cost;
            }
        }
    }
}

} // namespace

std::string_view BasicAI::Name() const { return kName; }

void BasicAI::Assign(svanes::Entity unit, Assignment next,
                     svanes::Vector2D destination,
                     std::vector<AIOrder> &orders) {
    const auto current = assignments.find(unit);
    if (current == assignments.end() || current->second->city != next.city) {
        orders.emplace_back(
            MoveOrder{.unit = unit, .destination = destination});
    }
    if (current == assignments.end()) {
        assignments.emplace(unit, assignment_pool.Make(next));
    } else {
        *current->second = next;
    }
}

std::vector<AIOrder> BasicAI::Tick(const Scenario &scenario,
                                   std::uint32_t team) {
    std::vector<AIOrder> orders;
    QueueUnits(scenario, team, orders);

    const auto &cities = scenario.GetCities();
    const auto &units = scenario.GetUnits();
    std::erase_if(assignments, [&](const auto &entry) {
        const auto unit = units.find(entry.first);
        const auto &assignment = *entry.second;
        return unit == units.end() || !CanAssignUnit(unit->second, team) ||
               (assignment.garrison && cities[assignment.city].owner != team);
    });

    // Reserve surviving guards before assigning units to unguarded cities.
    std::vector<bool> guarded(cities.size());
    std::vector<svanes::Entity> available;
    for (const auto &[id, unit] : units) {
        if (!CanAssignUnit(unit, team)) {
            continue;
        }
        const auto assignment = assignments.find(id);
        if (assignment != assignments.end() && assignment->second->garrison) {
            guarded[assignment->second->city] = true;
        } else {
            available.push_back(id);
        }
    }

    for (std::uint32_t index = 0; index < cities.size() && !available.empty();
         ++index) {
        const auto &city = cities[index];
        if (city.owner != team || guarded[index]) {
            continue;
        }
        const auto nearest =
            std::ranges::min_element(available, {}, [&](auto id) {
                return SquaredDistance(units.at(id), city.position);
            });
        Assign(*nearest, {.city = index, .garrison = true}, city.position,
               orders);
        available.erase(nearest);
    }

    if (available.empty()) {
        return orders;
    }
    std::vector<std::uint32_t> targets;
    for (std::uint32_t index = 0; index < cities.size(); ++index) {
        if (cities[index].owner != team) {
            targets.push_back(index);
        }
    }
    if (targets.empty()) {
        return orders;
    }

    for (const auto id : available) {
        const auto &unit = units.at(id);
        const auto nearest =
            std::ranges::min_element(targets, {}, [&](auto index) {
                return SquaredDistance(unit, cities[index].position);
            });
        Assign(id, {.city = *nearest, .garrison = false},
               cities[*nearest].position, orders);
    }
    return orders;
}

} // namespace marching_orders
