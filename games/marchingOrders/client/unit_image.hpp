#pragma once

#include "../unit.hpp"

#include <svanes/entity.hpp>
#include <svanes/render/render_system.hpp>
#include <svanes/vector2d.hpp>

#include <array>
#include <optional>
#include <vector>

namespace svanes {
class Registry;
struct Transform;
} // namespace svanes

namespace marching_orders {

/**
 * Describes a unit's symbol on the map.
 *
 * FIELDS:
 * - bounds is the clickable rectangle centered on the unit, in world units.
 * - heading_offset is the rotation in radians from the unit's heading to
 *   the symbol's orientation.
 * - layers contains the shapes in drawing order, from back to front.
 */
struct UnitVisual {
    /**
     * Describes one layer of the symbol and how it appears when selected.
     *
     * FIELDS:
     * - shape defines the geometry, blend mode, and unselected color.
     * - selected_color overrides the shape's color while selected, if set.
     */
    struct Layer {
        svanes::SolidShape shape;
        std::optional<svanes::Color> selected_color;
    };

    svanes::Rectangle2D bounds;
    float heading_offset;
    std::vector<Layer> layers;
};

UnitVisual CreateUnitVisual(UnitType type, svanes::Color color);

/**
 * Builds the team-colored frame shared by friendly unit symbols.
 *
 * @param color The team's color inside the frame.
 *
 * @return The frame ready for the unit's symbol to be drawn over it.
 */
UnitVisual CreateUnitFrame(svanes::Color color);

/**
 * Builds a symbol layer using the marking colors.
 *
 * @param geometry The shape of the marking in symbol-local coordinates.
 * @return The layer ready to add to a unit visual.
 */
UnitVisual::Layer CreateUnitMarking(svanes::Geometry2D geometry);

/**
 * Builds a diagonal across the inside of a unit frame.
 *
 * @return A stripe from the lower-left corner to the upper-right corner.
 */
svanes::GeometryPart2D CreateUnitDiagonal();

/**
 * Scales a shape about its local origin.
 *
 * @param geometry The shape to scale.
 * @param scale The factor applied to positions and sizes.
 * @return The scaled shape.
 */
svanes::Geometry2D ScaleGeometry(const svanes::Geometry2D &geometry,
                                 float scale);

/**
 * Represents a unit on the client's map.
 */
class UnitImage {
public:
    /**
     * Creates the unit's unselected map symbol and status bars in the
     * client's world.
     *
     * @param world The registry that holds the symbol.
     * @param type The kind of unit shown on the map.
     * @param color The team's color inside the symbol.
     * @param cargo Whether the unit is aboard a ship. Cargo is drawn
     * smaller, over its ship, without status bars.
     *
     * @throws std::invalid_argument if the type is unknown.
     */
    UnitImage(svanes::Registry &world, UnitType type, svanes::Color color,
              bool cargo = false);

    /**
     * Positions the image according to the unit's pose.
     *
     * @param world The registry containing the symbol.
     * @param pose The unit's position and heading in world coordinates.
     */
    void SetPose(svanes::Registry &world, const svanes::Transform &pose);

    /**
     * Applies the symbol's appearance for the given selection state.
     *
     * @param world The registry containing the symbol.
     * @param selected Whether the unit is selected.
     */
    void SetSelected(svanes::Registry &world, bool selected);

    /**
     * Updates unit health and morale bars according to the unit's current
     * state.
     *
     * @param world The registry containing the unit
     * @param health_fraction The unit's current health / maximum health
     * @param morale_fraction The unit's current morale / maximum morale
     */
    void SetBars(svanes::Registry &world, float health_fraction,
                 float morale_fraction);

    /**
     * Tests whether a point falls on the displayed unit.
     *
     * @param world The registry containing the symbol.
     * @param position The point in world coordinates.
     * @return True if the point lies inside or on the edge of the icon.
     */
    bool Contains(const svanes::Registry &world,
                  svanes::Vector2D position) const;

    /**
     * Removes the unit's symbol from the map.
     *
     * @param world The registry containing the symbol.
     */
    void Remove(svanes::Registry &world) const;

private:
    /**
     * Stores both colors for a layer whose appearance depends on selection.
     *
     * FIELDS:
     * - entity identifies the rendered layer in the registry.
     * - unselected is the layer's color when the unit is unselected.
     * - selected is the layer's color when the unit is selected.
     */
    struct LayerColors {
        svanes::Entity entity;
        svanes::Color unselected;
        svanes::Color selected;
    };

    // The symbol's clickable rectangle in local coordinates.
    svanes::Rectangle2D bounds;

    // The symbol's rotation relative to the unit's heading, in radians.
    float heading_offset;

    // The entities that draw the symbol's layers.
    std::vector<svanes::Entity> parts;

    // Colors for the symbol layers that change with selection.
    std::vector<LayerColors> selection_colors;

    // The commander star entity, when this symbol has one.
    std::optional<svanes::Entity> commander_star;

    // Background for health bars, to show empty space in bar
    std::array<svanes::Entity, 2> bar_backgrounds{};

    // The bars representing current health and morale
    std::array<svanes::Entity, 2> bars{};
};

} // namespace marching_orders
