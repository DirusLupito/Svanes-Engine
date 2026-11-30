#include "marching_orders_client.hpp"
#include "FogOfWar.hpp"
#include "move_formation.hpp"
#include "terrain_image.hpp"

#include <svanes/MenuUtilities/text_label.hpp>
#include <svanes/asset_path.hpp>
#include <svanes/camera2d.hpp>
#include <svanes/input/input_manager.hpp>
#include <svanes/network/clientserver/network_client.hpp>
#include <svanes/network/message_serialization.hpp>
#include <svanes/registry.hpp>
#include <svanes/render/render_system.hpp>
#include <svanes/render/texture_manager.hpp>
#include <svanes/tilemaps/tilemap.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace marching_orders {

// Camera travel in screen pixels per second while an arrow key is held.
constexpr float kKeyboardPanPixelsPerSecond = 480.0F;

// Smallest magnification allowed relative to one in which the whole map fits in
// the output window.
constexpr double kMinimumZoomFactor = 0.0001;

// Largest magnification allowed relative to one in which the whole map fits in
// the output window.
constexpr double kMaximumZoomFactor = 100.0;

// Magnification multiplier for one positive scroll unit.
constexpr double kWheelZoomFactor = 1.1;

// Width of a territory boundary strip in world units.
constexpr float kTerritoryBorderWidth = 1.0F;

// Side length of the city marker's square fill in world units.
constexpr float kCitySize = 8.0F;

// Width of the frame around a city marker in world units.
constexpr float kCityFrameWidth = 1.5F;

// Fill color of a city marker before a team claims it.
constexpr svanes::Color kUnclaimedCityColor{160, 160, 160};

// Border color shared by all city markers.
constexpr svanes::Color kCityFrameColor{20, 20, 20};

// Draw order of city markers, between the territory outlines and fog.
constexpr svanes::ZOrder kCityZOrder{2};

// Inset of the money label from the top and left viewport edges, in pixels.
constexpr float kMoneyLabelMargin = 16.0F;

/**
 * Builds the frame drawn around a city marker's fill.
 *
 * @param center The city's position in world coordinates.
 *
 * @return Four bars that surround the fill without overlapping it.
 */
static svanes::CompositeShape2D CreateCityFrame(svanes::Vector2D center) {
    const float reach = 0.5F * (kCitySize + kCityFrameWidth);
    const float span = kCitySize + 2.0F * kCityFrameWidth;
    svanes::CompositeShape2D frame;
    for (const float side : {-reach, reach}) {
        frame.parts.push_back(
            {.shape = svanes::Rectangle2D{.x = center.x + side,
                                          .y = center.y,
                                          .width = kCityFrameWidth,
                                          .height = span}});
        frame.parts.push_back(
            {.shape = svanes::Rectangle2D{.x = center.x,
                                          .y = center.y + side,
                                          .width = span,
                                          .height = kCityFrameWidth}});
    }
    return frame;
}

