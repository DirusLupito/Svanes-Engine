#include "mechanized_infantry.hpp"
#include "../client/unit_image.hpp"
#include "armor.hpp"
#include "infantry.hpp"

namespace marching_orders {

UnitVisual CreateMechanizedInfantryVisual(svanes::Color color) {
    auto visual = CreateArmorVisual(color);
    // The cross goes on last so both diagonals continue through the track.
    visual.layers.push_back({.color = {}, .geometry = CreateInfantryCross()});
    return visual;
}

} // namespace marching_orders
