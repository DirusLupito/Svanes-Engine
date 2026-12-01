#include "nuclear_silo.hpp"

#include <cmath>
#include <cstddef>
#include <numbers>

namespace marching_orders {

svanes::CompositeShape2D CreateNuclearTrefoil(float radius, bool outline) {
    // Angular subdivisions along each blade's inner and outer arcs.
    constexpr std::size_t kBladeSegments = 6;
    constexpr float pi = std::numbers::pi_v<float>;
    const float inner = radius * (outline ? 0.37F : 0.46F);
    const float outer = radius * (outline ? 1.09F : 1.0F);
    const float half_sweep = pi * (outline ? 0.2F : 1.0F / 6.0F);
    const float angle_step = 2.0F * half_sweep / kBladeSegments;
    const auto point_on_arc = [](float distance, float angle) {
        return svanes::Vector2D{distance * std::cos(angle),
                                distance * std::sin(angle)};
    };

    svanes::CompositeShape2D trefoil;
    trefoil.parts.reserve(1 + 3 * 2 * kBladeSegments);
    trefoil.parts.push_back(
        {.shape =
             svanes::Circle2D{.radius = radius * (outline ? 0.27F : 0.20F)}});
    for (std::size_t blade = 0; blade < 3; ++blade) {
        const float center = -pi * 0.5F + blade * (2.0F * pi / 3.0F);
        const float start = center - half_sweep;
        for (std::size_t segment = 0; segment < kBladeSegments; ++segment) {
            const float a = start + segment * angle_step;
            const float b = start + (segment + 1) * angle_step;
            const auto inner_a = point_on_arc(inner, a);
            const auto inner_b = point_on_arc(inner, b);
            const auto outer_a = point_on_arc(outer, a);
            const auto outer_b = point_on_arc(outer, b);

            // Each pair of arc samples forms a strip split into two triangles.
            trefoil.parts.push_back(
                {.shape = svanes::Triangle2D{
                     .vertices = {inner_a, outer_a, outer_b}}});
            trefoil.parts.push_back(
                {.shape = svanes::Triangle2D{
                     .vertices = {inner_a, outer_b, inner_b}}});
        }
    }
    return trefoil;
}

} // namespace marching_orders
