#include "marching_orders_client.hpp"
#include "../match_setup.hpp"
#include "../units/nuclear_missile.hpp"
#include "FogOfWar.hpp"
#include "move_formation.hpp"
#include "terrain_image.hpp"

#include <svanes/MenuUtilities/text_label.hpp>
#include <svanes/asset_path.hpp>
#include <svanes/camera2d.hpp>
#include <svanes/input/chord.hpp>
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

// Minimum width of a territory boundary strip in screen pixels.
constexpr float kMinimumTerritoryBorderPixels = 1.5F;

// Inset of the money label from the top and left viewport edges, in pixels.
constexpr float kMoneyLabelMargin = 16.0F;

// Input chord using left Ctrl and Z to select on-screen units of the currently
// selected types.
const auto kSelectSameTypesLeft =
    svanes::Chord::AllDown(svanes::Key::LeftControl, svanes::Key::Z);

// Input chord using right Ctrl and Z to select on-screen units of the currently
// selected types.
const auto kSelectSameTypesRight =
    svanes::Chord::AllDown(svanes::Key::RightControl, svanes::Key::Z);

// Input chord for selecting every friendly unit on screen with two Q presses.
const auto kSelectAllInView = svanes::Chord::Then(
    svanes::Chord::Press(svanes::Key::Q), svanes::Chord::Press(svanes::Key::Q),
    kDoubleTapWindow, svanes::Chord::InterveningPresses::Reject);

void MarchingOrdersClient::Initialize(svanes::ClientContext &context) {
    textures = &context.assets;
    const auto &map = scenario.GetTerrain();
    const svanes::ImageData image = LoadTerrainImage(map);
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
    // Fog covers territory and city footprints. Map markers and visible unit
    // symbols draw above it.
    context.world.AddComponent<svanes::ZOrder>(fog_map_entity,
                                               svanes::ZOrder{3});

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
    context.input.SetChordWindow(kDoubleTapWindow);
    line_move.Initialize(context.world);
    lobby_menu.Initialize(
        context.world,
        context.world.GetComponent<svanes::TextLabel>(money_label).font);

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
        control, units, scenario.GetCities(), scenario.GetTerritoryOwners(),
        spectator ? std::nullopt : std::optional{client_id});
    auto &fog = world.GetComponent<svanes::TileMap>(fog_map_entity);
    UpdateFogTiles(fog, control, fog_view.visible_cells);

    const auto is_visible = [&](svanes::Entity id, const UnitState &unit) {
        return unit.team == client_id || fog_view.visible_enemies.contains(id);
    };
    // A unit's image is replaced when it boards or leaves a ship.
    const auto prune_images = [&](std::map<svanes::Entity, UnitImage> &images,
                                  bool cargo) {
        std::erase_if(images, [&](const auto &entry) {
            const auto unit = units.find(entry.first);
            if (unit != units.end() &&
                unit->second.carrier.has_value() == cargo &&
                is_visible(unit->first, unit->second)) {
                return false;
            }
            entry.second.Remove(world);
            return true;
        });
    };
    prune_images(unit_images, false);
    prune_images(cargo_images, true);
    selection.Prune(world, units, unit_images, client_id);

    for (const auto &[id, state] : units) {
        if (!is_visible(id, state)) {
            continue;
        }
        if (state.carrier) {
            cargo_images
                .try_emplace(id, world, state.type, TeamColor(state.team), true)
                .first->second.SetPose(world, state.transform);
            continue;
        }
        auto image =
            unit_images
                .try_emplace(id, world, state.type, TeamColor(state.team))
                .first;
        image->second.SetPose(world, state.transform);
        // Nukes and ships have no health or morale display.
        if (state.type != UnitType::NuclearMissile &&
            state.type != UnitType::Ship) {
            image->second.SetBars(
                world, state.current_health / RulesFor(state.type).max_health,
                state.morale / 100.0F);
        }
    }

    UpdateCityView(world);
    UpdateBuildingView(world);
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
    if (cities.size() != city_images.size()) {
        throw std::runtime_error(
            "The server changed the number of cities during the match.");
    }
    for (std::size_t index = 0; index < cities.size(); ++index) {
        city_images[index].SetOwner(world, cities[index].owner);
    }
}

void MarchingOrdersClient::UpdateBuildingView(svanes::Registry &world) {
    const auto &cities = scenario.GetCities();
    for (std::size_t index = 0; index < cities.size(); ++index) {
        const auto &city = cities[index];
        const bool show_production = spectator || city.owner == client_id;
        for (std::size_t site = 0; site < city.buildings.size(); ++site) {
            const auto &image = building_images[index][site];
            image.SetOwner(world, city.owner);
            image.SetProductionProgress(
                world, show_production
                           ? city.buildings[site].ProductionProgress()
                           : std::nullopt);
        }
    }
}

