#include "barracks.hpp"

#include <numbers>

namespace marching_orders {

svanes::CompositeShape2D CreateBarracksShape(bool outline) {
    const svanes::Rectangle2D stroke{.width = outline ? 10.5F : 8.5F,
                                     .height = outline ? 4.0F : 2.0F};
    constexpr float angle = std::numbers::pi_v<float> / 4.0F;
    return {{{.shape = stroke, .transform = {.rotation = angle}},
             {.shape = stroke, .transform = {.rotation = -angle}}}};
}

} // namespace marching_orders
