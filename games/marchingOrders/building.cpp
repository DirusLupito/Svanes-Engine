#include "building.hpp"

#include <array>
#include <stdexcept>

namespace marching_orders {

svanes::Vector2D Building::WorldPosition(svanes::Vector2D city_position) const {
    return city_position + offset;
}

std::span<const UnitType> Building::ProductionTypes() const {
    // Unit types produced at a barracks.
    static constexpr std::array barracks{UnitType::Infantry, UnitType::Recon,
                                         UnitType::Commander};

    // Unit types produced at a factory.
    static constexpr std::array factory{UnitType::Armor,
                                        UnitType::MechanizedInfantry};

    switch (type) {
    case BuildingType::Barracks:
        return barracks;
    case BuildingType::Factory:
        return factory;
    }
    throw std::invalid_argument("Unknown building type.");
}

std::optional<float> Building::ProductionProgress() const {
    if (production_queue.empty()) {
        return std::nullopt;
    }
    const auto total = RulesFor(production_queue.front()).production_time;
    return static_cast<float>(total - production_remaining) / total;
}

} // namespace marching_orders
