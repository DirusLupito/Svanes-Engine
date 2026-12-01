#pragma once

#include "city.hpp"
#include "economy_system.hpp"
#include "terrain.hpp"
#include "unit.hpp"

#include <svanes/entity.hpp>
#include <svanes/geometry/primitive_geometry.hpp>
#include <svanes/network/network_message.hpp>
#include <svanes/render/basic_render_types.hpp>
#include <svanes/timeline_system.hpp>
#include <svanes/vector2d.hpp>

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace marching_orders {

/**
 * Provides the color that represents a team on the map.
 *
 * @param team The team's ID in the match.
 *
 * @return The team's color.
 */
svanes::Color TeamColor(std::uint32_t team);

/**
 * Identifies the order carried by a client request.
 *
 * MEMBERS:
 * - Move directs an existing unit to a destination.
 * - Spawn requests a new unit at a position on the map.
 * - Pursue directs an existing unit to follow and attack an enemy unit.
 * - Start requests that the lobby begin the match.
 * - SetCityCount sets the number of cities to place at match start.
 * - RenamePlayer changes the requesting client's lobby name.
 * - SetBot selects an AI for a lobby seat by name. An empty name clears it.
 * - Produce adds a unit to a building's production queue.
 * - TargetSilo sets a missile silo's impact point and launches if stocked.
 */
enum class OrderType : std::uint8_t {
    Move,
    Spawn,
    Pursue,
    Start,
    SetCityCount,
    RenamePlayer,
    SetBot,
    Produce,
    TargetSilo
};

/**
 * Directs a unit to a position on the map.
 *
 * FIELDS:
 * - unit is the server entity ID from the scenario.
 * - destination is the requested position in world coordinates.
 * - Encode() builds a movement request to send to the server.
 * - Decode() reads and validates a received movement request.
 */
struct MoveOrder {
    svanes::Entity unit;
    svanes::Vector2D destination;

    /**
     * Encodes the order for delivery to the server.
     *
     * @return The movement request.
     */
    svanes::NetworkMessage Encode() const;

    /**
     * Reads a movement request from a client.
     *
     * @param message The complete request.
     *
     * @return The addressed unit and destination.
     *
     * @throws std::invalid_argument if the request is malformed.
     */
    static MoveOrder Decode(const svanes::NetworkMessage &message);
};

/**
 * Requests a new unit for the client issuing the order.
 *
 * FIELDS:
 * - position is the requested spawn point in world coordinates.
 * - type identifies the kind of unit to spawn.
 * - Encode() builds the request sent to the server.
 * - Decode() reads a spawn request received from a client.
 */
struct SpawnOrder {
    svanes::Vector2D position;
    UnitType type;

    /**
     * Encodes the spawn order for delivery to the server.
     *
     * @return The complete spawn request.
     */
    svanes::NetworkMessage Encode() const;

    /**
     * Reads a spawn request from a client.
     *
     * @param message The complete request.
     *
     * @return The order with its requested world position.
     *
     * @throws std::invalid_argument if the message is malformed, contains
     * another order type, or specifies an unknown unit type or nonfinite
     * position.
     */
    static SpawnOrder Decode(const svanes::NetworkMessage &message);
};

/**
 * Requests a unit from one of the client's production facilities.
 *
 * FIELDS:
 * - city is the facility's city index in scenario order.
 * - building is the type of facility that will produce the unit.
 * - type is the unit type to add to its queue.
 */
struct ProductionOrder {
    std::uint32_t city;
    BuildingType building;
    UnitType type;

    /**
     * Encodes the request to add a unit to a production queue.
     *
     * @return The production request for delivery to the server.
     */
    svanes::NetworkMessage Encode() const;

    /**
     * Reads the facility and unit type named by a production request.
     *
     * @param message The complete request received from the client.
     * @return The facility and unit type requested.
     * @throws std::invalid_argument if the request is malformed.
     */
    static ProductionOrder Decode(const svanes::NetworkMessage &message);
};

/**
 * Orders a unit to pursue an enemy.
 *
 * FIELDS:
 * - unit is the ID of the unit receiving the order.
 * - target is the ID of the enemy to pursue.
 */
struct PursueOrder {
    svanes::Entity unit;
    svanes::Entity target;

    /**
     * Encodes the pursuit order for delivery to the server.
     *
     * @return The request containing the pursuer and its target.
     */
    svanes::NetworkMessage Encode() const;

    /**
     * Reads and validates the layout of a pursuit request.
     *
     * @param message The complete request received from the client.
     *
     * @return The addressed unit and its target.
     *
     * @throws std::invalid_argument if the request is malformed or contains
     * another order type.
     */
    static PursueOrder Decode(const svanes::NetworkMessage &message);
};

/**
 * Selects an impact point for a nuclear silo.
 *
 * FIELDS:
 * - city is the city's index in scenario order.
 * - target is the requested impact point in world coordinates.
 * - Encode() builds the request sent to the server.
 * - Decode() reads a silo-target request received from a client.
 */
struct TargetSiloOrder {
    std::uint32_t city;
    svanes::Vector2D target;

    /**
     * Encodes the target selection for delivery to the server.
     *
     * @return The silo-target request.
     */
    svanes::NetworkMessage Encode() const;

    /**
     * Reads and validates a silo-target request.
     *
     * @param message The complete request received from a client.
     *
     * @return The city and impact point requested.
     *
     * @throws std::invalid_argument if the request is malformed, has the
     * wrong type, or contains trailing bytes.
     */
    static TargetSiloOrder Decode(const svanes::NetworkMessage &message);
};

/**
 * Describes a unit as it appears in the match state shared with clients.
 *
 * FIELDS:
 * - transform gives the unit's world position and heading.
 * - team identifies the team that owns the unit.
 * - type identifies the kind of unit at this position.
 * - current_health is the unit's remaining health in health points.
 * - morale is the unit's effective morale after modifiers, on a scale from
 *   0 to 100.
 * - carrier is the ship carrying the unit, or empty while it is on the map.
 *   Cargo shares its ship's transform.
 */
struct UnitState {
    svanes::Transform transform;
    std::uint32_t team;
    UnitType type;
    float current_health;
    float morale;
    std::optional<svanes::Entity> carrier;
};

/**
 * Describes territorial control as it is visible to players.
 *
 * FIELDS:
 * - columns gives the width in cells.
 * - rows gives the height in cells.
 * - cell_size is the side length of a cell in world units.
 * - origin is the upper-left corner of the grid in world coordinates.
 */
struct ControlGrid {
    std::uint32_t columns;
    std::uint32_t rows;
    std::uint32_t cell_size;
    svanes::Vector2D origin;
};

/**
 * Describes the result of comparing team territory values in one cell.
 *
 * FIELDS:
 * - team is the sole team with the highest positive value, if any.
 * - contested is true when teams tie for the highest positive value.
 * - operator== compares both the owner and contested status.
 */
struct TerritoryOwnership {
    std::optional<std::uint32_t> team;
    bool contested = false;

    bool operator==(const TerritoryOwnership &) const = default;
};

/**
 * Holds the state of a Marching Orders match.
 */
class Scenario {
public:
    /**
     * Creates a client view ready to receive the match state. Cities arrive
     * with the first snapshot.
     *
     * @param terrain The map used throughout the match.
     */
    explicit Scenario(const Terrain &terrain);

    /**
     * Creates an authoritative match in the server's physics world.
     *
     * @param terrain The map used throughout the match.
     * @param world The registry in which units live. It must outlive the
     * scenario.
     */
    Scenario(const Terrain &terrain, svanes::Registry &world,
             std::vector<City> cities);

    /**
     * Removes the scenario's simulated units from the physics world.
     */
    ~Scenario();

    /**
     * Provides the terrain on which orders and unit positions are interpreted.
     *
     * @return The map shared by all units in the match.
     */
    const Terrain &GetTerrain() const;

    /**
     * Provides the current unit roster.
     *
     * @return Unit states keyed by their server entity IDs.
     */
    const std::map<svanes::Entity, UnitState> &GetUnits() const;

    /**
     * Provides the current territorial control visible to players.
     *
     * @return The control grid for this match.
     */
    const ControlGrid &GetControl() const;

    /**
     * Provides the cities on the map and their current owners.
     *
     * @return The match's cities, in the same order on every peer.
     */
    const std::vector<City> &GetCities() const;

    /**
     * Provides each team's money.
     *
     * @return Money keyed by team ID, for teams that have been given a city.
     */
    const std::map<std::uint32_t, std::uint32_t> &GetMoney() const;

    /**
     * Provides the current ownership of every control cell.
     *
     * @return The ownership entries in row-major control grid order.
     */
    const std::vector<TerritoryOwnership> &GetTerritoryOwners() const;

    /**
     * Reads a team's territory value for a control cell.
     *
     * @param team The team whose value to read.
     * @param x The zero-based control column.
     * @param y The zero-based control row.
     * @return The team's accumulated territory value for the cell.
     *
     * @throws std::logic_error if called on a client scenario.
     * @throws std::out_of_range if the team or cell is absent.
     */
    float GetTerritoryValue(std::uint32_t team, std::uint32_t x,
                            std::uint32_t y) const;

    /**
     * Reads the ownership of one control cell.
     *
     * @param x The zero-based control column.
     * @param y The zero-based control row.
     * @return The cell's owner and contested status.
     *
     * @throws std::out_of_range if the cell lies outside the control grid.
     */
    TerritoryOwnership GetTerritoryOwner(std::uint32_t x,
                                         std::uint32_t y) const;

    /**
     * Provides the territory rule for a team's movement. A unit can move
     * within its current control cell and enter cells that its team owns.
     *
     * @param team The moving unit's team.
     * @return A test for transitions between terrain cells of this scenario.
     * The scenario must outlive the test.
     */
    TerrainCellEntry TerritoryEntryFor(std::uint32_t team) const;

    /**
     * Checks whether a position is supplied by a friendly city over land.
     *
     * @param team The team whose supply network to query.
     * @param position The position to check in world coordinates.
     * @return True if the position is on land in the team's uncontested
     * territory and its control cell is connected to a city owned by the team.
     *
     * @throws std::logic_error if called on a client scenario.
     */
    bool IsSupplied(std::uint32_t team, svanes::Vector2D position) const;

    /**
     * Gives a team the first unclaimed city and starts tracking the team's
     * territorial control and money.
     *
     * @param team The team receiving the city.
     *
     * @return True if the team received a city, or false if every city is
     * already claimed.
     *
     * @throws std::logic_error if called on a client scenario.
     */
    bool AssignStartingCity(std::uint32_t team);

    /**
     * Adds a unit to the server simulation.
     *
     * @param position Initial world position of the unit.
     * @param type The kind of unit to spawn.
     * @param team The team that owns the unit. Defaults to team 0.
     *
     * @return The server entity ID used to address the unit in orders.
     *
     * @throws std::invalid_argument if the unit type is unknown or the
     * position is nonfinite, outside the map, or on impassable terrain.
     * @throws std::logic_error if called on a client scenario.
     */
    svanes::Entity SpawnUnit(svanes::Vector2D position, UnitType type,
                             std::uint32_t team = 0);

    /**
     * Pays for a unit and adds it to the owning team's facility queue.
     *
     * @param order The facility and unit type requested.
     * @param team The team issuing and paying for the order.
     * @throws std::invalid_argument if the facility cannot produce the unit
     * for this team or the team cannot afford it.
     * @throws std::logic_error if called on a client scenario.
     */
    void QueueProduction(const ProductionOrder &order, std::uint32_t team);

    /**
     * Records a silo target and launches a stocked missile immediately.
     *
     * If the silo has no missile ready, it retains the target and launches
     * when production completes.
     *
     * @param order The city and requested impact point.
     * @param team The team issuing the order.
     *
     * @throws std::invalid_argument if the city is not owned by the team, has
     * no silo, or the target is outside the terrain.
     * @throws std::logic_error if called on a client scenario.
     */
    void TargetSilo(const TargetSiloOrder &order, std::uint32_t team);

    /**
     * Retrieves impact points produced since the previous call.
     *
     * The returned events are removed from the server queue.
     *
     * @return Impact positions in world coordinates.
     * @throws std::logic_error if called on a client scenario.
     */
    std::vector<svanes::Vector2D> TakeNuclearImpacts();

    /**
     * Reports whether a missile is in flight or a blast is still expanding.
     *
     * @return True while either kind of nuclear effect remains active.
     * @throws std::logic_error if called on a client scenario.
     */
    bool HasActiveNuclearMissilesOrBlasts() const;

    /**
     * Removes a unit from the server simulation and subsequent snapshots.
     *
     * @param id Server entity ID of the unit to remove.
     *
     * @throws std::logic_error if called on a client scenario.
     */
    void RemoveUnit(svanes::Entity id);

    /**
     * Issues a movement order to a unit in the server simulation.
     *
     * @param order The addressed unit and its requested destination.
     *
     * @return True if the unit exists and received the order.
     *
     * @throws std::invalid_argument if the unit exists and the destination
     * is nonfinite or outside the map.
     * @throws std::logic_error if called on a client scenario.
     */
    bool MoveUnit(const MoveOrder &order);

    /**
     * Assigns an enemy target to a unit in the server simulation.
     *
     * @param order The addressed unit and its target.
     *
     * @return True if the unit received the order, or false if it is missing.
     *
     * @throws std::invalid_argument if the pursuer is dead or its target is
     * missing, dead, on the same team, or a ship.
     * @throws std::logic_error if called on a client scenario.
     */
    bool PursueUnit(const PursueOrder &order);

    /**
     * Checks each living unit's movement against the terrain and updates its
     * position, path, and velocity.
     *
     * @return The server entity IDs of the units updated.
     * @throws std::logic_error if called on a client scenario.
     */
    std::vector<svanes::Entity> UpdateUnitMovement();

    /**
     * Advances match rules.
     *
     * @param delta_tics Elapsed simulation time for the match, in microseconds.
     *
     * @throws std::logic_error if called on a client scenario.
     */
    void Advance(svanes::TicCount delta_tics);

    /**
     * Encodes the client view of the match.
     *
     * @return A snapshot that a client can apply independently of earlier ones.
     *
     * @throws std::length_error if the unit count exceeds the wire format.
     */
    svanes::NetworkMessage MakeSnapshot() const;

    /**
     * Replaces a client's match state after validating the complete snapshot.
     *
     * @param message The snapshot received from the server.
     *
     * @throws std::invalid_argument if the snapshot does not describe a valid
     * match state for this map.
     * @throws std::logic_error if called on a server scenario.
     */
    void ApplySnapshot(std::span<const std::byte> message);

private:
    struct Simulation;

    /**
     * Provides the server's simulation state for an authoritative operation.
     *
     * @return The simulation that owns the match's physics entities.
     *
     * @throws std::logic_error if called on a client scenario.
     */
    Simulation &GetSimulation();

    /**
     * Provides read-only access to the authoritative simulation state.
     *
     * @return The server's movement, territory, and supply state.
     *
     * @throws std::logic_error if called on a client scenario.
     */
    const Simulation &GetSimulation() const;

    /**
     * Integrates the latest team influence into territory values and records
     * the resulting ownership of each cell.
     *
     * @param elapsed_tics The simulation time since the last territory update,
     * in microseconds.
     *
     * @throws std::logic_error if called on a client scenario.
     */
    void UpdateTerritory(svanes::TicCount elapsed_tics);

    /**
     * Rebuilds the supply network from owned cities and refreshes unit supply.
     *
     * @throws std::logic_error if called on a client scenario.
     */
    void UpdateSupply();

    /**
     * Gives each city to the team that owns the territory cell under it. A
     * city on an unowned or contested cell keeps its current owner.
     */
    void CaptureCities();

    /**
     * Advances each facility's queue and spawns finished units at the site.
     *
     * @param elapsed_tics The time to advance, in simulation microseconds.
     */
    void AdvanceProduction(svanes::TicCount elapsed_tics);

    /**
     * Creates a missile flight from a stocked silo if a target is pending.
     *
     * @param silo The silo that owns the stockpile and target.
     * @param city The city containing the silo.
     */
    void LaunchNuclearMissile(Building &silo, const City &city);

    /**
     * Moves in-flight missiles and starts a blast when one reaches its target.
     *
     * @param elapsed_tics The simulation time to advance.
     */
    void AdvanceNuclearMissiles(svanes::TicCount elapsed_tics);

    /**
     * Expands active blasts and removes units reached by their radius.
     *
     * @param elapsed_tics The simulation time to advance.
     */
    void AdvanceNuclearBlasts(svanes::TicCount elapsed_tics);

    // Terrain for the lifetime of the match.
    const Terrain &terrain;

    // Latest state of each unit, keyed by its server entity ID.
    std::map<svanes::Entity, UnitState> units;

    // Territorial control as reported to clients.
    ControlGrid control;

    // Ownership and contested status of control cells in row-major order.
    std::vector<TerritoryOwnership> territory_owners;

    // City locations and current owners, in snapshot order.
    std::vector<City> cities;

    // Team balances and the server's income schedule.
    EconomySystem economy;

    // Simulation state owned by the authoritative peer.
    std::unique_ptr<Simulation> simulation;
};

} // namespace marching_orders
