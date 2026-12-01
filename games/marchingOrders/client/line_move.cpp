#include "line_move.hpp"

#include <svanes/camera2d.hpp>
#include <svanes/input/input_manager.hpp>
#include <svanes/network/clientserver/IClient.hpp>
#include <svanes/network/clientserver/network_client.hpp>
#include <svanes/registry.hpp>
#include <svanes/render/render_system.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace marching_orders {

// Mouse travel on either axis, in screen pixels, that starts a line move.
constexpr float kLineMoveDragThreshold = 6.0F;

// Thickness of the line preview in screen pixels.
constexpr float kLineMovePreviewPixels = 2.5F;

// Color of the line move preview.
constexpr svanes::Color kLineMovePreviewColor{0, 255, 0};

// Draw order of the line preview, above the unit symbols and selection box.
constexpr std::int32_t kLineMovePreviewZOrder = 14;

std::vector<MoveOrder>
MakeLineMoveOrders(std::span<const svanes::Entity> units,
                   std::span<const svanes::Vector2D> samples) {
    if (units.empty() || samples.size() < 2) {
        return {};
    }

    // Let L[j] be the distance traveled from the first sample to sample j.
    // L[0] = 0, and each next L[j] adds the length of the preceding segment.
    // The lengths can differ because the mouse can travel different distances
    // between frames. Measuring along L gives equal spacing even on bends and
    // when samples are unevenly distributed.
    std::vector<double> lengths(samples.size());
    for (std::size_t j = 1; j < samples.size(); ++j) {
        const auto delta = samples[j] - samples[j - 1];
        lengths[j] =
            lengths[j - 1] + std::hypot(static_cast<double>(delta.x), delta.y);
    }
    const double total_length = lengths.back();
    if (total_length == 0.0) {
        return {};
    }

    // For n > 1, t = i / (n - 1) puts the first unit at 0, the last at 1,
    // and each pair of adjacent destinations a distance L.back() / (n - 1)
    // apart along the line. 
    //
    // The target distance d = t * L.back() is in the segment [j-1, j] when
    // L[j-1] <= d <= L[j]. The fraction along that segment is then
    // (d - L[j-1]) / (L[j] - L[j-1]). Because d only increases, we can keep
    // advancing j from where the last destination was found.

    std::vector<MoveOrder> orders;
    orders.reserve(units.size());
    std::size_t j = 1;
    for (std::size_t i = 0; i < units.size(); ++i) {

        // Special case: For n = 1, put the unit halfway along the line.
        const double t = units.size() == 1
                             ? 0.5
                             : static_cast<double>(i) / (units.size() - 1);
        const double distance = t * total_length;
        while (lengths[j] < distance) {
            ++j;
        }
        const double segment_length = lengths[j] - lengths[j - 1];
        const auto fraction = static_cast<float>(
            segment_length > 0.0 ? (distance - lengths[j - 1]) / segment_length
                                 : 0.0);
        orders.push_back(
            {.unit = units[i],
             .destination = {
                 std::lerp(samples[j - 1].x, samples[j].x, fraction),
                 std::lerp(samples[j - 1].y, samples[j].y, fraction)}});
    }
    return orders;
}

void LineMove::Initialize(svanes::Registry &world) {
    preview = world.CreateEntity();
    world.AddComponent<svanes::Transform>(preview);
    world.AddComponent<svanes::ZOrder>(preview,
                                       svanes::ZOrder{kLineMovePreviewZOrder});
    world.AddComponent<svanes::SolidShape>(
        preview, svanes::SolidShape{.color = kLineMovePreviewColor,
                                    .geometry = svanes::CompositeShape2D{}});
}

void LineMove::ShowPreview(const svanes::ClientFrameContext &context) {
    const float stroke =
        kLineMovePreviewPixels / (context.camera.zoom * context.camera.Scale());

    // A rectangle at (A + B) / 2 with its long axis along B - A reaches both
    // endpoints when its width is |B - A|. Extend each end by half the stroke
    // so the rectangles on either side of a bend cover the joint around the
    // shared sample. The underlying segment used for orders still ends at B.
    auto &line = std::get<svanes::CompositeShape2D>(
        context.world.GetComponent<svanes::SolidShape>(preview).geometry);
    line.parts.resize(samples.size() - 1);
    for (std::size_t i = 1; i < samples.size(); ++i) {
        const auto a = samples[i - 1];
        const auto b = samples[i];
        const auto delta = b - a;
        const auto center = a + delta * 0.5F;
        line.parts[i - 1] = {
            .shape = svanes::Rectangle2D{.width = std::hypot(delta.x, delta.y) +
                                                  stroke,
                                         .height = stroke},
            .transform = {.x = center.x,
                          .y = center.y,
                          .rotation = std::atan2(delta.y, delta.x)}};
    }
}

void LineMove::Clear(svanes::Registry &world) {
    // The renderer submits nothing for an empty composite. Clearing both
    // vectors hides the line while retaining their storage for the next drag.
    auto &line = std::get<svanes::CompositeShape2D>(
        world.GetComponent<svanes::SolidShape>(preview).geometry);
    line.parts.clear();
    samples.clear();
    screen_start.reset();
    drawing = false;
}

std::optional<svanes::Vector2D>
LineMove::Update(const svanes::ClientFrameContext &context,
                 std::span<const svanes::Entity> units,
                 svanes::Vector2D position) {
    if (units.empty() || !context.network.IsConnected()) {
        if (screen_start) {
            Clear(context.world);
        }
        return std::nullopt;
    }

    const auto mouse = context.input.MousePosition();
    if (context.input.WasMouseButtonPressed(svanes::MouseButton::Right)) {
        screen_start = mouse;
        samples.push_back(position);
    }
    if (!screen_start) {
        return std::nullopt;
    }

    const auto travel = mouse - *screen_start;
    drawing |= std::max(std::abs(travel.x), std::abs(travel.y)) >=
               kLineMoveDragThreshold;
    const auto last = samples.back();
    if (position.x != last.x || position.y != last.y) {
        samples.push_back(position);
    }

    const bool has_line = drawing && samples.size() > 1;
    if (context.input.IsMouseButtonDown(svanes::MouseButton::Right)) {
        if (has_line) {
            ShowPreview(context);
        }
        return std::nullopt;
    }

    if (!has_line) {
        Clear(context.world);
        return position;
    }
    const auto orders = MakeLineMoveOrders(units, samples);
    Clear(context.world);
    for (const auto &order : orders) {
        context.network.Send(order.Encode());
    }
    return std::nullopt;
}

} // namespace marching_orders
