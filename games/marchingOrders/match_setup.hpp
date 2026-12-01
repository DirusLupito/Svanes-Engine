#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>

namespace svanes {
class Registry;
}

namespace marching_orders {

class Scenario;
class Terrain;

// Maximum length of a human lobby name, in ASCII characters.
inline constexpr std::size_t kMaxPlayerNameLength = 20;

// Maximum number of cities that can be selected for a match.
inline constexpr std::uint32_t kMaxCities = 100;

/**
 * Represents one seat in the lobby and its assignment at match start.
 *
 * FIELDS:
 * - player is the human client's ID, or empty when no human holds the seat.
 * - bot_name is the selected AI's display name, or empty when no AI is
 * selected.
 * - bot_team is the bot's team ID, assigned at match start for AI seats.
 */
struct LobbySlot {
    std::optional<std::uint32_t> player;
    std::string bot_name;
    std::optional<std::uint32_t> bot_team;
};

/**
 * Counts the lobby seats that will receive teams at match start.
 *
 * @param slots The lobby seats and their current assignments.
 * @return The number of seats held by a human or configured with an AI.
 */
std::uint32_t CountLobbyPlayers(std::span<const LobbySlot> slots);

/**
 * Initializes the match. Cities without a starting team keep one random
 * building, except that each coast keeps at least one dockyard if any of
 * its cities had one.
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
 * falls outside the range from occupied seats to kMaxCities, inclusive.
 * @throws std::runtime_error if the terrain cannot accommodate the cities.
 */
std::unique_ptr<Scenario> CreateMatch(const Terrain &terrain,
                                      svanes::Registry &world,
                                      std::span<LobbySlot> slots,
                                      std::uint32_t city_count);

} // namespace marching_orders
