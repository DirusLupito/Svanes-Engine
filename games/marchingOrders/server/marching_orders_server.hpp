#pragma once

#include "../ai/ai.hpp"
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
     * Prepares a server with a fixed number of lobby seats.
     *
     * @param player_count The number of lobby seats offered to players.
     * @throws std::invalid_argument if player_count is outside the range from
     * 1 to kMaxCities, inclusive.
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

    /**
     * Issues a move order for a unit belonging to the ordering team.
     *
     * @param order The unit and destination.
     * @param team The team issuing the order.
     * @throws std::invalid_argument if the unit belongs to another team or
     * the destination is invalid.
     */
    void ApplyOrder(const MoveOrder &order, std::uint32_t team);

    /**
     * Adds a paid order to an owned facility's production queue.
     *
     * @param order The facility and unit type requested.
     * @param team The team issuing the order.
     * @throws std::invalid_argument if the team cannot place the order.
     */
    void ApplyOrder(const ProductionOrder &order, std::uint32_t team);

    /**
     * Advances the bots' shared tick and applies the orders they return.
     *
     * @param elapsed_tics The simulation time since the previous step.
     */
    void UpdateAI(svanes::TicCount elapsed_tics);

    // Simulation microseconds between AI ticks.
    static constexpr svanes::TicCount kAITickInterval =
        svanes::TicsPerSecond / 2;

    // Authoritative state of the game.
    std::unique_ptr<Scenario> scenario;

    // Controllers for the match's bot teams, keyed by team ID.
    std::map<std::uint32_t, std::unique_ptr<AI>> bots;

    // Simulation microseconds accumulated toward the next AI tick.
    svanes::TicCount elapsed_ai_tics = 0;

    // The list of seat states in the lobby.
    std::vector<LobbySlot> slots;

    // Display names for human clients, keyed by their network IDs.
    std::map<svanes::ClientId, std::string> player_names;
    std::vector<svanes::ClientId> elimination_order;
    bool match_over = false;

    // Client IDs admitted as spectators.
    std::set<svanes::ClientId> spectators;

    // The number of cities selected by the server for the match.
    std::uint32_t city_count = 0;
};

} // namespace marching_orders
