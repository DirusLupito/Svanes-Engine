#include "ship.hpp"
#include "../buildings/dockyard.hpp"
#include "../client/unit_image.hpp"

namespace marching_orders {

UnitVisual CreateShipVisual(svanes::Color color) {
    // Outer radius of the wheel, sized to fit inside the frame's interior.
    constexpr float kWheelRadius = 2.25F;
    auto visual = CreateUnitFrame(color);
    visual.layers.push_back(
        CreateUnitMarking(CreateShipWheel(kWheelRadius, true)));
    visual.layers.push_back(
        {.shape = {.color = color,
                   .geometry = CreateShipWheel(kWheelRadius, false)}});
    return visual;
}

} // namespace marching_orders
