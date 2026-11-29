#include "infantry.hpp"
#include "../client/unit_image.hpp"

#include <cmath>
#include <numbers>

namespace marching_orders {

UnitVisual CreateInfantryVisual(svanes::Color color) {
    constexpr svanes::Rectangle2D frame{.width = 12.0F, .height = 7.0F};
    constexpr float border = 1.0F;
    constexpr svanes::Rectangle2D interior{.width = frame.width - 2.0F * border,
                                           .height =
                                               frame.height - 2.0F * border};
    const svanes::Rectangle2D stripe{
        .width = std::hypot(interior.width, interior.height), .height = border};
    const float angle = std::atan2(interior.height, interior.width);

    // NATO Friendly Infantry symbol.
    const svanes::CompositeShape2D cross{
        {{.shape = stripe, .transform = {.rotation = angle}},
         {.shape = stripe, .transform = {.rotation = -angle}}}};
    return {.bounds = frame,
            .heading_offset = std::numbers::pi_v<float> / 2.0F,
            .layers = {{.color = {}, .geometry = frame},
                       {.color = color, .geometry = interior},
                       {.color = {}, .geometry = cross}}};
}

} // namespace marching_orders
