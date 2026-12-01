#pragma once

#include "../building.hpp"

#include <svanes/entity.hpp>

#include <cstdint>
#include <optional>

namespace svanes {
class Registry;
}

namespace marching_orders {

/**
 * Displays a building icon at a building's map location.
 */
class BuildingImage {
public:
    /**
     * Creates an unclaimed building icon at its map location.
     *
     * @param world The registry that holds the icon's render entities.
     * @param building The building whose type and location determine the
     * icon.
     * @param city_position The associated city's center in world coordinates.
     */
    BuildingImage(svanes::Registry &world, const Building &building,
                  svanes::Vector2D city_position);

    /**
     * Colors the icon for the team that holds the associated city.
     *
     * @param world The registry containing the icon.
     * @param owner The city's owner, or empty while it is unclaimed.
     */
    void SetOwner(svanes::Registry &world,
                  std::optional<std::uint32_t> owner) const;

    /**
     * Changes the icon's outline to reflect its selection state.
     *
     * @param world The registry containing the icon.
     * @param selected Whether the building is selected.
     */
    void SetSelected(svanes::Registry &world, bool selected) const;

private:
    // The render entity whose color shows whether the building is selected.
    svanes::Entity outline;

    // The render entity whose color shows the icon's owner.
    svanes::Entity fill;
};

} // namespace marching_orders
