#include "lobby_menu.hpp"
#include "../scenario.hpp"

#include <svanes/MenuUtilities/text_label.hpp>
#include <svanes/camera2d.hpp>
#include <svanes/input/input_manager.hpp>
#include <svanes/network/clientserver/IClient.hpp>
#include <svanes/network/clientserver/network_client.hpp>
#include <svanes/network/message_serialization.hpp>
#include <svanes/registry.hpp>
#include <svanes/render/render_system.hpp>

#include <algorithm>
#include <cmath>
#include <string>

namespace marching_orders {

void LobbyMenu::Initialize(svanes::Registry &world, svanes::FontHandle font) {
    for (std::size_t index = 0; index < shapes.size(); ++index) {
        shapes[index] = world.CreateEntity();
        world.AddComponent<svanes::Transform>(shapes[index]);
        world.AddComponent<svanes::ZOrder>(
            shapes[index],
            svanes::ZOrder{40 + static_cast<std::int32_t>(index)});
    }
    const std::array<std::string, 4> text{"Lobby", "Waiting for connection...",
                                          "Start", "Cities"};
    for (std::size_t index = 0; index < labels.size(); ++index) {
        labels[index] = world.CreateEntity();
        world.AddComponent<svanes::TextLabel>(
            labels[index],
            svanes::TextLabel{.text = text[index],
                              .color = {255, 255, 255},
                              .font = font,
                              .alignment = svanes::TextAlignment::Center,
                              .visible = index < 2});
        world.AddComponent<svanes::ZOrder>(labels[index], svanes::ZOrder{44});
    }
}

void LobbyMenu::Update(const svanes::ClientFrameContext &context,
                       std::uint32_t player_count, std::uint32_t city_count,
                       bool spectator) {
    const auto viewport = context.camera.Viewport();
    const svanes::Rectangle2D button{.x = viewport.x,
                                     .y = viewport.y + 104.0F,
                                     .width = 200.0F,
                                     .height = 56.0F};
    const svanes::Rectangle2D track{.x = viewport.x,
                                    .y = viewport.y + 16.0F,
                                    .width = 240.0F,
                                    .height = 8.0F};
    const bool controls_visible =
        context.network.IsConnected() && player_count > 0 && !spectator;
    const auto minimum = player_count;
    const auto maximum = 3 * player_count;
    const auto mouse = context.input.MousePosition();
    const bool clicked =
        context.input.WasMouseButtonPressed(svanes::MouseButton::Left);
    if (!controls_visible) {
        dragging = false;
    }
    if (!dragging) {
        slider_value = std::clamp(city_count, minimum, maximum);
    }
    if (controls_visible && clicked &&
        std::abs(mouse.x - track.x) <= track.width * 0.5F + 8.0F &&
        std::abs(mouse.y - track.y) <= 16.0F) {
        dragging = true;
    }
    if (dragging) {
        const float fraction = std::clamp(
            (mouse.x - track.x + track.width * 0.5F) / track.width, 0.0F, 1.0F);
        const auto value = minimum + static_cast<std::uint32_t>(std::round(
                                         fraction * (maximum - minimum)));
        if (value != slider_value) {
            svanes::MessageWriter writer;
            writer.WriteUint8(
                static_cast<std::uint8_t>(OrderType::SetCityCount));
            writer.WriteUint32(value);
            context.network.Send(writer.Finish());
        }
        slider_value = value;
        if (!context.input.IsMouseButtonDown(svanes::MouseButton::Left)) {
            dragging = false;
        }
    }
    const float fraction =
        maximum > minimum
            ? static_cast<float>(slider_value - minimum) / (maximum - minimum)
            : 0.0F;
    const std::array bounds{viewport, button, track,
                            svanes::Rectangle2D{.x = track.x -
                                                     track.width * 0.5F +
                                                     fraction * track.width,
                                                .y = track.y,
                                                .width = 16.0F,
                                                .height = 24.0F}};
    const std::array colors{
        svanes::Color{24, 28, 36, 128}, svanes::Color{55, 100, 155},
        svanes::Color{110, 120, 135}, svanes::Color{120, 180, 240}};
    for (std::size_t index = 0; index < shapes.size(); ++index) {
        auto color = colors[index];
        if (index > 0 && !controls_visible) {
            color.alpha = 0;
        }
        context.world.AddComponent<svanes::SolidShape>(
            shapes[index],
            svanes::SolidShape{
                .color = color,
                .geometry = context.camera.ScreenToWorld(bounds[index])});
    }
    const std::array<float, 4> offsets{-128.0F, -80.0F, 104.0F, -24.0F};
    for (std::size_t index = 0; index < labels.size(); ++index) {
        auto &label =
            context.world.GetComponent<svanes::TextLabel>(labels[index]);
        label.position = {viewport.width * 0.5F,
                          viewport.height * 0.5F + offsets[index]};
        label.visible = index < 2 || controls_visible;
    }
    auto &status = context.world.GetComponent<svanes::TextLabel>(labels[1]);
    status.text = context.network.IsConnected()
                      ? (spectator ? "Spectating - players: " : "Players: ") +
                            std::to_string(player_count)
                      : "Waiting for connection...";
    context.world.GetComponent<svanes::TextLabel>(labels[3]).text =
        "Cities: " + std::to_string(slider_value) + " (" +
        std::to_string(minimum) + "-" + std::to_string(maximum) + ")";
    if (controls_visible && clicked &&
        std::abs(mouse.x - button.x) <= button.width * 0.5F &&
        std::abs(mouse.y - button.y) <= button.height * 0.5F) {
        svanes::MessageWriter writer;
        writer.WriteUint8(static_cast<std::uint8_t>(OrderType::Start));
        context.network.Send(writer.Finish());
    }
}

void LobbyMenu::Close(svanes::Registry &world) {
    for (const auto entity : shapes) {
        world.DestroyEntity(entity);
    }
    for (const auto entity : labels) {
        world.DestroyEntity(entity);
    }
}

} // namespace marching_orders
