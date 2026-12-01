#include "move_formation.hpp"

#include <array>
#include <cmath>
#include <cstddef>

namespace marching_orders {

// Horizontal spacing between adjacent formation slots in world units.
constexpr float kFormationColumnSpacing = 16.0F;

// Vertical spacing between adjacent formation slots in world units.
constexpr float kFormationRowSpacing = 16.0F;

// Clockwise steps between adjacent slots, starting to the right.
constexpr std::array<svanes::Vector2D, 4> kFormationSteps{{
    {kFormationColumnSpacing, 0.0F},
    {0.0F, kFormationRowSpacing},
    {-kFormationColumnSpacing, 0.0F},
    {0.0F, -kFormationRowSpacing},
}};

std::vector<MoveOrder>
MakeFormationMoveOrders(std::span<const svanes::Entity> units,
                        svanes::Vector2D destination) {
    if (units.empty()) {
        return {};
    }

    const auto columns = static_cast<std::size_t>(
        std::ceil(std::sqrt(static_cast<double>(units.size()))));
    const auto rows = (units.size() - 1) / columns + 1;

    // An even axis has one extra slot in the positive direction, so start
    // half a slot earlier to center the occupied rows and columns.
    const svanes::Vector2D origin{
        destination.x -
            (columns % 2 == 0 ? kFormationColumnSpacing * 0.5F : 0.0F),
        destination.y - (rows % 2 == 0 ? kFormationRowSpacing * 0.5F : 0.0F)};

    std::vector<MoveOrder> orders;
    orders.reserve(units.size());
    svanes::Vector2D offset{};
    std::size_t direction = 0;
    std::size_t leg_length = 1;
    std::size_t steps_remaining = leg_length;
    for (const auto unit : units) {
        orders.push_back({.unit = unit, .destination = origin + offset});
        offset += kFormationSteps[direction];
        if (--steps_remaining == 0) {
            direction = (direction + 1) % kFormationSteps.size();
            // Two legs at each length fill the next row and column.
            if (direction % 2 == 0) {
                ++leg_length;
            }
            steps_remaining = leg_length;
        }
    }
    return orders;
}

} // namespace marching_orders
