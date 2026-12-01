#include "building_image.hpp"
#include "../buildings/barracks.hpp"
#include "../buildings/factory.hpp"
#include "../scenario.hpp"

#include <svanes/registry.hpp>
#include <svanes/render/render_system.hpp>

#include <stdexcept>
#include <utility>

namespace marching_orders {

namespace {

// Fill color for a building marker with no owning team.
constexpr svanes::Color kUnclaimedBuildingColor{229, 217, 192};

// Outline color for a building marker.
constexpr svanes::Color kBuildingOutlineColor{28, 23, 20};

// Outline color for a selected building icon.
constexpr svanes::Color kSelectedBuildingOutlineColor{255, 255, 255};

// Draw order of the building outline above fog. The fill draws one layer up.
constexpr std::int32_t kBuildingOutlineZOrder = 8;

/**
 * Builds one layer of the marker for a building type in world units.
 *
 * @param type The kind of building to display.
 * @param outline Whether to build the larger silhouette behind the fill.
 * @return The layer centered at the marker's local origin.
 * @throws std::invalid_argument if the type is unknown.
 */
svanes::CompositeShape2D CreateBuildingShape(BuildingType type, bool outline) {
    switch (type) {
    case BuildingType::Barracks:
        return CreateBarracksShape(outline);
    case BuildingType::Factory:
        return CreateFactoryShape(outline);
    }
    throw std::invalid_argument("Unknown building type.");
}

/**
 * Adds one render layer of a building marker.
 *
 * @param world The registry that holds the render entity.
 * @param position The building's position in world coordinates.
 * @param shape The geometry and color of the layer.
 * @param z_order The layer's draw order.
 * @return The entity that draws the layer.
 */
svanes::Entity CreateMarkerLayer(svanes::Registry &world,
                                 svanes::Vector2D position,
                                 svanes::SolidShape shape,
                                 std::int32_t z_order) {
    const auto entity = world.CreateEntity();
    world.AddComponent<svanes::Transform>(
        entity, svanes::Transform{.x = position.x, .y = position.y});
    world.AddComponent<svanes::SolidShape>(entity, std::move(shape));
    world.AddComponent<svanes::ZOrder>(entity, svanes::ZOrder{z_order});
    return entity;
}

} // namespace

BuildingImage::BuildingImage(svanes::Registry &world, const Building &building,
                             svanes::Vector2D city_position) {
    const auto position = building.WorldPosition(city_position);
    outline = CreateMarkerLayer(
        world, position,
        {.color = kBuildingOutlineColor,
         .geometry = CreateBuildingShape(building.type, true)},
        kBuildingOutlineZOrder);
    fill = CreateMarkerLayer(
        world, position,
        {.color = kUnclaimedBuildingColor,
         .geometry = CreateBuildingShape(building.type, false)},
        kBuildingOutlineZOrder + 1);
}

void BuildingImage::SetOwner(svanes::Registry &world,
                             std::optional<std::uint32_t> owner) const {
    world.GetComponent<svanes::SolidShape>(fill).color =
        owner ? TeamColor(*owner) : kUnclaimedBuildingColor;
}

void BuildingImage::SetSelected(svanes::Registry &world, bool selected) const {
    world.GetComponent<svanes::SolidShape>(outline).color =
        selected ? kSelectedBuildingOutlineColor : kBuildingOutlineColor;
}

} // namespace marching_orders
