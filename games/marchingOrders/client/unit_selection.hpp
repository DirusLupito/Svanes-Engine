#pragma once

#include <svanes/entity.hpp>
#include <svanes/geometry/rectangle_geometry.hpp>
#include <svanes/vector2d.hpp>

#include <cstdint>
#include <map>
#include <optional>

namespace svanes {
struct ClientFrameContext;
class Registry;
} // namespace svanes

namespace marching_orders {

class UnitImage;
struct UnitState;

/**
 * Manages selection gestures and highlights the selected unit.
 */
class UnitSelection {
public:
    /**
     * Creates the entities that display the selection box. Call once before
     * handling selection gestures.
     *
     * @param world The registry that will render the box.
     */
    void Initialize(svanes::Registry &world);

    /**
     * Clears the selection if the local player can no longer control the unit.
     *
     * @param world The registry containing the unit symbols.
     * @param units The current scenario roster.
     * @param images The symbols currently displayed on the map.
     * @param team The local player's team.
     */
    void Prune(svanes::Registry &world,
               const std::map<svanes::Entity, UnitState> &units,
               std::map<svanes::Entity, UnitImage> &images, std::uint32_t team);

    /**
     * Tracks a selection gesture and updates the selected unit on release.
     * A drag selects the first friendly unit whose center lies inside the box,
     * in ascending server entity ID order.
     *
     * @param context The input, camera, and registry for this frame.
     * @param units The current scenario roster.
     * @param images The symbols currently displayed on the map.
     * @param team The local player's team.
     * @param position The current pointer position in world coordinates.
     */
    void Update(const svanes::ClientFrameContext &context,
                const std::map<svanes::Entity, UnitState> &units,
                std::map<svanes::Entity, UnitImage> &images, std::uint32_t team,
                svanes::Vector2D position);

    /**
     * Retrieves the unit in the current selection.
     *
     * @return The selected server entity ID, or an empty optional if the
     * selection is empty.
     */
    std::optional<svanes::Entity> SelectedUnit() const;

private:
    /**
     * Replaces the selected unit and updates the affected highlights.
     *
     * @param world The registry containing the unit symbols.
     * @param images The symbols currently displayed on the map.
     * @param unit The unit to highlight, or an empty optional to clear it.
     */
    void SetSelectedUnit(svanes::Registry &world,
                         std::map<svanes::Entity, UnitImage> &images,
                         std::optional<svanes::Entity> unit);

    /**
     * Updates the fill and outline of the selection box.
     *
     * @param context The camera and registry for this frame.
     * @param bounds The selection box in world coordinates.
     * @param team The team that supplies the selection box colors.
     */
    void ShowBox(const svanes::ClientFrameContext &context,
                 svanes::Rectangle2D bounds, std::uint32_t team);

    /**
     * Tracks the left-button gesture from press to release.
     *
     * FIELDS:
     * - screen_start is the pointer position at the press, in screen pixels.
     * - world_start is the point on the map anchoring the selection box.
     * - dragging indicates whether the gesture has crossed the drag threshold.
     */
    struct SelectionDrag {
        svanes::Vector2D screen_start;
        svanes::Vector2D world_start;
        bool dragging = false;
    };

    // Server entity ID of the highlighted unit, if any.
    std::optional<svanes::Entity> selected_unit;

    // The current left-button selection gesture, if any.
    std::optional<SelectionDrag> selection_drag;

    // Entity that draws the translucent selection box interior.
    svanes::Entity box_fill{};

    // Entity that draws the selection box border.
    svanes::Entity box_outline{};
};

} // namespace marching_orders
