#pragma once

#include "../match_setup.hpp"

#include <svanes/MenuUtilities/font_manager.hpp>
#include <svanes/entity.hpp>

#include <array>
#include <cstdint>
#include <map>
#include <optional>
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
     * Creates the lobby menu's render entities.
     *
     * @param world The registry that holds the menu's render entities.
     * @param font The font used for text on the lobby menu.
     */
    void Initialize(svanes::Registry &world, svanes::FontHandle font);

    /**
     * Updates the lobby display and handles match setup input.
     *
     * @param context The input, camera, registry, and network for this frame.
     * @param players Human display names keyed by client ID.
     * @param slots The seats and their current owners or AI selections.
     * @param ai_names The names of the controllers offered by the server.
     * @param city_count The server's selected number of cities for the match.
     * @param local_player The local client's ID.
     * @param spectator Whether the local client is spectating.
     */
    void Update(const svanes::ClientFrameContext &context,
                const std::map<std::uint32_t, std::string> &players,
                std::span<const LobbySlot> slots,
                std::span<const std::string> ai_names, std::uint32_t city_count,
                std::uint32_t local_player, bool spectator);

    /**
     * Displays the final standings and handles the disconnect button.
     *
     * @param context The input, camera, and registry for this frame.
     * @param players Display names keyed by team ID.
     * @param elimination_order The team IDs in elimination order, with the
     * winner last.
     *
     * @return True if the player clicked Disconnect.
     */
    bool UpdateScoreboard(const svanes::ClientFrameContext &context,
                          const std::map<std::uint32_t, std::string> &players,
                          std::span<const std::uint32_t> elimination_order);

    /**
     * Destroys the lobby menu's render entities and clears the open dropdown.
     *
     * @param world The registry containing the menu.
     */
    void Close(svanes::Registry &world);

private:
    /**
     * Displays the AI choices for a lobby seat and handles their selection.
     *
     * @param context The input, camera, registry, and network for this frame.
     * @param slots The seats and their current owners or AI selections.
     * @param ai_names The names of the controllers offered by the server.
     * @param editable Whether the local player can configure AI seats.
     * @return True if a click opened, dismissed, or made a choice in the list.
     */
    bool UpdateBotDropdown(const svanes::ClientFrameContext &context,
                           std::span<const LobbySlot> slots,
                           std::span<const std::string> ai_names,
                           bool editable);

    /**
     * Updates the lobby seat labels and handles editing the local name.
     *
     * @param context The input, camera, registry, and network for this frame.
     * @param players Human display names keyed by client ID.
     * @param slots The seats and their current owners or AI selections.
     * @param local_player The local client's ID.
     * @param spectator Whether the local client is spectating.
     * @param ai_count The number of controllers offered by the server.
     * @param clicked Whether the player clicked and the dropdown left the
     * click available to the roster.
     */
    void UpdatePlayers(const svanes::ClientFrameContext &context,
                       const std::map<std::uint32_t, std::string> &players,
                       std::span<const LobbySlot> slots,
                       std::uint32_t local_player, bool spectator,
                       std::size_t ai_count, bool clicked);

    // All shapes used to construct the menu
    std::array<svanes::Entity, 5> shapes{};

    // All labels displayed on the menu
    std::array<svanes::Entity, 6> labels{};

    /**
     * Holds the render layers for one lobby seat.
     *
     * FIELDS:
     * - label is the entity showing the seat's occupant or AI setting.
     * - selector is the entity drawing the editable AI field's background.
     */
    struct PlayerRow {
        svanes::Entity label;
        svanes::Entity selector;
    };

    // Render layers for each seat, in lobby order.
    std::vector<PlayerRow> player_rows;

    // Index of the seat with its AI dropdown open, if any.
    std::optional<std::size_t> open_bot_slot;

    // Rectangle behind the open list of AI choices.
    svanes::Entity bot_dropdown_background{};

    // One label per option in the open AI dropdown.
    std::vector<svanes::Entity> bot_dropdown_labels;

    // The draft of the local player's name while editing it.
    std::string name_draft;

    // Whether the local player is currently editing their name.
    bool editing_name = false;

    // The value of the city selection slider, to be used to determine city
    // count.
    std::uint32_t slider_value = 0;

    // Bool indicating whether the slider is currently being adjusted.
    bool dragging = false;
};

} // namespace marching_orders
