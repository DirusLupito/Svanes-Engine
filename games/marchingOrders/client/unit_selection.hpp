#pragma once

#include <svanes/entity.hpp>
#include <svanes/geometry/rectangle_geometry.hpp>
#include <svanes/timeline_system.hpp>
#include <svanes/vector2d.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace svanes {
struct ClientFrameContext;
class Registry;
} // namespace svanes

namespace marching_orders {

// Maximum time between presses in double-tap selection shortcuts.
inline constexpr svanes::TicCount kDoubleTapWindow =
    3 * svanes::TicsPerSecond / 10;

class UnitImage;
struct UnitState;

/**
 * Decides whether the local player can select and order a unit.
 *
 * @param unit The unit's current state.
 * @param team The local player's team.
 * @return True for the team's units, other than missiles and units aboard
 * ships.
 */
bool CanSelectUnit(const UnitState &unit, std::uint32_t team);

/**
 * Manages selection gestures and highlights selected units.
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
     * Removes units from the selection when the local player can no longer
     * control them.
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
     * Tracks a selection gesture and updates the selection on release.
     * A drag selects friendly units whose centers lie inside the box.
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
     * Selects friendly units whose centers are inside the camera viewport.
     *
     * @param context The camera and registry for the current frame.
     * @param units The current scenario roster.
     * @param images The symbols used to display the selection.
     * @param team The local player's team.
     * @param match_selected_types Whether to select only types in the current
     * selection.
     */
    void SelectInView(const svanes::ClientFrameContext &context,
                      const std::map<svanes::Entity, UnitState> &units,
                      std::map<svanes::Entity, UnitImage> &images,
                      std::uint32_t team, bool match_selected_types);

    /**
     * Retrieves the units in the current selection.
     *
     * @return The server entity IDs in ascending order. The span is valid
     * until the selection changes or is destroyed.
     */
    std::span<const svanes::Entity> SelectedUnits() const;
    /**
     * Replaces the selection and updates the affected highlights.
     *
     * @param world The registry containing the unit symbols.
     * @param images The symbols currently displayed on the map.
     * @param units The units to highlight, in ascending server entity ID order.
     */
    void SetSelectedUnits(svanes::Registry &world,
                          std::map<svanes::Entity, UnitImage> &images,
                          std::vector<svanes::Entity> units);

private:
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

    // Server entity IDs of the highlighted units, in ascending order.
    std::vector<svanes::Entity> selected_units;

    // The current left-button selection gesture, if any.
    std::optional<SelectionDrag> selection_drag;

    // Entity that draws the translucent selection box interior.
    svanes::Entity box_fill{};

    // Entity that draws the selection box border.
    svanes::Entity box_outline{};
};

} // namespace marching_orders
