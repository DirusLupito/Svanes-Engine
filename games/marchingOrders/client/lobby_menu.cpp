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
    const std::array<std::string, 3> text{"Lobby", "Waiting for connection...",
                                          "Start"};
    for (std::size_t index = 0; index < labels.size(); ++index) {
        labels[index] = world.CreateEntity();
        world.AddComponent<svanes::TextLabel>(
            labels[index],
            svanes::TextLabel{.text = text[index],
                              .color = {255, 255, 255},
                              .font = font,
                              .alignment = svanes::TextAlignment::Center});
        world.AddComponent<svanes::ZOrder>(labels[index], svanes::ZOrder{42});
    }
}

void LobbyMenu::Update(const svanes::ClientFrameContext &context,
                       std::uint32_t player_count, bool spectator) {
    const auto viewport = context.camera.Viewport();
    const svanes::Rectangle2D button{.x = viewport.x,
                                     .y = viewport.y + 64.0F,
                                     .width = 200.0F,
                                     .height = 56.0F};
    const bool enabled =
        context.network.IsConnected() && player_count > 0 && !spectator;
    context.world.AddComponent<svanes::SolidShape>(
        shapes[0],
        svanes::SolidShape{.color = {24, 28, 36, 128},
                           .geometry = context.camera.ScreenToWorld(viewport)});
    context.world.AddComponent<svanes::SolidShape>(
        shapes[1],
        svanes::SolidShape{.color = enabled ? svanes::Color{55, 100, 155}
                                            : svanes::Color{55, 60, 70},
                           .geometry = context.camera.ScreenToWorld(button)});
    const std::array<float, 3> offsets{-80.0F, -24.0F, 64.0F};
    for (std::size_t index = 0; index < labels.size(); ++index) {
        context.world.GetComponent<svanes::TextLabel>(labels[index]).position =
            {viewport.width * 0.5F, viewport.height * 0.5F + offsets[index]};
    }
    auto &status = context.world.GetComponent<svanes::TextLabel>(labels[1]);
    status.text = context.network.IsConnected()
                      ? (spectator ? "Spectating - players: " : "Players: ") +
                            std::to_string(player_count)
                      : "Waiting for connection...";
    const auto mouse = context.input.MousePosition();
    if (enabled &&
        context.input.WasMouseButtonPressed(svanes::MouseButton::Left) &&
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
