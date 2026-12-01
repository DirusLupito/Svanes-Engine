#include "building.hpp"

#include <array>
#include <stdexcept>

namespace marching_orders {

Building MakeCityBuilding(BuildingType type) {
    switch (type) {
    case BuildingType::Barracks:
        return {type, {-18.0F, -7.0F}};
    case BuildingType::Factory:
        return {type, {18.0F, -7.0F}};
    case BuildingType::NuclearSilo:
        return {type, {0.0F, -12.0F}};
    }
    throw std::invalid_argument("Unknown building type.");
}

svanes::Vector2D Building::WorldPosition(svanes::Vector2D city_position) const {
    return city_position + offset;
}

svanes::Vector2D
Building::DeploymentPosition(svanes::Vector2D city_position) const {
    auto position = WorldPosition(city_position);
    if (type == BuildingType::NuclearSilo) {
        // Keep the parked missile beside the silo so both icons can be
        // selected.
        position.y -= 12.0F;
    }
    return position;
}

std::span<const UnitType> Building::ProductionTypes() const {
    // Unit types produced at a barracks.
    static constexpr std::array barracks{UnitType::Infantry, UnitType::Recon,
                                         UnitType::Commander};

    // Unit types produced at a factory.
    static constexpr std::array factory{UnitType::Armor,
                                        UnitType::MechanizedInfantry};

    // Unit types produced at a nuclear silo.
    static constexpr std::array silo{UnitType::NuclearMissile};

    switch (type) {
    case BuildingType::Barracks:
        return barracks;
    case BuildingType::Factory:
        return factory;
    case BuildingType::NuclearSilo:
        return silo;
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
