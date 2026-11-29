#include "field_artillery.hpp"
#include "../client/unit_image.hpp"

namespace marching_orders {

UnitVisual CreateFieldArtilleryVisual(svanes::Color color) {
    auto visual = CreateUnitFrame(color);
    visual.layers.push_back(
        {.color = {}, .geometry = svanes::Circle2D{.radius = 1.25F}});
    return visual;
}

} // namespace marching_orders
