#pragma once

#include <svanes/vector2d.hpp>

#include <cstdint>

namespace marching_orders {

/**
 * Identifies the kind of building.
 *
 * MEMBERS:
 * - Barracks is an infantry making facility.
 * - Factory is a tank making facility.
 */
enum class BuildingType : std::uint8_t { Barracks, Factory };

/**
 * Describes a building placed on the map.
 *
 * FIELDS:
 * - type identifies the kind of building.
 * - offset is the building's displacement from its city in world units.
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

    BuildingType type;
    svanes::Vector2D offset;
};

} // namespace marching_orders
