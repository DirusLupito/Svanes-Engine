#pragma once

#include "../scenario.hpp"

#include <optional>
#include <span>
#include <vector>

namespace svanes {
struct ClientFrameContext;
class Registry;
} // namespace svanes

namespace marching_orders {

/**
 * Assigns units to equally spaced points along a polyline, measured by its
 * world-space length. A single unit takes the midpoint.
 *
 * @param units The units to assign, in order from the first sample to the last.
 * @param samples Consecutive vertices of the line in world coordinates.
 *
 * @return One move order per unit in input order, or an empty vector if the
 * line has no length.
 */
std::vector<MoveOrder>
MakeLineMoveOrders(std::span<const svanes::Entity> units,
                   std::span<const svanes::Vector2D> samples);

/**
 * Tracks state for line move commands and shows a preview of the command.
 */
class LineMove {
public:
    /**
     * Creates the render entity for the line preview.
     *
     * @param world The registry that will render the preview.
     */
    void Initialize(svanes::Registry &world);

    /**
     * Samples the line during a drag and sends move orders on release.
     *
     * @param context The input, camera, registry, and network for this frame.
     * @param units The units currently selected for orders.
     * @param position The pointer position in world coordinates.
     *
     * @return The click position on release, or std::nullopt otherwise.
     */
    std::optional<svanes::Vector2D>
    Update(const svanes::ClientFrameContext &context,
           std::span<const svanes::Entity> units, svanes::Vector2D position);

private:
    /**
     * Updates the preview shape to show the sampled segments.
     *
     * @param context The camera and registry for this frame.
     */
    void ShowPreview(const svanes::ClientFrameContext &context);

    /**
     * Clears the sampled points, hides the preview, and resets drag tracking.
     *
     * @param world The registry containing the preview entity.
     */
    void Clear(svanes::Registry &world);

    // Pointer position in screen pixels when the right button was pressed.
    std::optional<svanes::Vector2D> screen_start;

    // Consecutive distinct world positions sampled for the line.
    std::vector<svanes::Vector2D> samples;

    // Whether the pointer has moved far enough to start drawing the line.
    bool drawing = false;

    // Render entity carrying the line's green rectangles during a drag.
    svanes::Entity preview{};
};

} // namespace marching_orders
