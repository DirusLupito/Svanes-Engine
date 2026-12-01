#pragma once

#include "../city.hpp"
#include "../unit.hpp"

#include <svanes/MenuUtilities/font_manager.hpp>
#include <svanes/entity.hpp>
#include <svanes/render/render_system.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace svanes {
struct ClientFrameContext;
class Registry;
} // namespace svanes

namespace marching_orders {

/**
 * Class for the shop menu used to spawn units from buildings.
 */
class BuildingMenu {
public:
    /**
     *  Handles user inputs to open and close the menu as well as user
     * inputs to select menu options.
     *
     * @param context The game context that the menu will use for input, menu
     * positioning, and spawining units.
     * @param cities List of cities used to reference building type,
     * allegieance, and location
     * @param team The team that the building will be spawning units for.
     * Players can only use their own controlled buildings
     * @param font The font used when rendering text on the menu.
     *
     * @return True while the menu is open, signaling that inputs should be for
     * menu actions.
     */
    bool Update(const svanes::ClientFrameContext &context,
                std::span<const City> cities, std::uint32_t team,
                svanes::FontHandle font);

    /**
     * Identifies the building whose production menu is open.
     *
     * @return The city index and building index, in that order, or std::nullopt
     * when the menu is closed.
     */
    std::optional<std::pair<std::size_t, std::size_t>> SelectedBuilding() const;

private:
    /**
     * Handles opening the menu when a user clicks a friendly building.
     *
     * @param context Context providing access to the world to draw the menu to.
     * @param city The city holding the building being accessed.
     * @param city_index The index of the city that holds the building being
     * accessed.
     * @param building_index The index of the building that is being accessed.
     * @param team The team that controls the building that is being accessed.
     * @param font The font used when rendering text on the menu.
     */
    void Open(const svanes::ClientFrameContext &context, const City &city,
              std::size_t city_index, std::size_t building_index,
              std::uint32_t team, svanes::FontHandle font);

    /**
     * Handles closing a menu when the user clicks off of it or uses the exit
     * button.
     *
     * @param world The world where the menu has been drawn.
     */
    void Close(svanes::Registry &world);

    /**
     * Layer containing the background shapes for the menu.
     *
     * FIELDS:
     * - entity: The entity ID for the shape
     * - geometry: The 2D shape to be rendered
     * - position: The position in the world where the shape will be located
     */
    struct ShapeLayer {
        svanes::Entity entity;
        svanes::Geometry2D geometry;
        svanes::Vector2D position;
    };

    /**
     * Layer containing text labels
     *
     * FIELDS:
     * - entity: The entity ID for the label
     * - position: The position in the world where the label will be located
     */
    struct LabelLayer {
        svanes::Entity entity;
        svanes::Vector2D position;
    };

    /**
     * A menu option for spawning a unit
     *
     * FIELDS:
     * - type: The type of the unit spawned by this option
     * - name: The name of the unit spawned by this option
     */
    struct Option {
        UnitType type;
        const char *name;
    };

    // The index of the city holding the building that is associated with the
    // menu.
    std::optional<std::size_t> city_index;

    // The index of the building that is associated with the menu
    std::size_t building_index = 0;

    // All options that are to be listed by the menu
    std::vector<Option> options;

    // All shapes that make up the menu
    std::vector<ShapeLayer> shapes;

    // All labels that are used in the menu
    std::vector<LabelLayer> labels;
};

} // namespace marching_orders
