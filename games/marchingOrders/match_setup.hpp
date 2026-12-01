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
 * Represents one player slot in the lobby, including player name and whether
 * the player is a bot or not.
 */
struct LobbySlot {
    std::optional<std::uint32_t> player;
    bool bot = false;
};

std::uint32_t CountLobbyPlayers(std::span<const LobbySlot> slots);

/**
 * Initializes the match, including creating cities, assigning starting cities
 * to players, and giving starting units.
 *
 * @param terrain The terrain map of the world that is being initialized.
 * @param world The registry containing everything for the match being
 * initialized.
 * @param players The IDs of the players participating in the match.
 * @param city_count The number of cities to be created for this match.
 *
 * @return The constructed game scenario.
 *
 * @throws std::invalid_argument if the player list is empty or the city count
 * falls outside of the valid range.
 */
std::unique_ptr<Scenario> CreateMatch(const Terrain &terrain,
                                      svanes::Registry &world,
                                      std::span<const LobbySlot> slots,
                                      std::uint32_t city_count);

} // namespace marching_orders
