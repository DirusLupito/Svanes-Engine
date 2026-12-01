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
    case BuildingType::Dockyard:
        throw std::invalid_argument(
            "A dockyard's offset is chosen for each city.");
    }
    throw std::invalid_argument("Unknown building type.");
}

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

    // Unit types produced at a nuclear silo.
    static constexpr std::array silo{UnitType::NuclearMissile};

    // Unit types produced at a dockyard.
    static constexpr std::array dockyard{UnitType::Ship};

    switch (type) {
    case BuildingType::Barracks:
        return barracks;
    case BuildingType::Factory:
        return factory;
    case BuildingType::NuclearSilo:
        return silo;
    case BuildingType::Dockyard:
        return dockyard;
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
