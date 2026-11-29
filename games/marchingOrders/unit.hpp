#pragma once

#include <svanes/entity.hpp>
#include <svanes/vector2d.hpp>

#include <cstdint>
#include <optional>

namespace svanes {
class Registry;
}

namespace marching_orders {

class Terrain;

/**
 * Identifies the kind of unit on the map.
 *
 * MEMBERS:
 * - Infantry represents a unit of foot soldiers.
 * - Count is a sentinel value for the number of unit types. It is not a valid
 * unit type.
 */
enum class UnitType : std::uint8_t { Infantry, Count };

/**
 * Describes how a unit moves and contributes to territorial control.
 *
 * FIELDS:
 * - base_speed is the travel speed on level ground in world units per second.
 * - uphill_penalty is the slowdown factor per meter of rise per world unit.
 * - can_cross_water indicates whether the unit can occupy water cells.
 * - control_strength is the influence added at the center of a stamp.
 * - control_radius is the maximum reach of a stamp in world units.
 */
struct UnitRules {
    float base_speed;
    float uphill_penalty;
    bool can_cross_water;
    float control_strength;
    float control_radius;
};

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
     * @param terrain The terrain map of the game level the unit is in.
     * It must outlive the unit.
     * @param position The initial position that the unit will be created at.
     * @param type The kind of unit to create.
     * @param team The ID of the team that this unit belongs to.
     *
     * @throws std::invalid_argument if the position is nonfinite, outside the
     * map, or on terrain the unit cannot enter, or if the type is unknown.
     */
    Unit(svanes::Registry &world, const Terrain &terrain,
         svanes::Vector2D position, UnitType type, std::uint32_t team = 0);

    /**
     * Helper that updates a given unit's destination. Units with a
     * destination will move towards it.
     *
     * @param world The game world containing the entity to have its
     * destination set.
     * @param position The position in the game world that is to be set as
     * the destination.
     *
     * @throws std::invalid_argument if the destination is nonfinite, outside
     * the map, or on terrain the unit cannot enter.
     */
    void SetDestination(svanes::Registry &world, svanes::Vector2D position);

    /**
     * Handler for updating a unit's state each physics step.
     *
     * @param world The game world containing the entity being updated.
     */
    void PhysicsUpdate(svanes::Registry &world);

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
     * Returns the ID of the team that this unit belongs to.
     *
     * @return This unit's team ID.
     */
    std::uint32_t GetTeam() const;

private:
    /**
     * Checks whether the unit can occupy a terrain cell.
     *
     * @param column The cell's column in the terrain grid.
     * @param row The cell's row in the terrain grid.
     *
     * @return True if the unit can enter the cell.
     *
     * @throws std::out_of_range if a queried cell lies outside the map.
     */
    bool CanOccupy(std::int32_t column, std::int32_t row) const;

    /**
     * Changes unit move speed based on terrain conditions.
     *
     * @param world The registry containing the unit.
     */
    void UpdateVelocity(svanes::Registry &world);

    // Terrain map for calculating movement speed and checking traversability.
    const Terrain &terrain;

    // Last accepted world position, before the current physics step.
    svanes::Vector2D previous_position;

    // The entity ID for this unit.
    svanes::Entity entity;

    // This unit's destination for movement.
    std::optional<svanes::Vector2D> destination;

    // The type of this unit.
    UnitType type;

    // The movement and control rules for this unit.
    const UnitRules &rules;

    // The ID of the team that this unit belongs to.
    std::uint32_t team;
};

} // namespace marching_orders
