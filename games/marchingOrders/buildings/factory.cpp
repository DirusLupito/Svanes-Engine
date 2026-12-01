#include "factory.hpp"

namespace marching_orders {

svanes::CompositeShape2D CreateFactoryShape(bool outline) {
    constexpr float half_length = 2.5F;
    const float radius = outline ? 3.5F : 2.5F;
    const svanes::Circle2D end{.radius = radius};
    const svanes::Rectangle2D middle{.width = 2.0F * half_length,
                                     .height = 2.0F * radius};
    return {{{.shape = end, .transform = {.x = -half_length}},
             {.shape = end, .transform = {.x = half_length}},
             {.shape = middle}}};
}

} // namespace marching_orders