void MarchingOrdersClient::Initialize(svanes::ClientContext &context) {
    const svanes::ImageData image = LoadTerrainImage(scenario.GetTerrain());
    const auto terrain = context.world.CreateEntity();
    context.world.AddComponent<svanes::Transform>(terrain);
    context.world.AddComponent<svanes::Sprite>(
        terrain, svanes::Sprite{
                     .texture = context.assets.CreateTexture(image),
                     .geometry = {.width = static_cast<float>(image.width),
                                  .height = static_cast<float>(image.height)}});
    const auto &control = scenario.GetControl();

    fog_map_entity = context.world.CreateEntity();
    // Offset the fog grid so its corners coincide with control cell centers.
    const float half_cell = 0.5F * control.cell_size;
    context.world.AddComponent<svanes::Transform>(
        fog_map_entity, svanes::Transform{.x = control.origin.x - half_cell,
                                          .y = control.origin.y - half_cell});
    context.world.AddComponent<svanes::TileMap>(
        fog_map_entity, CreateFogTileMap(context.assets, control));
    context.world.AddComponent<svanes::ClipRect>(
        fog_map_entity,
        svanes::ClipRect{.area = {.width = static_cast<float>(image.width),
                                  .height = static_cast<float>(image.height)}});
    // Fog covers territory and cities. Visible unit symbols draw above it.
    context.world.AddComponent<svanes::ZOrder>(fog_map_entity,
                                               svanes::ZOrder{3});

    for (const auto &city : scenario.GetCities()) {
        const auto frame = context.world.CreateEntity();
        context.world.AddComponent<svanes::Transform>(frame);
        context.world.AddComponent<svanes::SolidShape>(
            frame,
            svanes::SolidShape{.color = kCityFrameColor,
                               .geometry = CreateCityFrame(city.position)});
        context.world.AddComponent<svanes::ZOrder>(frame, kCityZOrder);

        const auto fill = context.world.CreateEntity();
        context.world.AddComponent<svanes::Transform>(fill);
        context.world.AddComponent<svanes::SolidShape>(
            fill, svanes::SolidShape{
                      .color = kUnclaimedCityColor,
                      .geometry = svanes::Rectangle2D{.x = city.position.x,
                                                      .y = city.position.y,
                                                      .width = kCitySize,
                                                      .height = kCitySize}});
        context.world.AddComponent<svanes::ZOrder>(fill, kCityZOrder);
        city_fills.push_back(fill);
    }

    money_label = context.world.CreateEntity();
    context.world.AddComponent<svanes::TextLabel>(
        money_label,
        svanes::TextLabel{
            .text = "",
            .position = {kMoneyLabelMargin, kMoneyLabelMargin},
            .color = {255, 255, 255},
            .font = context.fonts.LoadFont(
                svanes::AssetPath("assets/marchingOrders/fonts/consola.ttf"),
                24.0F),
            .alignment = svanes::TextAlignment::TopLeft,
            .visible = false});

    selection.Initialize(context.world);

    std::cout << "Hello, world! marchingOrders client.\n" << std::flush;
}

svanes::NetworkMessage MarchingOrdersClient::CreateJoinRequest() { return {}; }

void MarchingOrdersClient::HandleJoinResult(const svanes::JoinResult &result) {
    switch (result.status) {
    case svanes::JoinStatus::Accepted: {
        svanes::MessageReader reader(result.message);
        spectator = reader.ReadBool();
        if (reader.Remaining() != 0) {
            throw std::invalid_argument(
                "marchingOrders join acceptance has unexpected data.");
        }
        client_id = result.client_id;
        std::cout << "Connected to marchingOrders as client "
                  << result.client_id << (spectator ? " (spectator)" : "")
                  << ".\n"
                  << std::flush;
        break;
    }
    case svanes::JoinStatus::Rejected:
        throw std::runtime_error(
            "marchingOrders server rejected the join request.");
    case svanes::JoinStatus::TimedOut:
        throw std::runtime_error(
            "marchingOrders server did not answer the join request.");
    }
}

void MarchingOrdersClient::HandleDisconnect() {
    throw std::runtime_error("Lost connection to the marchingOrders server.");
}

/**
 * Moves the camera in the arrow-key direction and lets a middle-button drag
 * move the terrain with the cursor.
 *
 * @param context The camera and current input state.
 * @param seconds Unscaled time elapsed since the previous frame, in seconds.
 */
static void PanCamera(const svanes::ClientFrameContext &context,
                      float seconds) {
    const svanes::Vector2D direction{
        static_cast<float>(context.input.IsDown(svanes::Key::Right) -
                           context.input.IsDown(svanes::Key::Left)),
        static_cast<float>(context.input.IsDown(svanes::Key::Down) -
                           context.input.IsDown(svanes::Key::Up))};

    svanes::Vector2D pan_pixels{};
    const float length = std::hypot(direction.x, direction.y);
    if (length > 0.0F) {
        pan_pixels =
            direction * (kKeyboardPanPixelsPerSecond * seconds / length);
    }

    if (context.input.IsMouseButtonDown(svanes::MouseButton::Middle) &&
        !context.input.WasMouseButtonPressed(svanes::MouseButton::Middle)) {
        pan_pixels -= context.input.MouseDeltaThisFrame();
    }

    const auto pan_world =
        pan_pixels / (context.camera.zoom * context.camera.Scale());
    context.camera.x += pan_world.x;
    context.camera.y += pan_world.y;
}

