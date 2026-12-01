#pragma once

#include "terrain_pathfinding.hpp"

#include <svanes/entity.hpp>
#include <svanes/timeline_system.hpp>
#include <svanes/vector2d.hpp>

#include <cstdint>
#include <map>
#include <optional>

namespace svanes {
class Registry;
}

namespace marching_orders {

class Scenario;
class Unit;

/**
 * Identifies what a ship is doing for its team's transport requests.
 *
 * MEMBERS:
 * - Pickup sails to the embarkation point of a waiting unit.
 * - Delivery carries cargo to its disembarkation point.
 * - Relocation sails to a point the player ordered, with or without cargo.
 */
enum class ShipTaskKind : std::uint8_t { Pickup, Delivery, Relocation };

/**
 * Describes the job of a ship that is not idle.
 *
 * FIELDS:
 * - kind identifies the job.
 * - passenger is the waiting unit for a pickup or the cargo otherwise. It is
 *   empty for an empty ship's relocation.
 * - target is where the ship is sailing, in world coordinates.
 * - dropoff is the land point where a delivery's cargo reappears.
 * - destination is the cargo's final destination, in world coordinates.
 */
struct ShipTask {
    ShipTaskKind kind;
    std::optional<svanes::Entity> passenger;
    svanes::Vector2D target;
    svanes::Vector2D dropoff;
    svanes::Vector2D destination;
};

/**
 * Describes a land unit waiting for a ship.
 *
 * FIELDS:
 * - team is the team of the unit and of the ships that can serve it.
 * - destination is the unit's final destination in world coordinates.
 * - route gives the boarding and landing points.
 * - requested_at is the transport clock time of the request, in tics.
 * - ship is the ship assigned to the request, or empty while none is.
 */
struct TransportRequest {
    std::uint32_t team;
    svanes::Vector2D destination;
    TransportRoute route;
    svanes::TicCount requested_at;
    std::optional<svanes::Entity> ship;
};

/**
 * Carries land units across the main sea on their team's ships. A land unit
 * ordered to a destination it cannot reach over land requests a ship if its
 * team has one. Empty ships are reassigned to requests whenever a ship
 * delivers cargo, a request is made or withdrawn, a player-moved empty ship
 * arrives, a ship is built, or a ship is lost.
 */
class TransportSystem {
public:
    /**
     * Creates a transport system with no requests.
     *
     * @param world The registry containing the units. It must outlive the
     * system.
     * @param scenario The match supplying terrain and territory. It must
     * outlive the system.
     */
    TransportSystem(svanes::Registry &world, const Scenario &scenario);

    /**
     * Carries out a player's movement order. A ship sails to the
     * destination. A land unit withdraws any request it has, then requests a
     * ship if it cannot reach the destination over land and its team has a
     * ship. Otherwise it moves as usual.
     *
     * @param unit The entity ID of the unit receiving the order.
     * @param destination The ordered position in world coordinates.
     *
     * @throws std::invalid_argument if the unit is aboard a ship or the
     * destination is nonfinite or outside the map.
     */
    void MoveUnit(svanes::Entity unit, svanes::Vector2D destination);

    /**
     * Withdraws a unit's request for a ship, freeing any ship assigned to it.
     * Units without a request are unaffected.
     *
     * @param unit The entity ID of the unit.
     */
    void CancelRequest(svanes::Entity unit);

    /**
     * Makes a newly built ship available to its team's requests.
     *
     * @param ship The entity ID of the ship.
     */
    void AddShip(svanes::Entity ship);

    /**
     * Forgets a unit that is leaving the match. A lost ship frees its
     * request. If its team has no ships left, every waiting unit of the team
     * heads for its destination over land.
     *
     * @param unit The entity ID of the unit, which must still be in the
     * registry if it is a unit.
     *
     * @return The ship's cargo, which leaves the match with it, or empty.
     */
    std::optional<svanes::Entity> RemoveUnit(svanes::Entity unit);

    /**
     * Boards waiting units that touch their ships, lands cargo at its
     * disembarkation points, and handles ships reaching ordered points.
     *
     * @param delta_tics The elapsed simulation time in tics.
     */
    void Update(svanes::TicCount delta_tics);

private:
    /**
     * Sends a ship to a player's destination, giving up any request it was
     * sailing to.
     *
     * @param ship The ship receiving the order.
     * @param destination The ordered position in world coordinates.
     */
    void MoveShip(Unit &ship, svanes::Vector2D destination);

    /**
     * Decides whether a land unit can only reach a destination by sea.
     *
     * @param unit The land unit.
     * @param destination The destination in world coordinates.
     * @return True if the destination is land that no land path joins to the
     * unit's position.
     */
    bool NeedsTransport(const Unit &unit, svanes::Vector2D destination) const;

    /**
     * Reports whether a team has a ship.
     *
     * @param team The team to check.
     * @param excluded A ship to leave out, such as one being removed.
     * @return True if the team owns a ship other than the excluded one.
     */
    bool HasShip(std::uint32_t team,
                 std::optional<svanes::Entity> excluded = std::nullopt) const;

    /**
     * Matches a team's ships without cargo or player orders to its requests.
     * Pairs with the lowest ship travel time to the embarkation point minus
     * the request's waiting time are assigned first.
     *
     * @param team The team whose ships and requests are matched.
     * @param excluded A ship to leave out, such as one being removed.
     */
    void Reassign(std::uint32_t team,
                  std::optional<svanes::Entity> excluded = std::nullopt);

    /**
     * Orders a ship to hold its current position.
     *
     * @param ship The entity ID of the ship.
     */
    void StopShip(svanes::Entity ship);

    /**
     * Boards each waiting unit whose body touches its assigned ship.
     */
    void BoardWaitingUnits();

    /**
     * Lands cargo at disembarkation points and finishes relocations.
     */
    void HandleArrivals();

    // Registry containing every unit.
    svanes::Registry &world;

    // Match supplying terrain and territory.
    const Scenario &scenario;

    // Waiting land units' requests, keyed by the unit's entity ID.
    std::map<svanes::Entity, TransportRequest> requests;

    // Jobs of ships that are not idle, keyed by the ship's entity ID.
    std::map<svanes::Entity, ShipTask> ship_tasks;

    // Simulation time elapsed since the match began, in tics.
    svanes::TicCount now = 0;
};

} // namespace marching_orders
