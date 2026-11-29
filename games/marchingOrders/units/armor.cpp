#include "armor.hpp"
#include "../client/unit_image.hpp"

namespace marching_orders {

/**
 * Builds one layer of the armor track from a rectangle with round ends.
 *
 * @param radius The radius of the round ends, in world units.
 *
 * @return The filled track shape centered in the frame.
 */
static svanes::CompositeShape2D CreateTrack(float radius) {
    constexpr float half_length = 2.25F;
    const svanes::Rectangle2D middle{.width = 2.0F * half_length,
                                     .height = 2.0F * radius};
    const svanes::Circle2D end{.radius = radius};
    return {{{.shape = middle},
             {.shape = end, .transform = {.x = -half_length}},
             {.shape = end, .transform = {.x = half_length}}}};
}

UnitVisual CreateArmorVisual(svanes::Color color) {
    auto visual = CreateUnitFrame(color);
    // The smaller track leaves a black outline around the team color.
    visual.layers.push_back({.color = {}, .geometry = CreateTrack(1.75F)});
    visual.layers.push_back({.color = color, .geometry = CreateTrack(1.0F)});
    return visual;
}

} // namespace marching_orders
