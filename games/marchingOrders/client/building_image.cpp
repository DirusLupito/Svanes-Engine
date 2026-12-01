#include "building_image.hpp"
#include "../buildings/barracks.hpp"
#include "../buildings/factory.hpp"
#include "../scenario.hpp"

#include <svanes/registry.hpp>
#include <svanes/render/render_system.hpp>

#include <algorithm>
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

// Width of the production bar in world units.
constexpr float kProductionBarWidth = 10.0F;

// Height of the production bar in world units.
constexpr float kProductionBarHeight = 1.0F;

// Distance from the marker center to the bar below it, in world units.
constexpr float kProductionBarOffset = 6.0F;

// Color of the unfilled production bar.
constexpr svanes::Color kProductionTrackColor{32, 32, 32};

// Color of the completed portion of the production bar.
constexpr svanes::Color kProductionFillColor{255, 145, 36};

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
    const auto bar_position =
        position + svanes::Vector2D{0.0F, kProductionBarOffset};
    const svanes::Rectangle2D bar{.width = kProductionBarWidth,
                                  .height = kProductionBarHeight};
    production_track = CreateMarkerLayer(
        world, bar_position, {.color = kProductionTrackColor, .geometry = bar},
        kBuildingOutlineZOrder + 2);
    production_fill = CreateMarkerLayer(
        world, bar_position, {.color = kProductionFillColor, .geometry = bar},
        kBuildingOutlineZOrder + 3);
    SetProductionProgress(world, std::nullopt);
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

void BuildingImage::SetProductionProgress(svanes::Registry &world,
                                          std::optional<float> progress) const {
    world.GetComponent<svanes::SolidShape>(production_track).color.alpha =
        progress ? 255 : 0;
    const float fraction = std::clamp(progress.value_or(0.0F), 0.0F, 1.0F);
    const float width =
        fraction > 0.0F ? kProductionBarWidth * fraction : kProductionBarWidth;
    auto &shape = world.GetComponent<svanes::SolidShape>(production_fill);
    shape.color.alpha = fraction > 0.0F ? 255 : 0;
    shape.geometry =
        svanes::Rectangle2D{.x = (width - kProductionBarWidth) * 0.5F,
                            .width = width,
                            .height = kProductionBarHeight};
}

} // namespace marching_orders
