#include "transport_system.hpp"
#include "scenario.hpp"
#include "unit.hpp"
#include "units/ship.hpp"

#include <svanes/registry.hpp>

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <tuple>
#include <vector>

namespace marching_orders {

// Distance between unit centers at which their bodies touch, in world units.
constexpr float kBoardingDistance = 2.0F * kUnitBodyRadius;

// Distance from a ship's target at which the ship has arrived, in world
// units. Another ship holding the exact point cannot keep it from arriving.
constexpr float kShipArrivalDistance = 2.0F * kUnitBodyRadius;

/**
 * Locates a unit on the map.
 *
 * @param world The registry containing the unit.
 * @param unit The unit's entity ID.
 * @return The unit's position in world coordinates.
 */
static svanes::Vector2D PositionOf(const svanes::Registry &world,
                                   svanes::Entity unit) {
    const auto &pose = world.GetComponent<svanes::Transform>(unit);
    return {pose.x, pose.y};
}

/**
 * Measures the straight-line distance between two points.
 *
 * @param from The first point in world coordinates.
 * @param to The second point in world coordinates.
 * @return The distance in world units.
 */
static float Distance(svanes::Vector2D from, svanes::Vector2D to) {
    return std::hypot(to.x - from.x, to.y - from.y);
}

TransportSystem::TransportSystem(svanes::Registry &world,
                                 const Scenario &scenario)
    : world(world), scenario(scenario) {}

void TransportSystem::MoveUnit(svanes::Entity id,
                               svanes::Vector2D destination) {
    auto &unit = world.GetComponent<Unit>(id);
    if (unit.GetCarrier()) {
        throw std::invalid_argument("A unit aboard a ship cannot take orders.");
    }
    const auto &terrain = scenario.GetTerrain();
    if (!terrain.CellAt(destination)) {
        throw std::invalid_argument(
            "Unit cannot enter the requested destination.");
    }
    if (unit.GetType() == UnitType::Ship) {
        MoveShip(unit, destination);
        return;
    }

    CancelRequest(id);
    const auto team = unit.GetTeam();
    if (NeedsTransport(unit, destination) && HasShip(team)) {
        const auto position = PositionOf(world, id);
        const float land_speed = unit.GetRules().base_speed;
        auto route = FindTransportRoute(terrain, position, destination,
                                        land_speed, ShipRules.base_speed,
                                        scenario.TerritoryEntryFor(team));

        // Leave territory out if it keeps the unit from every coast.
        if (!route) {
            route = FindTransportRoute(terrain, position, destination,
                                       land_speed, ShipRules.base_speed);
        }
        if (route) {
            unit.SetDestination(world, route->pickup);
            requests.emplace(id, TransportRequest{.team = team,
                                                  .destination = destination,
                                                  .route = *route,
                                                  .requested_at = now});
            Reassign(team);
            return;
        }
    }
    unit.SetDestination(world, destination);
}

void TransportSystem::MoveShip(Unit &ship, svanes::Vector2D destination) {
    ship.SetDestination(world, destination);
    const auto id = ship.GetEntity();
    std::optional<svanes::Entity> cargo;
    svanes::Vector2D cargo_destination{};
    if (const auto task = ship_tasks.find(id); task != ship_tasks.end()) {
        if (task->second.kind == ShipTaskKind::Pickup) {
            requests.at(*task->second.passenger).ship.reset();
        } else {
            cargo = task->second.passenger;
            cargo_destination = task->second.destination;
        }
    }
    ship_tasks.insert_or_assign(id, ShipTask{.kind = ShipTaskKind::Relocation,
                                             .passenger = cargo,
                                             .target = destination,
                                             .destination = cargo_destination});
}

void TransportSystem::CancelRequest(svanes::Entity unit) {
    const auto request = requests.find(unit);
    if (request == requests.end()) {
        return;
    }
    const auto team = request->second.team;
    const auto ship = request->second.ship;
    requests.erase(request);
    if (ship) {
        ship_tasks.erase(*ship);
        StopShip(*ship);
    }
    Reassign(team);
}

void TransportSystem::AddShip(svanes::Entity ship) {
    Reassign(world.GetComponent<Unit>(ship).GetTeam());
}

std::optional<svanes::Entity> TransportSystem::RemoveUnit(svanes::Entity id) {
    if (requests.contains(id)) {
        CancelRequest(id);
        return std::nullopt;
    }
    if (!world.HasComponent<Unit>(id)) {
        return std::nullopt;
    }
    const auto &ship = world.GetComponent<Unit>(id);
    if (ship.GetType() != UnitType::Ship) {
        return std::nullopt;
    }

    std::optional<svanes::Entity> cargo;
    if (const auto task = ship_tasks.find(id); task != ship_tasks.end()) {
        if (task->second.kind == ShipTaskKind::Pickup) {
            requests.at(*task->second.passenger).ship.reset();
        } else {
            cargo = task->second.passenger;
        }
        ship_tasks.erase(task);
    }

    const auto team = ship.GetTeam();
    if (HasShip(team, id)) {
        Reassign(team, id);
        return cargo;
    }

    // Without ships, waiting units behave as if transport did not exist.
    for (auto request = requests.begin(); request != requests.end();) {
        if (request->second.team != team) {
            ++request;
            continue;
        }
        world.GetComponent<Unit>(request->first)
            .SetDestination(world, request->second.destination);
        request = requests.erase(request);
    }
    return cargo;
}

void TransportSystem::Update(svanes::TicCount delta_tics) {
    now += delta_tics;
    BoardWaitingUnits();
    HandleArrivals();
}

bool TransportSystem::NeedsTransport(const Unit &unit,
                                     svanes::Vector2D destination) const {
    const auto &terrain = scenario.GetTerrain();
    const auto from = terrain.CellAt(PositionOf(world, unit.GetEntity()));
    const auto to = terrain.CellAt(destination);
    return from && to && !terrain.IsWaterAt(to->first, to->second) &&
           !terrain.AreConnected(*from, *to);
}

bool TransportSystem::HasShip(std::uint32_t team,
                              std::optional<svanes::Entity> excluded) const {
    bool found = false;
    world.ForEach<Unit>([&](svanes::Entity id, const Unit &unit) {
        found |= id != excluded && unit.GetType() == UnitType::Ship &&
                 unit.GetTeam() == team;
    });
    return found;
}

void TransportSystem::Reassign(std::uint32_t team,
                               std::optional<svanes::Entity> excluded) {
    std::vector<svanes::Entity> ships;
    world.ForEach<Unit>([&](svanes::Entity id, const Unit &unit) {
        if (id == excluded || unit.GetType() != UnitType::Ship ||
            unit.GetTeam() != team) {
            return;
        }
        const auto task = ship_tasks.find(id);
        if (task == ship_tasks.end() ||
            task->second.kind == ShipTaskKind::Pickup) {
            ships.push_back(id);
        }
    });

    // Subtracting the time a request has waited keeps distant units from
    // being passed over indefinitely by closer ones.
    std::vector<std::tuple<float, svanes::Entity, svanes::Entity>> pairings;
    for (const auto ship : ships) {
        const auto position = PositionOf(world, ship);
        for (const auto &[unit, request] : requests) {
            if (request.team != team) {
                continue;
            }
            const float travel =
                Distance(position, request.route.embark) / ShipRules.base_speed;
            const float waited =
                static_cast<float>(now - request.requested_at) /
                svanes::TicsPerSecond;
            pairings.emplace_back(travel - waited, ship, unit);
        }
    }
    std::ranges::sort(pairings);

    std::map<svanes::Entity, svanes::Entity> assignments;
    std::set<svanes::Entity> served;
    for (const auto &[score, ship, unit] : pairings) {
        if (!assignments.contains(ship) && !served.contains(unit)) {
            assignments.emplace(ship, unit);
            served.insert(unit);
        }
    }

    for (auto &[unit, request] : requests) {
        if (request.team == team) {
            request.ship.reset();
        }
    }
    for (const auto ship : ships) {
        const auto task = ship_tasks.find(ship);
        const auto assignment = assignments.find(ship);
        if (assignment == assignments.end()) {
            if (task != ship_tasks.end()) {
                ship_tasks.erase(task);
                StopShip(ship);
            }
            continue;
        }
        auto &request = requests.at(assignment->second);
        request.ship = ship;
        if (task != ship_tasks.end() &&
            task->second.passenger == assignment->second) {
            continue;
        }
        ship_tasks.insert_or_assign(ship,
                                    ShipTask{.kind = ShipTaskKind::Pickup,
                                             .passenger = assignment->second,
                                             .target = request.route.embark});
        world.GetComponent<Unit>(ship).SetDestination(world,
                                                      request.route.embark);
    }
}

void TransportSystem::StopShip(svanes::Entity ship) {
    world.GetComponent<Unit>(ship).SetDestination(world,
                                                  PositionOf(world, ship));
}

void TransportSystem::BoardWaitingUnits() {
    for (auto request = requests.begin(); request != requests.end();) {
        const auto &[unit, waiting] = *request;
        if (!waiting.ship ||
            Distance(PositionOf(world, unit),
                     PositionOf(world, *waiting.ship)) > kBoardingDistance) {
            ++request;
            continue;
        }
        const auto ship = *waiting.ship;
        world.GetComponent<Unit>(unit).Board(world, ship);
        ship_tasks.insert_or_assign(
            ship, ShipTask{.kind = ShipTaskKind::Delivery,
                           .passenger = unit,
                           .target = waiting.route.disembark,
                           .dropoff = waiting.route.dropoff,
                           .destination = waiting.destination});
        world.GetComponent<Unit>(ship).SetDestination(world,
                                                      waiting.route.disembark);
        request = requests.erase(request);
    }
}

void TransportSystem::HandleArrivals() {
    std::vector<std::uint32_t> teams;
    for (auto task = ship_tasks.begin(); task != ship_tasks.end();) {
        auto &[id, job] = *task;
        if (job.kind == ShipTaskKind::Pickup ||
            Distance(PositionOf(world, id), job.target) >
                kShipArrivalDistance) {
            ++task;
            continue;
        }
        auto &ship = world.GetComponent<Unit>(id);
        if (job.kind == ShipTaskKind::Delivery) {
            auto &cargo = world.GetComponent<Unit>(*job.passenger);
            cargo.Disembark(world, job.dropoff);
            cargo.SetDestination(world, job.destination);
            StopShip(id);
        } else if (job.passenger) {
            // A loaded ship moved by the player picks a new landing point
            // for its cargo from where it stopped.
            const auto &cargo = world.GetComponent<Unit>(*job.passenger);
            const auto route = FindTransportRoute(
                scenario.GetTerrain(), PositionOf(world, id), job.destination,
                cargo.GetRules().base_speed, ShipRules.base_speed);
            if (!route) {
                throw std::logic_error(
                    "A loaded ship has no route to its cargo's destination.");
            }
            job = ShipTask{.kind = ShipTaskKind::Delivery,
                           .passenger = job.passenger,
                           .target = route->disembark,
                           .dropoff = route->dropoff,
                           .destination = job.destination};
            ship.SetDestination(world, route->disembark);
            ++task;
            continue;
        }
        teams.push_back(ship.GetTeam());
        task = ship_tasks.erase(task);
    }
    for (const auto team : teams) {
        Reassign(team);
    }
}

} // namespace marching_orders
