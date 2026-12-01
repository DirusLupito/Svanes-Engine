#pragma once

#include "unit.hpp"

#include <svanes/vector2d.hpp>

#include <cstdint>
#include <deque>
#include <optional>
#include <span>

namespace marching_orders {

/**
 * Identifies the kind of building.
 *
 * MEMBERS:
 * - Barracks is an infantry making facility.
 * - Factory is a tank making facility.
 * - NuclearSilo produces nuclear missiles.
 * - Dockyard produces ships. It sits in the sea at a per-city offset.
 */
enum class BuildingType : std::uint8_t {
    Barracks,
    Factory,
    NuclearSilo,
    Dockyard
};

/**
 * Describes a building placed on the map.
 *
 * FIELDS:
 * - type identifies the kind of building.
 * - offset is the building's displacement from its city in world units.
 * - production_queue lists units in order, with the active job first.
 * - production_remaining is the time left on the active job in simulation
 *   microseconds. It is zero while the facility is idle.
 * - missile_stockpile is the number of completed missiles not yet launched.
 * - missile_target is the next requested impact point, retained until a
 *   missile is available.
 * - WorldPosition() locates the building relative to the city's center.
 */
struct Building {
    /**
     * Locates the building on the map.
     *
     * @param city_position The city's center in world coordinates.
     * @return The building's position in world coordinates.
     */
    svanes::Vector2D WorldPosition(svanes::Vector2D city_position) const;

    /**
     * Lists the units this type of building can produce.
     *
     * @return The supported unit types in production menu order.
     */
    std::span<const UnitType> ProductionTypes() const;

    /**
     * Reports how much of the active job has finished.
     *
     * @return The elapsed fraction of the job, or empty while idle.
     */
    std::optional<float> ProductionProgress() const;

    BuildingType type;
    svanes::Vector2D offset;
    std::deque<UnitType> production_queue;
    svanes::TicCount production_remaining = 0;
    std::uint32_t missile_stockpile = 0;
    std::optional<svanes::Vector2D> missile_target;
};

/**
 * Creates a facility at its standard offset from a city center.
 *
 * @param type The kind of facility to place.
 *
 * @return The building with an empty production queue.
 * @throws std::invalid_argument if the building type is unknown or is a
 * dockyard, whose offset depends on the city's surroundings.
 */
Building MakeCityBuilding(BuildingType type);

} // namespace marching_orders
