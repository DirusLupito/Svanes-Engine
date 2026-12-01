#include "nuclear_missile.hpp"
#include "../buildings/nuclear_silo.hpp"
#include "../client/unit_image.hpp"

namespace marching_orders {

UnitVisual CreateNuclearMissileVisual(svanes::Color color) {
    // Outer radius of the missile's circular frame in world units.
    constexpr float kFrameRadius = 6.0F;
    return {
        .bounds = {.width = 2.0F * kFrameRadius, .height = 2.0F * kFrameRadius},
        .heading_offset = 0.0F,
        .layers = {CreateUnitMarking(svanes::Circle2D{.radius = kFrameRadius}),
                   {.shape = {.color = color,
                              .geometry = svanes::Circle2D{.radius = 5.0F}}},
                   CreateUnitMarking(CreateNuclearTrefoil(3.75F, false))}};
}

} // namespace marching_orders