void MarchingOrdersClient::UpdateCamera(
    const svanes::ClientFrameContext &context) {
    if (context.output_width <= 0 || context.output_height <= 0) {
        return;
    }
    const auto &terrain = scenario.GetTerrain();
    const double fit_zoom =
        std::min(static_cast<double>(context.output_width) / terrain.Width(),
                 static_cast<double>(context.output_height) / terrain.Height());
    context.camera.zoom = static_cast<float>(fit_zoom * zoom_factor);

    const double seconds =
        static_cast<double>(context.real_delta_tics) / svanes::TicsPerSecond;
    // We move the grabbed point under the cursor before using it as the zoom
    // anchor.
    PanCamera(context, static_cast<float>(seconds));

    const auto wheel_y = context.input.MouseWheelThisFrame().y;
    if (wheel_y == 0.0F) {
        return;
    }

    zoom_factor = std::clamp(zoom_factor * std::pow(kWheelZoomFactor, wheel_y),
                             kMinimumZoomFactor, kMaximumZoomFactor);

    context.camera.SetZoomAt(static_cast<float>(fit_zoom * zoom_factor),
                             context.input.MousePosition());
}

void MarchingOrdersClient::UpdateScenarioView(svanes::Registry &world) {
    const auto &units = scenario.GetUnits();
    const auto &control = scenario.GetControl();
    const auto fog_view = ComputeFogOfWarView(
        control, units, scenario.GetCities(),
        spectator ? std::nullopt : std::optional{client_id});
    auto &fog = world.GetComponent<svanes::TileMap>(fog_map_entity);
    UpdateFogTiles(fog, control, fog_view.visible_cells);

    const auto is_visible = [&](svanes::Entity id, const UnitState &unit) {
        return unit.team == client_id || fog_view.visible_enemies.contains(id);
    };
    std::erase_if(unit_images, [&](const auto &entry) {
        const auto unit = units.find(entry.first);
        if (unit != units.end() && is_visible(unit->first, unit->second)) {
            return false;
        }
        entry.second.Remove(world);
        return true;
    });
    selection.Prune(world, units, unit_images, client_id);

    for (const auto &[id, state] : units) {
        if (!is_visible(id, state)) {
            continue;
        }
        auto image =
            unit_images
                .try_emplace(id, world, state.type, TeamColor(state.team))
                .first;
        image->second.SetPose(world, state.transform);
        image->second.SetBars(
            world, state.current_health / RulesFor(state.type).max_health,
            state.morale / 100.0F);
    }

    UpdateTerritoryView(world);
    UpdateCityView(world);
    UpdateMoneyView(world);
}

void MarchingOrdersClient::UpdateMoneyView(svanes::Registry &world) {
    const auto &money = scenario.GetMoney();
    const auto amount = money.find(client_id);
    auto &label = world.GetComponent<svanes::TextLabel>(money_label);
    label.visible = amount != money.end();
    if (label.visible) {
        label.text = "Money: " + std::to_string(amount->second);
    }
}

void MarchingOrdersClient::UpdateCityView(svanes::Registry &world) {
    const auto &cities = scenario.GetCities();
    for (std::size_t index = 0; index < cities.size(); ++index) {
        const auto &owner = cities[index].owner;
        world.GetComponent<svanes::SolidShape>(city_fills[index]).color =
            owner ? TeamColor(*owner) : kUnclaimedCityColor;
    }
}

