#include "infantry.hpp"
#include "../client/unit_image.hpp"

namespace marching_orders {

svanes::CompositeShape2D CreateInfantryCross() {
    const auto rising = CreateUnitDiagonal();
    auto falling = rising;
    falling.transform.rotation = -rising.transform.rotation;
    return {{falling, rising}};
}

UnitVisual CreateInfantryVisual(svanes::Color color) {
    // NATO Friendly Infantry symbol.
    auto visual = CreateUnitFrame(color);
    visual.layers.push_back({.color = {}, .geometry = CreateInfantryCross()});
    return visual;
}

} // namespace marching_orders
