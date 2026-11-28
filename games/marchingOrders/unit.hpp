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
     * @param speed Base travel speed in world units per second.
     * @param team The ID of the team that this unit belongs to.
     *
     * @throws std::invalid_argument if the position is nonfinite, outside the
     * map, or on water, or if the speed is nonfinite or nonpositive.
     */
    Unit(svanes::Registry &world, const Terrain &terrain,
         svanes::Vector2D position, float speed, std::uint32_t team = 0);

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
     * the map, or on water.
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
     * Returns the ID of the team that this unit belongs to.
     *
     * @return This unit's team ID.
     */
    std::uint32_t GetTeam() const;

private:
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

    // The base speed at which a unit will move towards its destination,
    // in world units per local tic.
    float speed;

    // The ID of the team that this unit belongs to.
    std::uint32_t team;
};

}
