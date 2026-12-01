#include "marching_orders_server.hpp"
#include "../match_setup.hpp"

#include <svanes/collision_pass.hpp>
#include <svanes/events/collision_event.hpp>
#include <svanes/events/event_handler_wrapper.hpp>
#include <svanes/events/event_manager.hpp>
#include <svanes/network/message_serialization.hpp>
#include <svanes/physics_system.hpp>
#include <svanes/registry.hpp>
#include <svanes/timeline_system.hpp>

#include <algorithm>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <utility>

namespace marching_orders {

MarchingOrdersServer::MarchingOrdersServer(std::uint32_t player_count)
    : slots(player_count) {}

void MarchingOrdersServer::ClampCityCount() {
    const auto count = CountLobbyPlayers(slots);
    if (city_count == 0) {
        city_count = 2 * count;
    }
    city_count = std::clamp(city_count, count, 3 * count);
}

void MarchingOrdersServer::Initialize(svanes::ServerContext &context) {
    context.events.Subscribe(
        std::make_unique<svanes::EventHandlerWrapper<svanes::CollisionEvent>>(
            [&world = context.world](const svanes::CollisionEvent &event) {
                const auto &pair = event.collision;
                if (!world.HasComponent<Unit>(pair.a) ||
                    !world.HasComponent<Unit>(pair.b)) {
                    return;
                }
                auto &a = world.GetComponent<Unit>(pair.a);
                auto &b = world.GetComponent<Unit>(pair.b);
                for (const auto &contact : pair.collisions) {
                    a.ResolveCollision(world, b, contact,
                                       svanes::DefaultPhysicsStepTics);
                }
            }));
    std::cout << "Hello, world! marchingOrders server.\n" << std::flush;
}

svanes::JoinResponse MarchingOrdersServer::HandleJoinRequest(
    const svanes::ServerJoinContext &context) {
    const auto slot =
        std::find_if(slots.begin(), slots.end(),
                     [](const LobbySlot &entry) { return !entry.player; });
    const bool spectator = scenario || slot == slots.end();
    if (spectator) {
        spectators.insert(context.client);
    } else {
        slot->player = context.client;
        slot->bot = false;
        player_names.emplace(context.client,
                             "PLAYER " + std::to_string(context.client));
        ClampCityCount();
    }
    std::cout << "Accepting marchingOrders client " << context.client
              << (spectator ? " as a spectator" : "") << ".\n"
              << std::flush;
    svanes::MessageWriter writer;
    writer.WriteBool(spectator);
    return {.accepted = true, .message = writer.Finish()};
}

void MarchingOrdersServer::HandleDisconnect(svanes::Registry &,
                                            svanes::ClientId client) {
    spectators.erase(client);
    if (!scenario) {
        player_names.erase(client);
        for (auto &slot : slots) {
            if (slot.player == client) {
                slot.player.reset();
            }
        }
        ClampCityCount();
    }
    std::cout << "marchingOrders client " << client << " disconnected.\n"
              << std::flush;
}

void MarchingOrdersServer::Update(const svanes::ServerUpdateContext &context) {
    for (const auto &input : context.network.PollInputs()) {
        try {
            if (spectators.contains(input.client)) {
                throw std::invalid_argument("Spectators cannot issue orders.");
            }
            if (match_over ||
                std::find(elimination_order.begin(), elimination_order.end(),
                          input.client) != elimination_order.end()) {
                throw std::invalid_argument(
                    "Player can no longer issue orders.");
            }
            svanes::MessageReader reader(input.message);
            const auto type = static_cast<OrderType>(reader.ReadUint8());
            if (!scenario && type != OrderType::Start &&
                type != OrderType::SetCityCount &&
                type != OrderType::RenamePlayer && type != OrderType::SetBot) {
                throw std::invalid_argument("The match has not started.");
            }
            switch (type) {
            case OrderType::SetBot: {
                if (scenario || !player_names.contains(input.client)) {
                    throw std::invalid_argument(
                        "Client cannot change bot slots.");
                }
                const auto index = reader.ReadUint32();
                const bool bot = reader.ReadBool();
                if (reader.Remaining() != 0 || index >= slots.size() ||
                    slots[index].player) {
                    throw std::invalid_argument(
                        "Bot checkbox requires an empty slot.");
                }
                slots[index].bot = bot;
                ClampCityCount();
                break;
            }
            case OrderType::RenamePlayer: {
                if (scenario || !player_names.contains(input.client)) {
                    throw std::invalid_argument(
                        "Client cannot rename a lobby player.");
                }
                auto name = reader.ReadText();
                if (reader.Remaining() != 0 || name.empty() ||
                    name.size() > kMaxPlayerNameLength || name.front() == ' ' ||
                    name.back() == ' ' ||
                    !std::all_of(name.begin(), name.end(), [](char character) {
                        return (character >= 'A' && character <= 'Z') ||
                               (character >= '0' && character <= '9') ||
                               character == ' ';
                    })) {
                    throw std::invalid_argument("Invalid player name.");
                }
                player_names.at(input.client) = std::move(name);
                break;
            }
            case OrderType::SetCityCount: {
                if (scenario || !player_names.contains(input.client)) {
                    throw std::invalid_argument(
                        "Client cannot change lobby settings.");
                }
                const auto requested = reader.ReadUint32();
                const auto count = CountLobbyPlayers(slots);
                if (reader.Remaining() != 0 || requested < count ||
                    requested > 3 * count) {
                    throw std::invalid_argument(
                        "City count is outside the lobby range.");
                }
                city_count = requested;
                break;
            }
            case OrderType::Start: {
                if (reader.Remaining() != 0 ||
                    !player_names.contains(input.client)) {
                    throw std::invalid_argument("Invalid match start request.");
                }
                if (!scenario) {
                    scenario = CreateMatch(Terrain::Get(), context.world, slots,
                                           city_count);
                    for (std::size_t index = 0; index < slots.size(); ++index) {
                        if (slots[index].bot_team) {
                            player_names.emplace(*slots[index].bot_team,
                                                 "BOT " +
                                                     std::to_string(index + 1));
                        }
                    }
                }
                break;
            }
            case OrderType::Move: {
                const auto order = MoveOrder::Decode(input.message);
                const auto &units = scenario->GetUnits();
                const auto unit = units.find(order.unit);
                if (unit != units.end() && unit->second.team != input.client) {
                    throw std::invalid_argument(
                        "Unit does not belong to this client's team.");
                }
                if (!scenario->MoveUnit(order)) {
                    std::cerr << "Client " << input.client
                              << " ordered an unknown unit " << order.unit
                              << ".\n";
                }
                break;
            }
            case OrderType::Pursue: {
                const auto order = PursueOrder::Decode(input.message);
                const auto &units = scenario->GetUnits();
                const auto unit = units.find(order.unit);
                if (unit != units.end() && unit->second.team != input.client) {
                    throw std::invalid_argument(
                        "Unit does not belong to this client's team.");
                }
                if (!scenario->PursueUnit(order)) {
                    std::cerr << "Client " << input.client
                              << " ordered an unknown unit " << order.unit
                              << ".\n";
                }
                break;
            }
            case OrderType::Spawn: {
                const auto order = SpawnOrder::Decode(input.message);
                // The sender's client ID determines which team owns the unit.
                scenario->SpawnUnit(order.position, order.type, input.client);
                break;
            }
            case OrderType::Produce: {
                const auto order = ProductionOrder::Decode(input.message);
                scenario->QueueProduction(order, input.client);
                break;
            }
            default:
                throw std::invalid_argument("Unknown order type.");
            }
        } catch (const std::invalid_argument &error) {
            std::cerr << "Invalid order from client " << input.client << ": "
                      << error.what() << '\n';
        }
    }
}

void MarchingOrdersServer::PhysicsUpdate(
    const svanes::ServerPhysicsContext &context) {
    svanes::MessageWriter writer;
    writer.WriteBool(static_cast<bool>(scenario));
    writer.WriteUint32(static_cast<std::uint32_t>(player_names.size()));
    for (const auto &[id, name] : player_names) {
        writer.WriteUint32(id);
        writer.WriteText(name);
    }
    if (scenario) {
        if (!match_over) {
            const auto colliders = scenario->UpdateUnitMovement();
            if (colliders.size() > 1) {
                svanes::DetectEntityCollisions(context.world, colliders,
                                               context.events,
                                               context.parallel_for);
                context.events.DispatchEvents();
            }
            // Combat, territory, and the snapshot use the corrected unit positions.
            scenario->Advance(svanes::DefaultPhysicsStepTics);
            // Check for surviving players to determine if the match should end.
            std::set<svanes::ClientId> surviving;
            for (const auto &[id, unit] : scenario->GetUnits()) {
                if (unit.current_health > 0.0F) {
                    surviving.insert(unit.team);
                }
            }
            for (const auto &city : scenario->GetCities()) {
                if (city.owner) {
                    surviving.insert(*city.owner);
                }
            }
            for (const auto &[id, name] : player_names) {
                if (!surviving.contains(id) &&
                    std::find(elimination_order.begin(),
                              elimination_order.end(),
                              id) == elimination_order.end()) {
                    elimination_order.push_back(id);
                }
            }
            if (surviving.size() == 1) {
                elimination_order.push_back(*surviving.begin());
                match_over = true;
                for (const auto &[id, unit] : scenario->GetUnits()) {
                    context.world.GetComponent<svanes::Timeline>(id).Pause();
                }
            }
        }
        writer.WriteUint32(
            match_over ? static_cast<std::uint32_t>(elimination_order.size())
                       : 0);
        if (match_over) {
            for (const auto id : elimination_order) {
                writer.WriteUint32(id);
            }
        }
        const auto snapshot = scenario->MakeSnapshot();
        writer.WriteBytes(snapshot.bytes);
    } else {
        writer.WriteUint32(city_count);
        writer.WriteUint32(static_cast<std::uint32_t>(slots.size()));
        for (const auto &slot : slots) {
            writer.WriteBool(slot.player.has_value());
            writer.WriteUint32(slot.player.value_or(0));
            writer.WriteBool(slot.bot);
        }
    }
    context.network.Broadcast(writer.Finish());
}

} // namespace marching_orders
