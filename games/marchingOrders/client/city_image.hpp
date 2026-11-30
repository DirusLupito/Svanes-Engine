#pragma once

#include <svanes/entity.hpp>
#include <svanes/vector2d.hpp>

#include <cstdint>
#include <optional>

namespace svanes {
class Registry;
}

namespace marching_orders {

/**
 * Displays a city marker in the client's map view.
 */
class CityImage {
public:
    /**
     * Creates an unclaimed city marker in the client's registry.
     *
     * @param world The registry that holds the marker's render entities.
     * @param position The city's position in world coordinates.
     */
    CityImage(svanes::Registry &world, svanes::Vector2D position);

    /**
     * Updates the marker's appearance to reflect the city's owner.
     *
     * @param world The registry containing the marker.
     * @param owner The owning team's ID, or empty while the city is unclaimed.
     */
    void SetOwner(svanes::Registry &world,
                  std::optional<std::uint32_t> owner) const;

private:
    // The render entity whose fill color shows ownership.
    svanes::Entity fill;
};

} // namespace marching_orders
