#include "marching_orders_server.hpp"
#include "../match_setup.hpp"

#include <svanes/collision_pass.hpp>
#include <svanes/events/collision_event.hpp>
#include <svanes/events/event_handler_wrapper.hpp>
#include <svanes/events/event_manager.hpp>
#include <svanes/network/message_serialization.hpp>
#include <svanes/physics_system.hpp>
#include <svanes/registry.hpp>

#include <algorithm>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>

namespace marching_orders {

MarchingOrdersServer::MarchingOrdersServer(std::uint32_t player_count)
    : player_count(player_count) {}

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
    const bool spectator = scenario || players.size() >= player_count;
    if (spectator) {
        spectators.insert(context.client);
    } else {
        players.insert(context.client);
        const auto count = static_cast<std::uint32_t>(players.size());
        if (city_count == 0) {
            city_count = 2 * count;
        }
        city_count = std::clamp(city_count, count, 3 * count);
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
    players.erase(client);
    spectators.erase(client);
    if (!scenario) {
        const auto count = static_cast<std::uint32_t>(players.size());
        city_count = std::clamp(city_count, count, 3 * count);
    }
    std::cout << "marchingOrders client " << client << " disconnected.\n"
              << std::flush;
}

void MarchingOrdersServer::Update(const svanes::ServerUpdateContext &context) {
    for (const auto &input : context.network.PollInputs()) {
        try {
            svanes::MessageReader reader(input.message);
            const auto type = static_cast<OrderType>(reader.ReadUint8());
            if (!scenario && type != OrderType::Start &&
                type != OrderType::SetCityCount) {
                throw std::invalid_argument("The match has not started.");
            }
            switch (type) {
            case OrderType::SetCityCount: {
                if (scenario || !players.contains(input.client)) {
                    throw std::invalid_argument(
                        "Client cannot change lobby settings.");
                }
                const auto requested = reader.ReadUint32();
                if (reader.Remaining() != 0 || requested < players.size() ||
                    requested > 3 * players.size()) {
                    throw std::invalid_argument(
                        "City count is outside the lobby range.");
                }
                city_count = requested;
                break;
            }
            case OrderType::Start: {
                if (reader.Remaining() != 0 ||
                    !players.contains(input.client)) {
                    throw std::invalid_argument("Invalid match start request.");
                }
                if (!scenario) {
                    const std::vector<std::uint32_t> teams(players.begin(),
                                                           players.end());
                    scenario = CreateMatch(Terrain::Get(), context.world, teams,
                                           city_count);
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
                if (spectators.contains(input.client)) {
                    throw std::invalid_argument(
                        "Spectators cannot spawn units.");
                }

                // The sender's client ID determines which team owns the unit.
                scenario->SpawnUnit(order.position, order.type, input.client,
                                    order.purchase);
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
    if (scenario) {
        const auto colliders = scenario->UpdateUnitMovement();
        if (colliders.size() > 1) {
            svanes::DetectEntityCollisions(
                context.world, colliders, context.events, context.parallel_for);
            context.events.DispatchEvents();
        }
        // Combat, territory, and the snapshot use the corrected unit positions.
        scenario->Advance(svanes::DefaultPhysicsStepTics);
        const auto snapshot = scenario->MakeSnapshot();
        writer.WriteBytes(snapshot.bytes);
    } else {
        writer.WriteUint32(static_cast<std::uint32_t>(players.size()));
        writer.WriteUint32(city_count);
    }
    context.network.Broadcast(writer.Finish());
}

} // namespace marching_orders
