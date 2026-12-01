#pragma once

#include "../building.hpp"

#include <svanes/entity.hpp>

#include <cstdint>
#include <optional>

namespace svanes {
struct CompositeShape2D;
class Registry;
} // namespace svanes

namespace marching_orders {

/**
 * Builds one layer of a building marker for drawing or hit testing.
 *
 * @param type The kind of building to display.
 * @param outline Whether to build the larger silhouette behind the fill.
 *
 * @return The layer centered at the marker's local origin, in world units.
 * @throws std::invalid_argument if the type is unknown.
 */
svanes::CompositeShape2D CreateBuildingShape(BuildingType type, bool outline);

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

    /**
     * Fills the facility's production bar for its current job.
     *
     * @param world The registry containing the bar.
     * @param progress The completed fraction, or empty to hide the bar.
     */
    void SetProductionProgress(svanes::Registry &world,
                               std::optional<float> progress) const;

private:
    // The render entity whose color shows whether the building is selected.
    svanes::Entity outline;

    // The render entity whose color shows the icon's owner.
    svanes::Entity fill;

    // The unfilled background of the production bar.
    svanes::Entity production_track;

    // The portion of the bar showing completed production.
    svanes::Entity production_fill;
};

} // namespace marching_orders
