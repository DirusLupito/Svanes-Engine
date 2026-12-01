#pragma once

#include "terrain.hpp"

#include <svanes/entity.hpp>
#include <svanes/timeline_system.hpp>
#include <svanes/vector2d.hpp>

#include <cstdint>
#include <optional>
#include <vector>

namespace svanes {
struct Collision2D;
class Registry;
} // namespace svanes

namespace marching_orders {

class Scenario;

// Distance in world units at which a unit holds its ordered position.
inline constexpr float kUnitMoveEpsilon = 0.5F;

// Radius of the inner circle used for teleport-based spacing, in world units.
inline constexpr float kUnitBodyRadius = 5.0F;

/**
 * Identifies the kind of unit on the map.
 *
 * MEMBERS:
 * - Infantry represents a unit of foot soldiers.
 * - Armor represents an armored unit.
 * - Recon represents a reconnaissance unit.
 * - FieldArtillery represents a field artillery unit.
 * - MechanizedInfantry represents infantry mounted in tracked vehicles.
 * - Commander represents a unit that boosts nearby friendly units' morale.
 * - NuclearMissile represents a missile built at a nuclear silo.
 * - Ship represents a transport ship built at a dockyard.
 * - Count is a sentinel value for the number of unit types. It is not a valid
 * unit type.
 */
enum class UnitType : std::uint8_t {
    Infantry,
    Armor,
    Recon,
    FieldArtillery,
    MechanizedInfantry,
    Commander,
    NuclearMissile,
    Ship,
    Count
};

/**
 * Identifies the behavior currently directing a unit.
 *
 * MEMBERS:
 * - Defending holds position and allows direct-fire units to engage enemies
 *   in range.
 * - Moving follows a move order and keeps its heading while firing.
 * - Pursuing follows the ordered enemy and engages it once in range.
 */
enum class UnitMode : std::uint8_t { Defending, Moving, Pursuing };

/**
 * Describes a unit type's movement, sight, combat, and territorial influence.
 * A unit type can override individual fields and use the defaults for the rest.
 *
 * FIELDS:
 * - base_speed is the travel speed on level ground, in world units per second.
 *   The default is 8.
 * - uphill_penalty is the slowdown factor per meter of rise per world unit.
 *   At the default of 0.005, a rise of 200 meters in one world unit halves
 *   the unit's speed.
 * - terrain is the kind of cell the unit can occupy. It defaults to land.
 *   Water units ignore territory, since influence spreads only over land.
 * - control_strength is the unit's influence at full health before distance
 *   falloff.
 *   The default is 1 unit of influence.
 * - control_radius is the maximum reach of a stamp, in world units. The
 *   default is 80.
 * - sight_radius is the distance the unit can see, in world units.
 * - max_health is the unit's starting and maximum health, in health points.
 * - attack_range is the maximum distance between attacker and target centers,
 *   in world units.
 * - attack_damage is the damage per hit in health points before morale
 *   modifies it.
 * - attack_speed is the attack rate in attacks per second before morale
 *   modifies it.
 * - production_time is the simulation time required to build the unit, in
 *   microseconds.
 */
struct UnitRules {
    float base_speed = 8.0F;
    float uphill_penalty = 0.005F;
    TerrainKind terrain = TerrainKind::Land;
    float control_strength = 1.0F;
    float control_radius = 80.0F;
    float sight_radius = 60.0F;
    float max_health = 100.0F;
    float attack_range = 20.0F;
    float attack_damage = 1.25F;
    float attack_speed = 4.0F;
    svanes::TicCount production_time = 12 * svanes::TicsPerSecond;
    std::uint32_t cost = 0;
};

/**
 * Provides the gameplay rules for a unit type.
 *
 * @param type The kind of unit to look up.
 *
 * @return The rules for the requested type.
 *
 * @throws std::invalid_argument if the type is unknown.
 */
const UnitRules &RulesFor(UnitType type);

/**
 * Reports whether a unit type uses direct combat behavior.
 *
 * @param type The kind of unit to check.
 * @return True if this type can engage targets using direct combat.
 */
bool SupportsDirectCombat(UnitType type);

/**
 * Represents a single unit on the map. The unit class provides base
 * functionality. Specific unit types will add their own specialized
 * functionality.
 */
class Unit {
public:
    /**
     * Creates the unit's entity in the game world and assigns its components.
     *
     * @param world The game world to create the unit in.
     * @param scenario The match supplying terrain and territory. It must
     * outlive the unit.
     * @param position The initial position that the unit will be created at.
     * @param type The kind of unit to create.
     * @param team The ID of the team that owns the unit. Defaults to team 0.
     *
     * @throws std::invalid_argument if the position is nonfinite, outside the
     * map, or on terrain the unit cannot enter, or if the type is unknown.
     */
    Unit(svanes::Registry &world, const Scenario &scenario,
         svanes::Vector2D position, UnitType type, std::uint32_t team = 0);

