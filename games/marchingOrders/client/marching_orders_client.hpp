#pragma once

#include "../match_setup.hpp"
#include "../scenario.hpp"
#include "building_image.hpp"
#include "building_menu.hpp"
#include "city_image.hpp"
#include "control_groups.hpp"
#include "line_move.hpp"
#include "lobby_menu.hpp"
#include "nuclear_flash.hpp"
#include "unit_image.hpp"
#include "unit_selection.hpp"

#include <svanes/entity.hpp>
#include <svanes/network/clientserver/IClient.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace marching_orders {

/**
 * Client implementation for the marchingOrders game.
 */
class MarchingOrdersClient final : public svanes::IClient {
public:
    /**
     * Initializes the client's local game state before the first frame.
     *
     * @param context The engine services and window dimensions provided for
     * client initialization.
     */
    void Initialize(svanes::ClientContext &context) override;

    /**
     * Creates the client's join request.
     *
     * @return The game-specific data to include in the engine's join request.
     */
    svanes::NetworkMessage CreateJoinRequest() override;

    /**
     * Handles the outcome of the attempt to join the game.
     *
     * @param result The server's response or the engine's timeout result.
     *
     * @throws std::runtime_error if the server rejects the request or the
     * join request times out.
     * @throws std::invalid_argument if the spectator flag is missing, invalid,
     * or followed by extra data.
     */
    void HandleJoinResult(const svanes::JoinResult &result) override;

    /**
     * Throws when an established connection to the server times out.
     *
     * @throws std::runtime_error to report the lost server connection.
     */
    void HandleDisconnect() override;

    /**
     * Processes player input and updates client-side game state before
     * rendering each frame.
     *
     * @param context The current frame's input and engine services.
     */
    void Update(const svanes::ClientFrameContext &context) override;

    /**
     * Reports whether the client has requested shutdown.
     *
     * @return True to end the frame loop, false to continue.
     */
    bool ShouldQuit() const override;

    /**
     * Provides the interval the engine uses to pace the client.
     *
     * @return The target interval between client frames, in microseconds.
     */
    svanes::TicCount GetFrameIntervalTics() const override;

private:
    /**
     * Applies camera movement and cursor-centered zoom to the player's view.
     *
     * @param context The input, camera, output size, and elapsed frame time.
     */
    void UpdateCamera(const svanes::ClientFrameContext &context);

    /**
     * Updates the client's view of the scenario.
     *
     * @param world The registry containing the client's render entities.
     */
    void UpdateScenarioView(svanes::Registry &world);

    /**
     * Rebuilds boundaries when cell ownership or the width needed to keep
     * them visible changes.
     *
     * @param context The camera and registry containing the territory outlines.
     * @param received_snapshot Whether this frame applied a scenario snapshot.
     */
    void UpdateTerritoryView(const svanes::ClientFrameContext &context,
                             bool received_snapshot);

    /**
     * Colors each city marker for its current owner.
     *
     * @param world The registry containing the city markers.
     *
     * @throws std::runtime_error if the number of cities differs from the
     * markers created from the first snapshot.
     */
    void UpdateCityView(svanes::Registry &world);

    /**
     * Colors building icons for the owners of their associated cities.
     *
     * @param world The registry containing the building icons.
     */
    void UpdateBuildingView(svanes::Registry &world);

    /**
     * Shows the player's money, or hides it for a team without any.
     *
     * @param world The registry containing the money label.
     */
    void UpdateMoneyView(svanes::Registry &world);

    // Match state received from the server.
    Scenario scenario{Terrain::Get()};

    // Local unit images keyed by the unit IDs used in orders and snapshots.
    // Units aboard ships are left out.
    std::map<svanes::Entity, UnitImage> unit_images;

    // Images of units aboard ships, drawn over their ships and keyed by the
    // cargo's unit ID.
    std::map<svanes::Entity, UnitImage> cargo_images;

    // The client's selection gestures and highlighted units.
    UnitSelection selection;

    // Saved selections assigned to the number keys.
    ControlGroups control_groups;

    // Right-button line move tracking and its preview.
    LineMove line_move;

    // Building selection, production, and silo targeting UI.
    BuildingMenu building_menu;

    // Client-side visuals for nuclear impacts.
    NuclearFlashes nuclear_flashes;

    // Lobby setup and seat selection UI.
    LobbyMenu lobby_menu;

    // Display names keyed by team ID. The match roster includes bots.
    std::map<std::uint32_t, std::string> player_names;

    // Seat assignments from the latest lobby snapshot, in server order.
    std::vector<LobbySlot> lobby_slots;

    // Display names of the controllers offered by the lobby server.
    std::vector<std::string> lobby_ai_names;

    // The number of cities selected by the server for the match.
    std::uint32_t lobby_cities = 0;

    // Whether the server has started the match and sent the first snapshot.
    bool match_started = false;
    std::vector<std::uint32_t> elimination_order;

    // The type requested by the next spawn, starting with infantry.
    UnitType next_spawn_type = UnitType::Infantry;

    // Client ID assigned at join. It also identifies the player's team.
    std::uint32_t client_id = 0;

    // Whether the server admitted this client as an observer.
    bool spectator = false;

    // Entity that draws each team's boundary, keyed by team ID.
    std::map<std::uint32_t, svanes::Entity> territory_lines;

    // Cell ownership used to build the displayed territory outlines.
    std::vector<TerritoryOwnership> rendered_territory;

    // Width of the displayed territory outlines in world units.
    float rendered_territory_border_width = 0.0F;

    // City markers in scenario city order.
    std::vector<CityImage> city_images;

    // Building icons grouped by their associated cities in scenario order.
    std::vector<std::vector<BuildingImage>> building_images;
    svanes::TextureManager *textures = nullptr;

    // Screen-space label used to display the local team's balance.
    svanes::Entity money_label{};

    // Entity that darkens the map between neighboring visibility samples.
    svanes::Entity fog_map_entity{};

    // Magnification relative to the view that fits the whole map.
    double zoom_factor = 1.0;

    // Set when the client is ready to exit the frame loop.
    bool quit = false;
};

} // namespace marching_orders
