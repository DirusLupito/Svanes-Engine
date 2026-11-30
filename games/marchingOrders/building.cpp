#include "building.hpp"

namespace marching_orders {

svanes::Vector2D Building::WorldPosition(svanes::Vector2D city_position) const {
    return city_position + offset;
}

} // namespace marching_orders
