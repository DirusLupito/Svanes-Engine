#pragma once

#include "../match_setup.hpp"
#include "../scenario.hpp"

#include <svanes/network/clientserver/IServer.hpp>

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace marching_orders {

/**
 * Server implementation for the marchingOrders game.
 */
class MarchingOrdersServer final : public svanes::IServer {
public:
    /**
     * Prepares a server for a match with a fixed number of players.
     *
     * @param player_count The number of starting cities to place, one per
     * expected player.
     */
    explicit MarchingOrdersServer(std::uint32_t player_count);

    /**
     * Prepares the server for a game session.
     *
     * @param context The engine services and configuration provided for
     * server initialization.
     */
    void Initialize(svanes::ServerContext &context) override;

    /**
     * Admits a client, giving its team the next unclaimed city or making it a
     * spectator when every city is claimed.
     *
     * @param context The client's request and reserved ID.
     *
     * @return An acceptance whose message holds one bool that is true when the
     * client is a spectator.
     */
    svanes::JoinResponse
    HandleJoinRequest(const svanes::ServerJoinContext &context) override;

    /**
     * Handles the end of a client's session.
     *
     * @param world The server's registry.
     * @param client The ID of the disconnected client.
     */
    void HandleDisconnect(svanes::Registry &world,
                          svanes::ClientId client) override;

    /**
     * Runs one marchingOrders server update.
     *
     * @param context The engine services for this update.
     */
    void Update(const svanes::ServerUpdateContext &context) override;

    /**
     * Completes the scenario's physics step and publishes its state.
     *
     * @param context The engine services for the completed step.
     */
    void PhysicsUpdate(const svanes::ServerPhysicsContext &context) override;

private:
    void ClampCityCount();

    // Authoritative state of the game.
    std::unique_ptr<Scenario> scenario;

    std::vector<LobbySlot> slots;
    std::map<svanes::ClientId, std::string> player_names;
    std::vector<svanes::ClientId> elimination_order;
    bool match_over = false;

    // Client IDs admitted as spectators.
    std::set<svanes::ClientId> spectators;

    std::uint32_t city_count = 0;
};

} // namespace marching_orders