    /**
     * Orders the unit to move to a position and hold it. A unit blocked along
     * the way retains the destination and keeps trying to reach it.
     *
     * @param world The registry containing the unit's movement components.
     * @param position The destination in world coordinates.
     *
     * @throws std::invalid_argument if the destination is nonfinite or
     * outside the map.
     */
    void SetDestination(svanes::Registry &world, svanes::Vector2D position);

    /**
     * Orders the unit to pursue a specific enemy.
     *
     * @param world The registry containing both units.
     * @param target The enemy's entity ID.
     *
     * @throws std::invalid_argument if this unit is dead or the target is
     * missing, dead, on the same team, a ship, or aboard a ship.
     */
    void SetPursuit(svanes::Registry &world, svanes::Entity target);

    /**
     * Checks the unit's displacement and updates its route and velocity.
     *
     * @param world The game world containing the entity being updated.
     */
    void PhysicsUpdate(svanes::Registry &world);

    /**
     * Resolves contact between this unit and another unit. Spacing contact
     * contributes velocity to the next step. Body overlap separates positions.
     * Land and water units pass through each other.
     *
     * @param world The registry containing both units.
     * @param other The other unit in the collision pair.
     * @param contact The outer circle contact, with its normal pointing toward
     * this unit.
     * @param delta_tics The duration of a physics step in microseconds.
     */
    void ResolveCollision(svanes::Registry &world, Unit &other,
                          const svanes::Collision2D &contact,
                          svanes::TicCount delta_tics);

    /**
     * Runs the combat behavior for this unit's type after movement is resolved.
     *
     * @param world The registry containing the unit and potential targets.
     */
    void UpdateCombat(svanes::Registry &world);

    /**
     * Applies morale loss or recovery using the unit's elapsed time and clears
     * its combat flag for the next simulation step.
     *
     * @param world The registry containing this unit's timeline.
     */
    void UpdateMorale(svanes::Registry &world);

    /**
     * Updates the unit's supply status for morale calculations.
     *
     * @param value True if the unit has a supply connection.
     */
    void SetSupplied(bool value);

    /**
     * Returns the entity representing this unit.
     *
     * @return The entity representing this unit. I don't know what to tell ya.
     */
    svanes::Entity GetEntity() const;

    /**
     * Identifies the kind of unit on the map.
     *
     * @return This unit's type.
     */
    UnitType GetType() const;

    /**
     * Provides the gameplay rules for this unit.
     *
     * @return The rules shared by units of its type.
     */
    const UnitRules &GetRules() const;

    /**
     * Scales the unit's territorial influence according to its remaining
     * health.
     *
     * @return Influence contributed at the center of this unit's stamp.
     */
    float GetStrength() const;

    /**
     * Returns this unit's current hp points.
     *
     * @return This unit's current hp points
     */
    float GetCurrentHealth() const;

    /**
     * Computes the unit's effective morale from its base morale and those
     * factors that modify it.
     *
     * @param world The registry containing units and their positions.
     * @return The effective morale score clamped to the range from 0 to 100.
     */
    float GetMorale(const svanes::Registry &world) const;

    /**
     * Returns the ID of the team that this unit belongs to.
     *
     * @return This unit's team ID.
     */
    std::uint32_t GetTeam() const;

    /**
     * Takes the unit aboard a ship. It stops moving and fighting and its
     * orders are cleared until it disembarks.
     *
     * @param world The registry containing the unit.
     * @param ship The entity ID of the ship carrying the unit.
     */
    void Board(svanes::Registry &world, svanes::Entity ship);

