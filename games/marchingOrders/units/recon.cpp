#include "recon.hpp"
#include "../client/unit_image.hpp"

namespace marching_orders {

UnitVisual CreateReconVisual(svanes::Color color) {
    auto visual = CreateUnitFrame(color);
    visual.layers.push_back(
        {.color = {},
         .geometry = svanes::CompositeShape2D{{CreateUnitDiagonal()}}});
    return visual;
}

} // namespace marching_orders
