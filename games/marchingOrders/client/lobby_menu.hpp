#pragma once

#include "../match_setup.hpp"

#include <svanes/MenuUtilities/font_manager.hpp>
#include <svanes/entity.hpp>

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace svanes {
struct ClientFrameContext;
class Registry;
} // namespace svanes

namespace marching_orders {

/**
 * Class for the lobby menu that is shown before a match starts.
 */
class LobbyMenu {
public:
    /**
     * Initializes a menu that players will see as they wait for others to join
     * the match.
     *
     * @param world The game registry for the world that the map will be shown
     * in.
     * @param font The font used for text on the lobby menu.
     */
    void Initialize(svanes::Registry &world, svanes::FontHandle font);

    /**
     * Handles menu input as well as updating relevant information shown on the
     * menu.
     *
     * @param context The game context that the menu will use for input.
     * @param city_count The number of cities to be created for this match
     * @param spectator Indicates if a joining player should be a spectator and
     * thus not have access to setup controls.
     */
    void Update(const svanes::ClientFrameContext &context,
                const std::map<std::uint32_t, std::string> &players,
                std::span<const LobbySlot> slots, std::uint32_t city_count,
                std::uint32_t local_player, bool spectator);

    /**
     * Builds a scoreboard to show in a game over screen.
     * 
     * @param context The game context that the menu will use for drawing the scoreboard.
     * @param players The list of players in the match for display.
     * @param elimination_order List containing the IDs of players in the order that they were eliminated.
     */
    bool UpdateScoreboard(const svanes::ClientFrameContext &context,
                          const std::map<std::uint32_t, std::string> &players,
                          std::span<const std::uint32_t> elimination_order);

    /**
     * Handles closing the menu on match start.
     *
     * @param world The registry containing the menu.
     */
    void Close(svanes::Registry &world);

private:
    /**
     * Handles updating the player roster for the lobby.
     *
     * @param context The game context that the player menu will use for input.
     * @param players List of human player IDs and their names
     * @param slots List of lobby slots, including human occupied, bot occupied,
     * and empty slots
     * @param local_player A given clients player ID
     * @param spectator Indicates whether this client is a spectator or not
     */
    void UpdatePlayers(const svanes::ClientFrameContext &context,
                       const std::map<std::uint32_t, std::string> &players,
                       std::span<const LobbySlot> slots,
                       std::uint32_t local_player, bool spectator);

    // All shapes used to construct the menu
    std::array<svanes::Entity, 5> shapes{};

    // All labels displayed on the menu
    std::array<svanes::Entity, 6> labels{};

    struct PlayerRow {
        svanes::Entity label;
        svanes::Entity checkbox;
    };

    std::vector<PlayerRow> player_rows;
    std::string name_draft;
    bool editing_name = false;

    // The value of the city selection slider, to be used to determine city
    // count.
    std::uint32_t slider_value = 0;

    // Bool indicating whether the slider is currently being adjusted.
    bool dragging = false;
};

} // namespace marching_orders
