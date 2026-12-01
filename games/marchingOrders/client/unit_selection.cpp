#include "unit_selection.hpp"
#include "../scenario.hpp"
#include "unit_image.hpp"

#include <svanes/camera2d.hpp>
#include <svanes/input/input_manager.hpp>
#include <svanes/network/clientserver/IClient.hpp>
#include <svanes/registry.hpp>
#include <svanes/render/render_system.hpp>

#include <algorithm>
#include <bitset>
#include <cmath>
#include <utility>

namespace marching_orders {

// Pointer travel on either axis, in pixels, that starts a box selection.
constexpr float kSelectionDragThreshold = 6.0F;

// Thickness of the selection box outline in screen pixels.
constexpr float kSelectionBorderPixels = 1.5F;

// Opacity of the selection box interior on the 0–255 scale.
constexpr std::uint8_t kSelectionFillAlpha = 46;

// Opacity of the selection box outline on the 0–255 scale.
constexpr std::uint8_t kSelectionOutlineAlpha = 179;

// Draw order of the selection box fill, above the unit symbols and bars.
constexpr std::int32_t kSelectionBoxZOrder = 12;

bool CanSelectUnit(const UnitState &unit, std::uint32_t team) {
    // Nukes cannot be ordered, and cargo is hidden aboard its ship.
    return unit.team == team && unit.type != UnitType::NuclearMissile &&
           !unit.carrier;
}

void UnitSelection::Initialize(svanes::Registry &world) {
    box_fill = world.CreateEntity();
    box_outline = world.CreateEntity();
    world.AddComponent<svanes::Transform>(box_fill);
    world.AddComponent<svanes::Transform>(box_outline);
    world.AddComponent<svanes::ZOrder>(box_fill,
                                       svanes::ZOrder{kSelectionBoxZOrder});
    world.AddComponent<svanes::ZOrder>(box_outline,
                                       svanes::ZOrder{kSelectionBoxZOrder + 1});
}

void UnitSelection::Prune(svanes::Registry &world,
                          const std::map<svanes::Entity, UnitState> &units,
                          std::map<svanes::Entity, UnitImage> &images,
                          std::uint32_t team) {
    std::erase_if(selected_units, [&](svanes::Entity id) {
        const auto unit = units.find(id);
        if (unit != units.end() && CanSelectUnit(unit->second, team)) {
            return false;
        }
        if (const auto image = images.find(id); image != images.end()) {
            image->second.SetSelected(world, false);
        }
        return true;
    });
}

void UnitSelection::ShowBox(const svanes::ClientFrameContext &context,
                            svanes::Rectangle2D bounds, std::uint32_t team) {
    const float stroke =
        kSelectionBorderPixels / (context.camera.zoom * context.camera.Scale());
    bounds.width = std::max(bounds.width, stroke);
    bounds.height = std::max(bounds.height, stroke);

    auto color = TeamColor(team);
    color.alpha = kSelectionFillAlpha;
    context.world.AddComponent<svanes::SolidShape>(
        box_fill, svanes::SolidShape{.color = color, .geometry = bounds});

    // Horizontal edges cover the corners so translucent strips never overlap.
    svanes::CompositeShape2D outline;
    outline.parts.reserve(4);
    for (const float side : {-1.0F, 1.0F}) {
        outline.parts.push_back(
            {.shape = svanes::Rectangle2D{
                 .x = bounds.x,
                 .y = bounds.y + side * (bounds.height + stroke) * 0.5F,
                 .width = bounds.width + 2.0F * stroke,
                 .height = stroke}});
        outline.parts.push_back(
            {.shape = svanes::Rectangle2D{
                 .x = bounds.x + side * (bounds.width + stroke) * 0.5F,
                 .y = bounds.y,
                 .width = stroke,
                 .height = bounds.height}});
    }
    color.alpha = kSelectionOutlineAlpha;
    context.world.AddComponent<svanes::SolidShape>(
        box_outline,
        svanes::SolidShape{.color = color, .geometry = std::move(outline)});
}

void UnitSelection::Update(const svanes::ClientFrameContext &context,
                           const std::map<svanes::Entity, UnitState> &units,
                           std::map<svanes::Entity, UnitImage> &images,
                           std::uint32_t team, svanes::Vector2D position) {
    const auto mouse = context.input.MousePosition();
    if (context.input.WasMouseButtonPressed(svanes::MouseButton::Left)) {
        selection_drag =
            SelectionDrag{.screen_start = mouse, .world_start = position};
    }

    if (!selection_drag) {
        return;
    }

    auto &drag = *selection_drag;
    const auto travel = mouse - drag.screen_start;
    drag.dragging |= std::max(std::abs(travel.x), std::abs(travel.y)) >=
                     kSelectionDragThreshold;

    const auto center = (drag.world_start + position) * 0.5F;
    const auto extent = position - drag.world_start;
    const svanes::Rectangle2D bounds{.x = center.x,
                                     .y = center.y,
                                     .width = std::abs(extent.x),
                                     .height = std::abs(extent.y)};
    if (!context.input.WasMouseButtonReleased(svanes::MouseButton::Left)) {
        if (drag.dragging) {
            ShowBox(context, bounds, team);
        }

        return;
    }

    std::vector<svanes::Entity> selection;
    if (drag.dragging) {
        for (const auto &[id, unit] : units) {
            if (CanSelectUnit(unit, team) &&
                std::abs(unit.transform.x - bounds.x) <= bounds.width * 0.5F &&
                std::abs(unit.transform.y - bounds.y) <= bounds.height * 0.5F) {
                selection.push_back(id);
            }
        }
    } else {
        for (const auto &[id, image] : images) {
            const auto &unit = units.at(id);
            if (!CanSelectUnit(unit, team) ||
                !image.Contains(context.world, position)) {
                continue;
            }
            // Clicking the only selected unit clears the selection.
            if (selected_units.size() != 1 || selected_units.front() != id) {
                selection.push_back(id);
            }
            break;
        }
    }
    SetSelectedUnits(context.world, images, std::move(selection));
    selection_drag.reset();
    context.world.RemoveComponent<svanes::SolidShape>(box_fill);
    context.world.RemoveComponent<svanes::SolidShape>(box_outline);
}

void UnitSelection::SetSelectedUnits(
    svanes::Registry &world, std::map<svanes::Entity, UnitImage> &images,
    std::vector<svanes::Entity> units) {
    for (const auto id : selected_units) {
        if (!std::ranges::binary_search(units, id)) {
            images.at(id).SetSelected(world, false);
        }
    }
    for (const auto id : units) {
        if (!std::ranges::binary_search(selected_units, id)) {
            images.at(id).SetSelected(world, true);
        }
    }
    selected_units = std::move(units);
}

void UnitSelection::SelectInView(
    const svanes::ClientFrameContext &context,
    const std::map<svanes::Entity, UnitState> &units,
    std::map<svanes::Entity, UnitImage> &images, std::uint32_t team,
    bool match_selected_types) {
    if ((match_selected_types && selected_units.empty()) ||
        context.output_width <= 0 || context.output_height <= 0) {
        return;
    }

    std::bitset<std::to_underlying(UnitType::Count)> allowed_types;
    if (match_selected_types) {
        for (const auto id : selected_units) {
            allowed_types.set(std::to_underlying(units.at(id).type));
        }
    } else {
        allowed_types.set();
    }

    const auto bounds = context.camera.ScreenToWorld(context.camera.Viewport());
    std::vector<svanes::Entity> matching_units;
    for (const auto &[id, unit] : units) {
        if (CanSelectUnit(unit, team) &&
            allowed_types.test(std::to_underlying(unit.type)) &&
            std::abs(unit.transform.x - bounds.x) <= bounds.width * 0.5F &&
            std::abs(unit.transform.y - bounds.y) <= bounds.height * 0.5F) {
            matching_units.push_back(id);
        }
    }
    SetSelectedUnits(context.world, images, std::move(matching_units));
}

std::span<const svanes::Entity> UnitSelection::SelectedUnits() const {
    return selected_units;
}

} // namespace marching_orders
