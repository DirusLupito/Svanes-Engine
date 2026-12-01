#include "unit_image.hpp"
#include "../units/armor.hpp"
#include "../units/field_artillery.hpp"
#include "../units/infantry.hpp"
#include "../units/mechanized_infantry.hpp"
#include "../units/nuclear_missile.hpp"
#include "../units/recon.hpp"
#include "../units/ship.hpp"

#include <svanes/registry.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>

namespace marching_orders {

// The team-colored area inside a unit's frame, in world units.
constexpr svanes::Rectangle2D kUnitInterior{.width = 10.0F, .height = 5.0F};

// The width of the frame's border, in world units.
constexpr float kUnitBorder = 1.0F;

// Height of each status bar in world units.
constexpr float kBarHeight = 1.0F;

// Gap between status bars and between the bars and symbol, in world units.
constexpr float kBarGap = 0.5F;

// Draw order of the bar backgrounds. The fills draw one layer above them.
constexpr std::int32_t kBarZOrder = 10;

// Distance from the center to the tips of the commander star in world units.
constexpr float kCommanderStarRadius = 2.0F;

// Size of a cargo symbol relative to an ordinary unit symbol.
constexpr float kCargoScale = 0.8F;

// Draw order of a cargo symbol's first layer, above its ship's layers.
constexpr std::int32_t kCargoZOrder = 8;

/**
 * Scales a primitive or composite shape about the local origin.
 *
 * @param shape The shape to scale.
 * @param scale The factor applied to positions and sizes.
 * @return The scaled shape.
 */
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

svanes::Geometry2D ScaleGeometry(const svanes::Geometry2D &geometry,
                                 float scale) {
    return std::visit(
        [scale](const auto &shape) -> svanes::Geometry2D {
            return ScaleShape(shape, scale);
        },
        geometry);
}

UnitVisual CreateUnitFrame(svanes::Color color) {
    constexpr svanes::Rectangle2D frame{
        .width = kUnitInterior.width + 2.0F * kUnitBorder,
        .height = kUnitInterior.height + 2.0F * kUnitBorder};
    return {.bounds = frame,
            .heading_offset = std::numbers::pi_v<float> / 2.0F,
            .layers = {CreateUnitMarking(frame),
                       {.shape = {.color = color, .geometry = kUnitInterior}}}};
}

UnitVisual::Layer CreateUnitMarking(svanes::Geometry2D geometry) {
    return {.shape = {.color = {}, .geometry = std::move(geometry)},
            .selected_color = svanes::Color{255, 255, 255}};
}

svanes::GeometryPart2D CreateUnitDiagonal() {
    const svanes::Rectangle2D stripe{
        .width = std::hypot(kUnitInterior.width, kUnitInterior.height),
        .height = kUnitBorder};
    return {.shape = stripe,
            .transform = {.rotation = -std::atan2(kUnitInterior.height,
                                                  kUnitInterior.width)}};
}

/**
 * Builds the visual for the requested unit type.
 *
 * @param type The kind of unit to display.
 * @param color The owning team's color.
 *
 * @return The shapes and selection bounds for the unit.
 *
 * @throws std::invalid_argument if the type is unknown.
 */
UnitVisual CreateUnitVisual(UnitType type, svanes::Color color) {
    switch (type) {
    case UnitType::Infantry:
        return CreateInfantryVisual(color);
    case UnitType::Commander: {
        auto visual = CreateInfantryVisual(color);
        // for the commander, we need to draw a star.
        // so we just make a bunch of triangles.

        std::array<svanes::Vector2D, 10> points;
        for (std::size_t index = 0; index < points.size(); ++index) {
            const float angle = -std::numbers::pi_v<float> * 0.5F +
                                index * std::numbers::pi_v<float> / 5.0F;
            const float radius =
                kCommanderStarRadius * (index % 2 == 0 ? 1.0F : 0.4F);
            points[index] = {radius * std::cos(angle),
                             radius * std::sin(angle)};
        }
        svanes::CompositeShape2D star;
        star.parts.reserve(points.size());
        for (std::size_t index = 0; index < points.size(); ++index) {
            star.parts.push_back(
                {.shape = svanes::Triangle2D{
                     .vertices = {svanes::Vector2D{}, points[index],
                                  points[(index + 1) % points.size()]}}});
        }
        auto marking = CreateUnitMarking(std::move(star));
        marking.shape.color = {255, 215, 0};
        visual.layers.push_back(std::move(marking));
        return visual;
    }
    case UnitType::Armor:
        return CreateArmorVisual(color);
    case UnitType::Recon:
        return CreateReconVisual(color);
    case UnitType::FieldArtillery:
        return CreateFieldArtilleryVisual(color);
    case UnitType::MechanizedInfantry:
        return CreateMechanizedInfantryVisual(color);
    case UnitType::NuclearMissile:
        return CreateNuclearMissileVisual(color);
    case UnitType::Ship:
        return CreateShipVisual(color);
    case UnitType::Count:
        break;
    }
    throw std::invalid_argument("Unknown unit type.");
}

UnitImage::UnitImage(svanes::Registry &world, UnitType type,
                     svanes::Color color, bool cargo) {
    auto visual = CreateUnitVisual(type, color);
    if (cargo) {
        for (auto &layer : visual.layers) {
            layer.shape.geometry =
                ScaleGeometry(layer.shape.geometry, kCargoScale);
        }
        visual.bounds.width *= kCargoScale;
        visual.bounds.height *= kCargoScale;
    }
    bounds = visual.bounds;
    heading_offset = visual.heading_offset;
    parts.reserve(visual.layers.size() + 4);
    selection_colors.reserve(visual.layers.size());

    // The first symbol layer draws above the fog, or above the ship for
    // cargo. Later layers draw in order.
    std::int32_t z_order = cargo ? kCargoZOrder : 4;
    try {
        for (auto &layer : visual.layers) {
            const auto entity = world.CreateEntity();
            parts.push_back(entity);
            world.AddComponent<svanes::Transform>(entity);
            if (layer.selected_color) {
                selection_colors.push_back(
                    {entity, layer.shape.color, *layer.selected_color});
            }

            world.AddComponent<svanes::SolidShape>(entity,
                                                   std::move(layer.shape));
            world.AddComponent<svanes::ZOrder>(entity,
                                               svanes::ZOrder{z_order++});
        }
        const std::array<svanes::Color, 2> colors{svanes::Color{0, 255, 0},
                                                  svanes::Color{80, 170, 255}};
        if (type == UnitType::Commander) {
            commander_star = parts.back();
        }
        for (std::size_t index = 0; index < bars.size(); ++index) {
            for (std::uint32_t layer = 0; layer < 2; ++layer) {
                const auto entity = world.CreateEntity();
                parts.push_back(entity);
                world.AddComponent<svanes::Transform>(entity);
                auto color =
                    layer == 0 ? svanes::Color{32, 32, 32} : colors[index];
                if (cargo || type == UnitType::NuclearMissile ||
                    type == UnitType::Ship) {
                    // Cargo, missiles, and ships have no health or morale
                    // bar.
                    color.alpha = 0;
                }
                world.AddComponent<svanes::SolidShape>(
                    entity, svanes::SolidShape{.color = color,
                                               .geometry = svanes::Rectangle2D{
                                                   .width = bounds.width,
                                                   .height = kBarHeight}});
                world.AddComponent<svanes::ZOrder>(
                    entity, svanes::ZOrder{kBarZOrder +
                                           static_cast<std::int32_t>(layer)});
                (layer == 0 ? bar_backgrounds : bars)[index] = entity;
            }
        }
    } catch (...) {
        Remove(world);
        throw;
    }
}

void UnitImage::SetPose(svanes::Registry &world,
                        const svanes::Transform &pose) {
    auto display = pose;
    display.rotation += heading_offset;
    for (const auto entity : parts) {
        world.GetComponent<svanes::Transform>(entity) = display;
    }

    // Half the vertical extent of the rotated symbol, used to clear its edge.
    const float half_height =
        (std::abs(std::sin(display.rotation)) * bounds.width +
         std::abs(std::cos(display.rotation)) * bounds.height) *
        0.5F;
    const float bottom_y = pose.y - half_height - kBarGap - kBarHeight * 0.5F;
    if (commander_star) {
        // Keep the star upright and clear of the symbol as it rotates.
        world.GetComponent<svanes::Transform>(*commander_star) = {
            .x = pose.x,
            .y = pose.y + half_height + kBarGap + kCommanderStarRadius};
    }
    for (std::size_t index = 0; index < bars.size(); ++index) {
        const svanes::Transform bar_pose{
            .x = pose.x,
            .y = bottom_y - static_cast<float>(bars.size() - 1 - index) *
                                (kBarHeight + kBarGap)};
        world.GetComponent<svanes::Transform>(bar_backgrounds[index]) =
            bar_pose;
        world.GetComponent<svanes::Transform>(bars[index]) = bar_pose;
    }
}

void UnitImage::SetSelected(svanes::Registry &world, bool selected) {
    for (const auto &colors : selection_colors) {
        world.GetComponent<svanes::SolidShape>(colors.entity).color =
            selected ? colors.selected : colors.unselected;
    }
}

void UnitImage::SetBars(svanes::Registry &world, float health_fraction,
                        float morale_fraction) {
    const std::array fractions{health_fraction, morale_fraction};
    for (std::size_t index = 0; index < bars.size(); ++index) {
        const float fraction = std::clamp(fractions[index], 0.0F, 1.0F);

        // An empty fill keeps a positive width and is hidden by its alpha.
        const float width = bounds.width * (fraction > 0.0F ? fraction : 1.0F);
        auto &shape = world.GetComponent<svanes::SolidShape>(bars[index]);
        shape.color.alpha = fraction > 0.0F ? 255 : 0;
        shape.geometry = svanes::Rectangle2D{.x = (width - bounds.width) * 0.5F,
                                             .width = width,
                                             .height = kBarHeight};
    }
}

bool UnitImage::Contains(const svanes::Registry &world,
                         svanes::Vector2D position) const {
    const auto &pose = world.GetComponent<svanes::Transform>(parts.front());
    const float dx = position.x - pose.x;
    const float dy = position.y - pose.y;
    const float cosine = std::cos(pose.rotation);
    const float sine = std::sin(pose.rotation);

    // Undo the icon's rotation so the click can be tested against
    // the width and height of the original rectangle.
    const float local_x = dx * cosine + dy * sine;
    const float local_y = -dx * sine + dy * cosine;
    return std::abs(local_x) <= bounds.width * 0.5F &&
           std::abs(local_y) <= bounds.height * 0.5F;
}

void UnitImage::Remove(svanes::Registry &world) const {
    for (const auto entity : parts) {
        world.DestroyEntity(entity);
    }
}

} // namespace marching_orders
