#pragma once

#include <svanes/MenuUtilities/font_manager.hpp>
#include <svanes/entity.hpp>

#include <array>
#include <cstdint>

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
     * @param player_count The number of players that are currently connected to
     * the session.
     * @param spectator Indicates if a joining player should be a spectator and
     * thus not have access to setup controls.
     */
    void Update(const svanes::ClientFrameContext &context,
                std::uint32_t player_count, bool spectator);

    /**
     * Handles closing the menu on match start.
     *
     * @param world The registry containing the menu.
     */
    void Close(svanes::Registry &world);

private:
    // All shapes used to construct the menu
    std::array<svanes::Entity, 2> shapes{};

    // All labels displayed on the menu
    std::array<svanes::Entity, 3> labels{};
};

} // namespace marching_orders