void MarchingOrdersClient::UpdateTerritoryView(
    const svanes::ClientFrameContext &context, bool received_snapshot) {
    const float pixels_per_unit = context.camera.zoom * context.camera.Scale();
    const float width = std::max(
        kTerritoryBorderWidth, kMinimumTerritoryBorderPixels / pixels_per_unit);
    const auto &owners = scenario.GetTerritoryOwners();
    if (width == rendered_territory_border_width &&
        (!received_snapshot || owners == rendered_territory)) {
        return;
    }
    auto &world = context.world;
    const auto &grid = scenario.GetControl();
    const float size = static_cast<float>(grid.cell_size);

    // Inset each strip so neighboring teams can draw their own sides of a
    // shared boundary. When a cell is smaller than the strip, center the strip
    // on the cell and keep both dimensions visible in screen pixels.
    const float offset = std::max(0.0F, (size - width) * 0.5F);
    const float length = std::max(size, width);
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
                parts.push_back(
                    {.shape = svanes::Rectangle2D{.x = center_x - offset,
                                                  .y = center_y,
                                                  .width = width,
                                                  .height = length}});
            }
            if (x + 1 == grid.columns || owners[index + 1].team != team) {
                parts.push_back(
                    {.shape = svanes::Rectangle2D{.x = center_x + offset,
                                                  .y = center_y,
                                                  .width = width,
                                                  .height = length}});
            }
            if (y == 0 || owners[index - grid.columns].team != team) {
                parts.push_back(
                    {.shape = svanes::Rectangle2D{.x = center_x,
                                                  .y = center_y - offset,
                                                  .width = length,
                                                  .height = width}});
            }
            if (y + 1 == grid.rows ||
                owners[index + grid.columns].team != team) {
                parts.push_back(
                    {.shape = svanes::Rectangle2D{.x = center_x,
                                                  .y = center_y + offset,
                                                  .width = length,
                                                  .height = width}});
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
            world.AddComponent<svanes::ZOrder>(line->second, svanes::ZOrder{2});
        }
        world.AddComponent<svanes::SolidShape>(
            line->second, svanes::SolidShape{.color = TeamColor(team),
                                             .geometry = std::move(outline)});
    }
    rendered_territory = owners;
    rendered_territory_border_width = width;
}

