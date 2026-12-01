#include "lobby_menu.hpp"
#include "../match_setup.hpp"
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
#include <iterator>
#include <string>
#include <utility>

namespace marching_orders {

void LobbyMenu::Initialize(svanes::Registry &world, svanes::FontHandle font) {
    for (std::size_t index = 0; index < shapes.size(); ++index) {
        shapes[index] = world.CreateEntity();
        world.AddComponent<svanes::Transform>(shapes[index]);
        world.AddComponent<svanes::ZOrder>(
            shapes[index],
            svanes::ZOrder{40 + static_cast<std::int32_t>(index)});
    }
    const std::array<std::string, 6> text{
        "Lobby",   "Waiting for connection...", "Start", "Cities",
        "Players", "Click name to edit"};
    for (std::size_t index = 0; index < labels.size(); ++index) {
        labels[index] = world.CreateEntity();
        world.AddComponent<svanes::TextLabel>(
            labels[index],
            svanes::TextLabel{.text = text[index],
                              .color = {255, 255, 255},
                              .font = font,
                              .alignment = svanes::TextAlignment::Center,
                              .visible = index < 2 || index == 4});
        world.AddComponent<svanes::ZOrder>(labels[index], svanes::ZOrder{45});
    }
}

void LobbyMenu::Update(const svanes::ClientFrameContext &context,
                       const std::map<std::uint32_t, std::string> &players,
                       std::span<const LobbySlot> slots,
                       std::uint32_t city_count, std::uint32_t local_player,
                       bool spectator) {
    const auto player_count = CountLobbyPlayers(slots);
    const auto viewport = context.camera.Viewport();
    const svanes::Rectangle2D button{.x = viewport.x - 170.0F,
                                     .y = viewport.y + 104.0F,
                                     .width = 200.0F,
                                     .height = 56.0F};
    const svanes::Rectangle2D track{.x = viewport.x - 170.0F,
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
    for (std::size_t index = 0; index < bounds.size(); ++index) {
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
    const std::array<svanes::Vector2D, 6> offsets{
        svanes::Vector2D{0.0F, -200.0F},
        {0.0F, -152.0F},
        {-170.0F, 104.0F},
        {-170.0F, -24.0F},
        {170.0F, -100.0F},
        {170.0F, -72.0F}};
    for (std::size_t index = 0; index < labels.size(); ++index) {
        auto &label =
            context.world.GetComponent<svanes::TextLabel>(labels[index]);
        label.position =
            svanes::Vector2D{viewport.width * 0.5F, viewport.height * 0.5F} +
            offsets[index];
        label.visible = index < 2 || index == 4 || controls_visible;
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
    UpdatePlayers(context, players, slots, local_player, spectator);
}

bool LobbyMenu::UpdateScoreboard(
    const svanes::ClientFrameContext &context,
    const std::map<std::uint32_t, std::string> &players,
    std::span<const std::uint32_t> elimination_order) {
    const auto viewport = context.camera.Viewport();
    const svanes::Rectangle2D button{.x = viewport.x,
                                     .y = viewport.y + viewport.height * 0.35F,
                                     .width = 220.0F,
                                     .height = 56.0F};
    context.world.AddComponent<svanes::SolidShape>(
        shapes[0],
        svanes::SolidShape{.color = {24, 28, 36},
                           .geometry = context.camera.ScreenToWorld(viewport)});
    context.world.AddComponent<svanes::SolidShape>(
        shapes[1],
        svanes::SolidShape{.color = {55, 100, 155},
                           .geometry = context.camera.ScreenToWorld(button)});
    for (std::size_t index = 0; index < labels.size(); ++index) {
        context.world.GetComponent<svanes::TextLabel>(labels[index]).visible =
            index < 3;
    }
    auto &title = context.world.GetComponent<svanes::TextLabel>(labels[0]);
    title.text = players.at(elimination_order.back()) + " Wins!";
    title.position = {viewport.width * 0.5F, viewport.height * 0.15F};
    auto &results = context.world.GetComponent<svanes::TextLabel>(labels[1]);
    results.text.clear();
    std::uint32_t place = 1;
    for (auto player = elimination_order.rbegin();
         player != elimination_order.rend(); ++player) {
        results.text +=
            "#" + std::to_string(place++) + "    " + players.at(*player) + "\n";
    }
    results.alignment = svanes::TextAlignment::TopCenter;
    results.position = {viewport.width * 0.5F, viewport.height * 0.25F};
    auto &disconnect = context.world.GetComponent<svanes::TextLabel>(labels[2]);
    disconnect.text = "Disconnect";
    disconnect.position = {viewport.width * 0.5F, viewport.height * 0.85F};
    const auto mouse = context.input.MousePosition();
    return context.input.WasMouseButtonPressed(svanes::MouseButton::Left) &&
           std::abs(mouse.x - button.x) <= button.width * 0.5F &&
           std::abs(mouse.y - button.y) <= button.height * 0.5F;
}

void LobbyMenu::UpdatePlayers(
    const svanes::ClientFrameContext &context,
    const std::map<std::uint32_t, std::string> &players,
    std::span<const LobbySlot> slots, std::uint32_t local_player,
    bool spectator) {
    const auto viewport = context.camera.Viewport();
    const auto local = players.find(local_player);
    const auto local_slot = std::find_if(slots.begin(), slots.end(),
                                         [local_player](const LobbySlot &slot) {
                                             return slot.player == local_player;
                                         });
    const bool editable = local != players.end() && local_slot != slots.end() &&
                          !spectator && context.network.IsConnected();
    const svanes::Rectangle2D field{
        .x = viewport.x + 170.0F,
        .y = viewport.y - 40.0F +
             40.0F *
                 static_cast<float>(std::distance(slots.begin(), local_slot)),
        .width = 300.0F,
        .height = 36.0F};
    const auto mouse = context.input.MousePosition();
    if (!editable) {
        editing_name = false;
    }
    if (context.input.WasMouseButtonPressed(svanes::MouseButton::Left)) {
        if (editable && std::abs(mouse.x - field.x) <= field.width * 0.5F &&
            std::abs(mouse.y - field.y) <= field.height * 0.5F) {
            if (!editing_name) {
                name_draft = local->second;
                editing_name = true;
            }
        } else {
            editing_name = false;
        }
    }
    // Not ideal, I know. I didn't want to do engine changes to expose input
    // capability to the game code, so we just check what keys the player is
    // pressing while they are editing their name. Works fine enough for our
    // purposes. As a result names are restricted to all caps.
    if (editing_name) {
        if (context.input.WasPressed(svanes::Key::Backspace) &&
            !name_draft.empty()) {
            name_draft.pop_back();
        }
        const auto append = [&](char character) {
            if (name_draft.size() < kMaxPlayerNameLength) {
                name_draft.push_back(character);
            }
        };
        for (std::uint32_t index = 0; index < 26; ++index) {
            if (context.input.WasPressed(static_cast<svanes::Key>(
                    std::to_underlying(svanes::Key::A) + index))) {
                append(static_cast<char>('A' + index));
            }
        }
        for (std::uint32_t index = 0; index < 10; ++index) {
            if (context.input.WasPressed(static_cast<svanes::Key>(
                    std::to_underlying(svanes::Key::Digit0) + index))) {
                append(static_cast<char>('0' + index));
            }
        }
        if (context.input.WasPressed(svanes::Key::Space)) {
            append(' ');
        }
        if (context.input.WasPressed(svanes::Key::Enter)) {
            const auto first = name_draft.find_first_not_of(' ');
            if (first != std::string::npos) {
                svanes::MessageWriter writer;
                writer.WriteUint8(
                    static_cast<std::uint8_t>(OrderType::RenamePlayer));
                writer.WriteText(name_draft.substr(
                    first, name_draft.find_last_not_of(' ') - first + 1));
                context.network.Send(writer.Finish());
            }
            editing_name = false;
        }
    }
    auto color =
        editing_name ? svanes::Color{45, 75, 105} : svanes::Color{35, 45, 60};
    if (!editable) {
        color.alpha = 0;
    }
    context.world.AddComponent<svanes::SolidShape>(
        shapes[4],
        svanes::SolidShape{.color = color,
                           .geometry = context.camera.ScreenToWorld(field)});
    auto &hint = context.world.GetComponent<svanes::TextLabel>(labels[5]);
    hint.text = editing_name ? "ENTER to save" : "Click name to edit";
    hint.visible = editable;
    while (player_rows.size() > slots.size()) {
        const auto row = player_rows.back();
        context.world.DestroyEntity(row.label);
        context.world.DestroyEntity(row.checkbox);
        player_rows.pop_back();
    }
    const auto font =
        context.world.GetComponent<svanes::TextLabel>(labels[4]).font;
    while (player_rows.size() < slots.size()) {
        const PlayerRow row{context.world.CreateEntity(),
                            context.world.CreateEntity()};
        context.world.AddComponent<svanes::TextLabel>(
            row.label,
            svanes::TextLabel{.font = font,
                              .alignment = svanes::TextAlignment::Center});
        context.world.AddComponent<svanes::ZOrder>(row.label,
                                                   svanes::ZOrder{45});
        context.world.AddComponent<svanes::Transform>(row.checkbox);
        context.world.AddComponent<svanes::ZOrder>(row.checkbox,
                                                   svanes::ZOrder{44});
        player_rows.push_back(row);
    }
    for (std::size_t index = 0; index < slots.size(); ++index) {
        const auto &slot = slots[index];
        const auto &row = player_rows[index];
        const float y = viewport.y - 40.0F + 40.0F * index;
        auto &label = context.world.GetComponent<svanes::TextLabel>(row.label);
        label.text = slot.player ? (slot.player == local_player && editing_name
                                        ? name_draft + "_"
                                        : players.at(*slot.player))
                                 : (slot.bot ? "BOT" : "EMPTY");
        label.color = slot.player == local_player
                          ? svanes::Color{140, 200, 255}
                          : svanes::Color{255, 255, 255};
        label.position = {viewport.width * 0.5F + 170.0F,
                          viewport.height * 0.5F - 40.0F + 40.0F * index};
        const svanes::Rectangle2D checkbox{
            .x = viewport.x + 300.0F, .y = y, .width = 18.0F, .height = 18.0F};
        if (!slot.player && editable &&
            context.input.WasMouseButtonPressed(svanes::MouseButton::Left) &&
            std::abs(mouse.x - checkbox.x) <= checkbox.width * 0.5F &&
            std::abs(mouse.y - checkbox.y) <= checkbox.height * 0.5F) {
            svanes::MessageWriter writer;
            writer.WriteUint8(static_cast<std::uint8_t>(OrderType::SetBot));
            writer.WriteUint32(static_cast<std::uint32_t>(index));
            writer.WriteBool(!slot.bot);
            context.network.Send(writer.Finish());
        }
        svanes::CompositeShape2D box;
        for (const float side : {-1.0F, 1.0F}) {
            box.parts.push_back({.shape = context.camera.ScreenToWorld(
                                     {.x = checkbox.x + side * 8.0F,
                                      .y = y,
                                      .width = 2.0F,
                                      .height = 18.0F})});
            box.parts.push_back(
                {.shape = context.camera.ScreenToWorld({.x = checkbox.x,
                                                        .y = y + side * 8.0F,
                                                        .width = 14.0F,
                                                        .height = 2.0F})});
        }
        if (slot.bot) {
            box.parts.push_back(
                {.shape = context.camera.ScreenToWorld({.x = checkbox.x,
                                                        .y = y,
                                                        .width = 10.0F,
                                                        .height = 10.0F})});
        }
        svanes::Color checkbox_color{140, 200, 255};
        if (slot.player || !editable) {
            checkbox_color.alpha = 0;
        }
        context.world.AddComponent<svanes::SolidShape>(
            row.checkbox, svanes::SolidShape{.color = checkbox_color,
                                             .geometry = std::move(box)});
    }
}

void LobbyMenu::Close(svanes::Registry &world) {
    for (const auto entity : shapes) {
        world.DestroyEntity(entity);
    }
    for (const auto entity : labels) {
        world.DestroyEntity(entity);
    }
    for (const auto &row : player_rows) {
        world.DestroyEntity(row.label);
        world.DestroyEntity(row.checkbox);
    }
    player_rows.clear();
}

} // namespace marching_orders
