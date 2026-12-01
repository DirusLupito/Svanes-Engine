#pragma once

#include "../scenario.hpp"

#include <span>
#include <vector>

namespace marching_orders {

/**
 * Places individual move destinations on a clockwise square spiral centered
 * around the requested point.
 *
 * @param units The units to assign, in the order they fill the formation.
 * @param destination The formation center in world coordinates.
 *
 * @return One move order per unit in input order.
 */
std::vector<MoveOrder>
MakeFormationMoveOrders(std::span<const svanes::Entity> units,
                        svanes::Vector2D destination);

} // namespace marching_orders