    /**
     * Puts the unit back on the map from the ship carrying it. It holds the
     * position until it receives a new order.
     *
     * @param world The registry containing the unit.
     * @param position The landing point in world coordinates.
     *
     * @throws std::invalid_argument if the unit is not aboard a ship or the
     * unit cannot occupy the landing point.
     */
    void Disembark(svanes::Registry &world, svanes::Vector2D position);

    /**
     * Identifies the ship carrying this unit.
     *
     * @return The ship's entity ID, or empty while the unit is on the map.
     */
    std::optional<svanes::Entity> GetCarrier() const;

private:
    /**
     * Refreshes the route to the ordered position until the unit is within
     * the movement tolerance, then holds position.
     *
     * @param world The registry containing the unit's pose and timeline.
     */
    void UpdateMoveOrder(svanes::Registry &world);

    /**
     * Replans toward a destination using current terrain and territory.
     * Falls back to a terrain route when territory blocks the destination.
     *
     * @param world The registry containing the unit's pose and timeline.
     * @param destination The position to approach in world coordinates.
     */
    void ReplanPath(const svanes::Registry &world,
                    svanes::Vector2D destination);

    /**
     * Provides the territory restriction on this unit's movement.
     *
     * @return The team's territory test, or an empty test for water units.
     */
    TerrainCellEntry TerritoryEntry() const;

    /**
     * Changes unit move speed based on terrain conditions.
     *
     * @param world The registry containing the unit.
     */
    void UpdateVelocity(svanes::Registry &world);

    /**
     * Applies a body separation offset if terrain and territory allow it.
     *
     * @param world The registry containing the unit.
     * @param offset The positional correction in world units.
     */
    void ApplySeparation(svanes::Registry &world, svanes::Vector2D offset);

    /**
     * Acquires targets while moving or defending and follows an ordered
     * target while pursuing. Attacks the current target when in range.
     *
     * @param world The registry containing the unit and potential targets.
     */
    void UpdateDirectCombat(svanes::Registry &world);

    /**
     * Attempts to execute an attack against a target unit.
     *
     * @param world The registry containing the attacker and its target.
     * @param target The enemy's entity ID.
     */
    void Attack(svanes::Registry &world, svanes::Entity target);

    /**
     * Marks the unit dead, clears its orders, and stops its movement.
     *
     * @param world The registry containing the dying unit.
     */
    void HandleDeath(svanes::Registry &world);

    // Match supplying terrain and current territorial ownership.
    const Scenario &scenario;

    // Last accepted world position, before the current physics step.
    svanes::Vector2D previous_position;

    // Position to reach and hold outside of pursuit, in world coordinates.
    svanes::Vector2D hold_position;

    // The entity ID for this unit.
    svanes::Entity entity;

    // Remaining waypoints in reverse travel order, with the next point last.
    std::vector<svanes::Vector2D> path;

    // Next scheduled route refresh in tics on this unit's timeline.
    svanes::TicCount next_path_refresh = 0;

    // The behavior that directs the unit's movement and combat.
    UnitMode mode = UnitMode::Defending;

    // A nearby enemy selected for combat or the target of a pursuit order.
    std::optional<svanes::Entity> combat_target;

    // Heading to restore after facing a defense target, in radians.
    float defense_heading = 0.0F;

    // Earliest time for another attack, in tics on this unit's timeline.
    svanes::TicCount next_attack_tic = 0;

    // The type of this unit.
    UnitType type;

    // The gameplay rules shared by units of this type.
    const UnitRules &rules;

    // The ID of the team that this unit belongs to.
    std::uint32_t team;

    // Remaining health points. Zero marks a dead unit.
    float current_health;

    // Morale before commander and supply modifiers, on a scale from 0 to 100.
    float morale = 80.0F;

    // Whether the unit engaged or was engaged during this simulation step.
    bool in_combat = false;

    // Whether the unit's current position has a friendly supply connection.
    bool supplied = false;

    // The ship carrying this unit, or empty while the unit is on the map.
    std::optional<svanes::Entity> carrier;

    // Elapsed unit tics toward the recovery delay and next recovery tick.
    svanes::TicCount morale_recovery_tics = 0;
};

} // namespace marching_orders