void MarchingOrdersClient::Update(const svanes::ClientFrameContext &context) {
    UpdateCamera(context);
    for (const auto &city : city_images) {
        city.UpdateZoom(context.world, context.camera);
    }
    const auto messages = context.network.PollMessages();
    const svanes::NetworkMessage *latest_snapshot = nullptr;
    for (const auto &message : messages) {
        svanes::MessageReader reader(message);
        if (reader.ReadUint8() == kNuclearImpactMessage) {
            const svanes::Vector2D position{reader.ReadFloat32(),
                                            reader.ReadFloat32()};
            if (reader.Remaining() == 0 &&
                scenario.GetTerrain().CellAt(position)) {
                nuclear_flashes.Add(context.world, position);
            }
        } else {
            latest_snapshot = &message;
        }
    }
    nuclear_flashes.Update(context);
    bool received_snapshot = false;
    if (latest_snapshot) {
        svanes::MessageReader reader(*latest_snapshot);
        const bool started = reader.ReadBool();
        const auto name_count = reader.ReadUint32();
        std::map<std::uint32_t, std::string> names;
        for (std::uint32_t index = 0; index < name_count; ++index) {
            const auto id = reader.ReadUint32();
            auto name = reader.ReadText();
            if (name.empty() ||
                (!started && name.size() > kMaxPlayerNameLength) ||
                !names.emplace(id, std::move(name)).second) {
                throw std::invalid_argument("Invalid player list.");
            }
        }
        player_names.swap(names);
        if (started) {
            const auto result_count = reader.ReadUint32();
            if (result_count != 0 && result_count != player_names.size()) {
                throw std::invalid_argument("Invalid scoreboard size.");
            }
            std::vector<std::uint32_t> results;
            for (std::uint32_t index = 0; index < result_count; ++index) {
                const auto id = reader.ReadUint32();
                if (!player_names.contains(id) ||
                    std::find(results.begin(), results.end(), id) !=
                        results.end()) {
                    throw std::invalid_argument("Invalid scoreboard player.");
                }
                results.push_back(id);
            }
            scenario.ApplySnapshot(reader.ReadBytes(reader.Remaining()));
            if (!match_started) {
                lobby_menu.Close(context.world);
                match_started = true;
            }
            if (!results.empty() && elimination_order.empty()) {
                lobby_menu.Initialize(
                    context.world,
                    context.world.GetComponent<svanes::TextLabel>(money_label)
                        .font);
            }
            elimination_order = std::move(results);
            if (city_images.empty()) {
                const auto &cities = scenario.GetCities();
                city_images.reserve(cities.size());
                building_images.reserve(cities.size());
                for (const auto &city : cities) {
                    city_images.emplace_back(context.world, *textures,
                                             scenario.GetTerrain(),
                                             city.position);
                    auto &images = building_images.emplace_back();
                    images.reserve(city.buildings.size());
                    for (const auto &building : city.buildings) {
                        images.emplace_back(context.world, building,
                                            city.position);
                    }
                }
            }
            UpdateScenarioView(context.world);
            received_snapshot = true;
        } else if (!match_started) {
            lobby_cities = reader.ReadUint32();
            // Validate each seat's AI against the choices in the same snapshot.
            const auto ai_count = reader.ReadUint32();
            std::vector<std::string> ai_names;
            for (std::uint32_t index = 0; index < ai_count; ++index) {
                auto name = reader.ReadText();
                if (name.empty() ||
                    std::ranges::find(ai_names, name) != ai_names.end()) {
                    throw std::invalid_argument("Invalid lobby AI name.");
                }
                ai_names.push_back(std::move(name));
            }
            const auto slot_count = reader.ReadUint32();
            std::vector<LobbySlot> slots;
            for (std::uint32_t index = 0; index < slot_count; ++index) {
                const bool occupied = reader.ReadBool();
                const auto id = reader.ReadUint32();
                auto bot_name = reader.ReadText();
                if ((occupied &&
                     (!bot_name.empty() || !player_names.contains(id))) ||
                    (!occupied && id != 0) ||
                    (!bot_name.empty() &&
                     std::ranges::find(ai_names, bot_name) == ai_names.end())) {
                    throw std::invalid_argument("Invalid lobby slot.");
                }
                slots.push_back(
                    {.player = occupied ? std::optional{id} : std::nullopt,
                     .bot_name = std::move(bot_name)});
            }
            const auto count = CountLobbyPlayers(slots);
            if (reader.Remaining() != 0 || lobby_cities < count ||
                lobby_cities > kMaxCities) {
                throw std::invalid_argument(
                    "Lobby snapshot has unexpected data.");
            }
            lobby_slots.swap(slots);
            lobby_ai_names.swap(ai_names);
        }
    }
    if (context.input.WasPressed(svanes::Key::Escape)) {
        quit = true;
    }
    if (!match_started) {
        lobby_menu.Update(context, player_names, lobby_slots, lobby_ai_names,
                          lobby_cities, client_id, spectator);
        return;
    }
    UpdateTerritoryView(context, received_snapshot);
    if (!elimination_order.empty()) {
        if (lobby_menu.UpdateScoreboard(context, player_names,
                                        elimination_order)) {
            context.network.Disconnect();
            quit = true;
        }
        return;
    }

    // Camera and view updates are shared by players and spectators.
    if (spectator) {
        return;
    }

    const auto previous_building = building_menu.SelectedBuilding();
    const bool menu_consumed_input = building_menu.Update(
        context, scenario.GetCities(), client_id,
        context.world.GetComponent<svanes::TextLabel>(money_label).font);
    const auto selected_building = building_menu.SelectedBuilding();
    if (selected_building != previous_building) {
        if (previous_building) {
            const auto [city, building] = *previous_building;
            building_images[city][building].SetSelected(context.world, false);
        }
        if (selected_building) {
            const auto [city, building] = *selected_building;
            building_images[city][building].SetSelected(context.world, true);
        }
    }
    if (menu_consumed_input) {
        return;
    }

    const auto &units = scenario.GetUnits();
    control_groups.Update(context, units, unit_images, client_id, selection);

    const auto mouse = context.input.MousePosition();
    const auto position =
        context.camera.ScreenToWorld({mouse.x, mouse.y, 0.0F, 0.0F});
    selection.Update(context, units, unit_images, client_id,
                     {position.x, position.y});
    const bool select_all_in_view =
        context.input.WasTriggered(kSelectAllInView);
    if (select_all_in_view ||
        context.input.WasTriggered(kSelectSameTypesLeft) ||
        context.input.WasTriggered(kSelectSameTypesRight)) {
        selection.SelectInView(context, units, unit_images, client_id,
                               !select_all_in_view);
    }
    if (context.network.IsConnected() &&
        context.input.WasPressed(svanes::Key::P)) {
        const SpawnOrder order{.position = {position.x, position.y},
                               .type = next_spawn_type};
        context.network.Send(order.Encode());
        auto next = std::to_underlying(next_spawn_type) + 1;
        // Missiles can only be produced and launched by a silo.
        if (next == std::to_underlying(UnitType::NuclearMissile)) {
            ++next;
        }
        next_spawn_type =
            static_cast<UnitType>(next % std::to_underlying(UnitType::Count));
    }
    const auto selected = selection.SelectedUnits();
    if (const auto click =
            line_move.Update(context, selected, {position.x, position.y})) {
        std::optional<svanes::Entity> target;
        for (const auto &[id, image] : unit_images) {
            const auto &unit = units.at(id);
            // Missile targets are selected through silos, not unit pursuit.
            // Ships cannot be attacked, so a click on one is a move order.
            if (unit.team != client_id &&
                unit.type != UnitType::NuclearMissile &&
                unit.type != UnitType::Ship &&
                image.Contains(context.world, *click)) {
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
                 MakeFormationMoveOrders(selected, *click)) {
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
