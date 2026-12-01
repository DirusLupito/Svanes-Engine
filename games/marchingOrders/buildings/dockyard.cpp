#include "dockyard.hpp"

#include <cmath>
#include <cstddef>
#include <numbers>

namespace marching_orders {

svanes::CompositeShape2D CreateShipWheel(float radius, bool outline) {
    if (outline) {
        return {{{.shape = svanes::Circle2D{.radius = radius}}}};
    }

    // Number of slices the wheel is divided into.
    constexpr std::size_t kSlices = 8;

    // Triangles approximating the outer arc of each slice.
    constexpr std::size_t kArcSegments = 3;
    constexpr float pi = std::numbers::pi_v<float>;
    constexpr float half_sweep = pi / kSlices;
    const float inner = radius * 0.8F;
    const float half_gap = radius * 0.08F;
    const float apex_distance = half_gap / std::sin(half_sweep);
    const float trimmed_sweep = half_sweep - std::asin(half_gap / inner);
    const auto point_at = [](float distance, float angle) {
        return svanes::Vector2D{distance * std::cos(angle),
                                distance * std::sin(angle)};
    };

    svanes::CompositeShape2D wheel;
    wheel.parts.reserve(kSlices * kArcSegments);
    for (std::size_t slice = 0; slice < kSlices; ++slice) {
        const float center = (2.0F * slice + 1.0F) * half_sweep;
        const auto apex = point_at(apex_distance, center);
        const float start = center - trimmed_sweep;
        const float step = 2.0F * trimmed_sweep / kArcSegments;

        // Each slice keeps its straight edges half a gap from the line
        // dividing it from its neighbor, so the gaps stay even in width.
        for (std::size_t segment = 0; segment < kArcSegments; ++segment) {
            wheel.parts.push_back(
                {.shape = svanes::Triangle2D{
                     .vertices = {
                         apex, point_at(inner, start + segment * step),
                         point_at(inner, start + (segment + 1) * step)}}});
        }
    }
    return wheel;
}

} // namespace marching_orders