void MarchingOrdersClient::UpdateTerritoryView(svanes::Registry &world) {
    const auto &owners = scenario.GetTerritoryOwners();
    if (owners == rendered_territory) {
        return;
    }
    const auto &grid = scenario.GetControl();
    const float size = static_cast<float>(grid.cell_size);

    // we inset each strip so its outer edge lies on the cell boundary. Adjacent
    // teams each draw their own side of a shared boundary.

    const float offset = (size - kTerritoryBorderWidth) * 0.5F;
    std::map<std::uint32_t, svanes::CompositeShape2D> outlines;
    for (std::uint32_t y = 0; y < grid.rows; ++y) {
        for (std::uint32_t x = 0; x < grid.columns; ++x) {
            const auto index = static_cast<std::size_t>(y) * grid.columns + x;
            const auto &team = owners[index].team;
            if (!team) {
                continue;
            }
            auto &parts = outlines[*team].parts;
            const float center_x = grid.origin.x + (x + 0.5F) * size;
            const float center_y = grid.origin.y + (y + 0.5F) * size;
            if (x == 0 || owners[index - 1].team != team) {
                parts.push_back({.shape = svanes::Rectangle2D{
                                     .x = center_x - offset,
                                     .y = center_y,
                                     .width = kTerritoryBorderWidth,
                                     .height = size}});
            }
            if (x + 1 == grid.columns || owners[index + 1].team != team) {
                parts.push_back({.shape = svanes::Rectangle2D{
                                     .x = center_x + offset,
                                     .y = center_y,
                                     .width = kTerritoryBorderWidth,
                                     .height = size}});
            }
            if (y == 0 || owners[index - grid.columns].team != team) {
                parts.push_back({.shape = svanes::Rectangle2D{
                                     .x = center_x,
                                     .y = center_y - offset,
                                     .width = size,
                                     .height = kTerritoryBorderWidth}});
            }
            if (y + 1 == grid.rows ||
                owners[index + grid.columns].team != team) {
                parts.push_back({.shape = svanes::Rectangle2D{
                                     .x = center_x,
                                     .y = center_y + offset,
                                     .width = size,
                                     .height = kTerritoryBorderWidth}});
            }
        }
    }
    std::erase_if(territory_lines, [&](const auto &entry) {
        if (outlines.contains(entry.first)) {
            return false;
        }
        world.DestroyEntity(entry.second);
        return true;
    });
    for (auto &[team, outline] : outlines) {
        auto [line, created] = territory_lines.try_emplace(team);
        if (created) {
            line->second = world.CreateEntity();
            world.AddComponent<svanes::Transform>(line->second);
            world.AddComponent<svanes::ZOrder>(line->second, svanes::ZOrder{1});
        }
        world.AddComponent<svanes::SolidShape>(
            line->second, svanes::SolidShape{.color = TeamColor(team),
                                             .geometry = std::move(outline)});
    }
    rendered_territory = owners;
}

void MarchingOrdersClient::Update(const svanes::ClientFrameContext &context) {
    UpdateCamera(context);
    const auto messages = context.network.PollMessages();
    if (!messages.empty()) {
        scenario.ApplySnapshot(messages.back());
        UpdateScenarioView(context.world);
    }
    if (context.input.WasPressed(svanes::Key::Escape)) {
        quit = true;
    }

    // Camera and view updates are shared by players and spectators.
    if (spectator) {
        return;
    }

    const auto mouse = context.input.MousePosition();
    const auto position =
        context.camera.ScreenToWorld({mouse.x, mouse.y, 0.0F, 0.0F});
    const auto &units = scenario.GetUnits();
    selection.Update(context, units, unit_images, client_id,
                     {position.x, position.y});
    if (context.network.IsConnected() &&
        context.input.WasPressed(svanes::Key::P)) {
        const SpawnOrder order{.position = {position.x, position.y},
                               .type = next_spawn_type};
        context.network.Send(order.Encode());
        const auto next = std::to_underlying(next_spawn_type) + 1;
        next_spawn_type =
            static_cast<UnitType>(next % std::to_underlying(UnitType::Count));
    }
    if (const auto selected = selection.SelectedUnits();
        context.network.IsConnected() && !selected.empty() &&
        context.input.WasMouseButtonPressed(svanes::MouseButton::Right)) {
        std::optional<svanes::Entity> target;
        for (const auto &[id, image] : unit_images) {
            if (units.at(id).team != client_id &&
                image.Contains(context.world, {position.x, position.y})) {
                target = id;
                break;
            }
        }
        if (target) {
            for (const auto id : selected) {
                if (SupportsDirectCombat(units.at(id).type)) {
                    const PursueOrder order{.unit = id, .target = *target};
                    context.network.Send(order.Encode());
                }
            }
        } else {
            for (const auto &order :
                 MakeFormationMoveOrders(selected, {position.x, position.y})) {
                context.network.Send(order.Encode());
            }
        }
    }
}

bool MarchingOrdersClient::ShouldQuit() const { return quit; }

svanes::TicCount MarchingOrdersClient::GetFrameIntervalTics() const {
    return svanes::TicsPerSecond / 60;
}

} // namespace marching_orders
