#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

namespace svanes {
class Registry;
}

namespace marching_orders {

class Scenario;
class Terrain;

inline constexpr std::size_t kMaxPlayerNameLength = 20;
/**
 * Represents one seat in the lobby and its assignment at match start.
 *
 * FIELDS:
 * - player is the human client's ID, or empty when no human holds the seat.
 * - bot indicates that the seat is marked for a bot.
 * - bot_team is the team assigned to a bot seat when the match starts.
 */
struct LobbySlot {
    std::optional<std::uint32_t> player;
    bool bot = false;
    std::optional<std::uint32_t> bot_team;
};

std::uint32_t CountLobbyPlayers(std::span<const LobbySlot> slots);

/**
 * Initializes the match, including creating cities, assigning starting cities
 * to players, and giving starting units. Assigns team IDs to bot seats once
 * the scenario is ready.
 *
 * @param terrain The terrain map of the world that is being initialized.
 * @param world The registry containing everything for the match being
 * initialized.
 * @param slots The lobby seats used to assign human and bot teams.
 * @param city_count The number of cities to be created for this match.
 *
 * @return The constructed game scenario.
 *
 * @throws std::invalid_argument if no seats are occupied or the city count
 * falls outside of the valid range.
 */
std::unique_ptr<Scenario> CreateMatch(const Terrain &terrain,
                                      svanes::Registry &world,
                                      std::span<LobbySlot> slots,
                                      std::uint32_t city_count);

} // namespace marching_orders
