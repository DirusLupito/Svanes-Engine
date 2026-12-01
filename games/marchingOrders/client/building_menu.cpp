#include "building_menu.hpp"
#include "../scenario.hpp"
#include "building_image.hpp"
#include "unit_image.hpp"

#include <svanes/MenuUtilities/text_label.hpp>
#include <svanes/camera2d.hpp>
#include <svanes/input/input_manager.hpp>
#include <svanes/network/clientserver/IClient.hpp>
#include <svanes/network/clientserver/network_client.hpp>
#include <svanes/registry.hpp>

#include <array>
#include <cmath>
#include <string>
#include <type_traits>
#include <utility>

namespace marching_orders {

static constexpr float kMenuWidth = 360.0F;
static constexpr float kRowHeight = 60.0F;
static constexpr std::int32_t kMenuZOrder = 20;

// Vertical space in screen pixels for the silo's stockpile label.
static constexpr float kStockpileLineHeight = 28.0F;

// Production menu titles indexed by building type.
static constexpr std::array kBuildingNames{"Barracks", "Factory", "Silo",
                                           "Dockyard"};

// Unit names shown on production menu buttons, indexed by unit type.
static constexpr std::array kUnitNames{
    "Infantry",      "Armor",     "Recon",           "Field artillery",
    "Mech infantry", "Commander", "Nuclear missile", "Ship"};

/**
 * Reserves space for the labels above the production buttons.
 *
 * @param type The building type whose menu is being laid out.
 * @return The distance from the top of the menu to the center of the first
 * production button, in screen pixels.
 */
static float FirstProductionRowOffset(BuildingType type) {
    return 76.0F +
           (type == BuildingType::NuclearSilo ? kStockpileLineHeight : 0.0F);
}

static bool Contains(svanes::Rectangle2D bounds, svanes::Vector2D point) {
    return std::abs(point.x - bounds.x) <= bounds.width * 0.5F &&
           std::abs(point.y - bounds.y) <= bounds.height * 0.5F;
}

template <typename Shape> static Shape ScaleShape(Shape shape, float scale) {
    if constexpr (std::is_same_v<Shape, svanes::CompositeShape2D>) {
        for (auto &part : shape.parts) {
            part.transform.x *= scale;
            part.transform.y *= scale;
            part.shape = std::visit(
                [scale](auto primitive) -> svanes::Primitive2D {
                    return ScaleShape(std::move(primitive), scale);
                },
                part.shape);
        }
    } else if constexpr (std::is_same_v<Shape, svanes::ConvexPolygon2D>) {
        auto vertices = shape.Vertices();
        for (auto &vertex : vertices) {
            vertex *= scale;
        }
        shape = svanes::ConvexPolygon2D{std::move(vertices)};
    } else if constexpr (std::is_same_v<Shape, svanes::Triangle2D>) {
        for (auto &vertex : shape.vertices) {
            vertex *= scale;
        }
    } else {
        shape.x *= scale;
        shape.y *= scale;
        if constexpr (std::is_same_v<Shape, svanes::Circle2D>) {
            shape.radius *= scale;
        } else {
            shape.width *= scale;
            shape.height *= scale;
        }
    }
    return shape;
}

static svanes::Geometry2D ScaleGeometry(const svanes::Geometry2D &geometry,
                                        float scale) {
    return std::visit(
        [scale](const auto &shape) -> svanes::Geometry2D {
            return ScaleShape(shape, scale);
        },
        geometry);
}

void BuildingMenu::Close(svanes::Registry &world) {
    for (const auto &shape : shapes) {
        world.DestroyEntity(shape.entity);
    }
    for (const auto label : labels) {
        world.DestroyEntity(label.entity);
    }
    shapes.clear();
    labels.clear();
    options = {};
    stockpile_label.reset();
    city_index.reset();
}

void BuildingMenu::Open(const svanes::ClientFrameContext &context,
                        const City &city, std::size_t city_id,
                        std::size_t building_id, std::uint32_t team,
                        svanes::FontHandle font) {
    Close(context.world);
    city_index = city_id;
    building_index = building_id;
    const auto &building = city.buildings[building_id];
    options = building.ProductionTypes();
    const float first_row_offset = FirstProductionRowOffset(building.type);
    const float height = first_row_offset + kRowHeight * options.size();
    const auto add_shape = [&](svanes::SolidShape shape,
                               svanes::Vector2D position,
                               std::int32_t z_order) {
        const auto entity = context.world.CreateEntity();
        context.world.AddComponent<svanes::Transform>(entity);
        context.world.AddComponent<svanes::SolidShape>(entity, shape);
        context.world.AddComponent<svanes::ZOrder>(entity,
                                                   svanes::ZOrder{z_order});
        shapes.push_back({entity, std::move(shape.geometry), position});
    };
    const auto add_label = [&](std::string text, svanes::Vector2D position,
                               svanes::TextAlignment alignment) {
        const auto entity = context.world.CreateEntity();
        context.world.AddComponent<svanes::TextLabel>(
            entity, svanes::TextLabel{.text = std::move(text),
                                      .position = position,
                                      .color = {255, 255, 255},
                                      .font = font,
                                      .alignment = alignment});
        context.world.AddComponent<svanes::ZOrder>(
            entity, svanes::ZOrder{kMenuZOrder + 10});
        labels.push_back({entity, position});
        return entity;
    };
    add_shape({.color = {24, 28, 36, 245},
               .geometry =
                   svanes::Rectangle2D{.width = kMenuWidth, .height = height}},
              {}, kMenuZOrder);
    const float title_y = -height * 0.5F + 26.0F;
    title = add_label(kBuildingNames.at(std::to_underlying(building.type)),
                      {0.0F, title_y}, svanes::TextAlignment::Center);
    add_label("X", {kMenuWidth * 0.5F - 24.0F, title_y},
              svanes::TextAlignment::Center);
    if (building.type == BuildingType::NuclearSilo) {
        stockpile_label = add_label({}, {0.0F, title_y + kStockpileLineHeight},
                                    svanes::TextAlignment::Center);
    }
    for (std::size_t row = 0; row < options.size(); ++row) {
        const float y = -height * 0.5F + first_row_offset + row * kRowHeight;
        add_shape(
            {.color = {55, 64, 78},
             .geometry = svanes::Rectangle2D{.width = kMenuWidth - 32.0F,
                                             .height = kRowHeight - 8.0F}},
            {0.0F, y}, kMenuZOrder + 1);
        const auto type = options[row];
        auto visual = CreateUnitVisual(type, TeamColor(team));
        for (std::size_t layer = 0; layer < visual.layers.size(); ++layer) {
            auto shape = std::move(visual.layers[layer].shape);
            shape.geometry = ScaleGeometry(shape.geometry, 2.5F);
            const bool star = type == UnitType::Commander &&
                              layer + 1 == visual.layers.size();
            add_shape(std::move(shape), {-132.0F, y + (star ? 17.5F : 0.0F)},
                      kMenuZOrder + 2 + static_cast<std::int32_t>(layer));
        }
        add_label(std::string{kUnitNames.at(std::to_underlying(type))} + " " +
                      std::to_string(RulesFor(type).cost),
                  {-92.0F, y}, svanes::TextAlignment::CenterLeft);
    }
}

bool BuildingMenu::Update(const svanes::ClientFrameContext &context,
                          std::span<const City> cities, std::uint32_t team,
                          svanes::FontHandle font) {
    const auto mouse = context.input.MousePosition();
    const bool clicked =
        context.input.WasMouseButtonPressed(svanes::MouseButton::Left);
    bool opened = false;
    if (!city_index && clicked) {
        for (std::size_t city_id = 0; city_id < cities.size() && !opened;
             ++city_id) {
            const auto &city = cities[city_id];
            if (city.owner != team) {
                continue;
            }
            for (std::size_t building_id = 0;
                 building_id < city.buildings.size(); ++building_id) {
                const auto &building = city.buildings[building_id];
                const auto position = building.WorldPosition(city.position);
                const auto shape = CreateBuildingShape(building.type, true);
                const auto bounds = svanes::ComputeBounds(
                    shape, {.x = position.x, .y = position.y});
                if (bounds &&
                    Contains(context.camera.WorldToScreen(*bounds), mouse)) {
                    Open(context, city, city_id, building_id, team, font);
                    opened = true;
                    break;
                }
            }
        }
    }
    if (!city_index) {
        return false;
    }
    if (cities[*city_index].owner != team) {
        Close(context.world);
        return true;
    }
    const auto &building = cities[*city_index].buildings[building_index];
    const float first_row_offset = FirstProductionRowOffset(building.type);
    const float height = first_row_offset + kRowHeight * options.size();
    const auto viewport = context.camera.Viewport();
    const svanes::Vector2D center{
        viewport.x - viewport.width * 0.5F + 16.0F + kMenuWidth * 0.5F,
        viewport.y + viewport.height * 0.5F - 16.0F - height * 0.5F};
    const auto local = mouse - center;
    const bool right_clicked =
        context.input.WasMouseButtonPressed(svanes::MouseButton::Right);
    const bool inside_menu =
        Contains({.width = kMenuWidth, .height = height}, local);
    // A map click assigns a silo target without closing the menu, allowing
    // another launch order from the same building.
    if (right_clicked && building.type == BuildingType::NuclearSilo &&
        !inside_menu && context.network.IsConnected()) {
        const auto point =
            context.camera.ScreenToWorld({.x = mouse.x, .y = mouse.y});
        context.network.Send(TargetSiloOrder{
            .city = static_cast<std::uint32_t>(*city_index),
            .target = {point.x,
                       point.y}}.Encode());
    }
    if ((right_clicked && building.type != BuildingType::NuclearSilo) ||
        (!opened && clicked &&
         (!inside_menu || Contains({.x = kMenuWidth * 0.5F - 24.0F,
                                    .y = -height * 0.5F + 26.0F,
                                    .width = 32.0F,
                                    .height = 32.0F},
                                   local)))) {
        Close(context.world);
        return true;
    }
    const float scale = 1.0F / (context.camera.zoom * context.camera.Scale());
    for (const auto &layer : shapes) {
        const auto point = center + layer.position;
        const auto world =
            context.camera.ScreenToWorld({.x = point.x, .y = point.y});
        context.world.GetComponent<svanes::Transform>(layer.entity) = {
            .x = world.x, .y = world.y};
        context.world.GetComponent<svanes::SolidShape>(layer.entity).geometry =
            ScaleGeometry(layer.geometry, scale);
    }
    for (const auto &label : labels) {
        context.world.GetComponent<svanes::TextLabel>(label.entity).position =
            center + label.position -
            svanes::Vector2D{viewport.x - viewport.width * 0.5F,
                             viewport.y - viewport.height * 0.5F};
    }
    auto &title_text =
        context.world.GetComponent<svanes::TextLabel>(title).text;
    title_text = kBuildingNames.at(std::to_underlying(building.type));
    if (!building.production_queue.empty()) {
        title_text += " (" + std::to_string(building.production_queue.size()) +
                      " queued)";
    }
    if (stockpile_label) {
        context.world.GetComponent<svanes::TextLabel>(*stockpile_label).text =
            std::to_string(building.missile_stockpile) + " ready";
    }
    if (!opened && clicked && context.network.IsConnected()) {
        for (std::size_t row = 0; row < options.size(); ++row) {
            if (Contains(
                    {.y = -height * 0.5F + first_row_offset + row * kRowHeight,
                     .width = kMenuWidth - 32.0F,
                     .height = kRowHeight - 8.0F},
                    local)) {
                context.network.Send(ProductionOrder{
                    .city = static_cast<std::uint32_t>(*city_index),
                    .building = building.type,
                    .type = options[row]}
                                         .Encode());
                break;
            }
        }
    }
    return true;
}

std::optional<std::pair<std::size_t, std::size_t>>
BuildingMenu::SelectedBuilding() const {
    if (!city_index) {
        return std::nullopt;
    }
    return std::pair{*city_index, building_index};
}
} // namespace marching_orders
