add_library(svanes_marching_orders_common STATIC
    building.cpp
    building.hpp
    city.cpp
    city.hpp
    economy_system.cpp
    economy_system.hpp
    match_setup.cpp
    match_setup.hpp
    scenario.cpp
    scenario.hpp
    supply_system.cpp
    supply_system.hpp
    terrain.cpp
    terrain.hpp
    terrain_pathfinding.cpp
    terrain_pathfinding.hpp
    unit.cpp
    unit.hpp
    units/armor.hpp
    units/commander.cpp
    units/commander.hpp
    units/direct_combat.cpp
    units/field_artillery.hpp
    units/infantry.hpp
    units/mechanized_infantry.hpp
    units/nuclear_missile.hpp
    units/recon.hpp
    utils/influence_map.cpp
    utils/influence_map.hpp
)
target_link_libraries(svanes_marching_orders_common PUBLIC Svanes::Engine)

add_executable(svanes_game_marching_orders
    buildings/barracks.cpp
    buildings/barracks.hpp
    buildings/factory.cpp
    buildings/factory.hpp
    buildings/nuclear_silo.cpp
    buildings/nuclear_silo.hpp
    client/building_image.cpp
    client/building_image.hpp
    client/building_menu.cpp
    client/building_menu.hpp
    client/city_image.cpp
    client/city_image.hpp
    client/client_main.cpp
    client/control_groups.cpp
    client/control_groups.hpp
    client/FogOfWar.cpp
    client/FogOfWar.hpp
    client/line_move.cpp
    client/line_move.hpp
    client/lobby_menu.cpp
    client/lobby_menu.hpp
    client/marching_orders_client.cpp
    client/marching_orders_client.hpp
    client/move_formation.cpp
    client/move_formation.hpp
    client/terrain_image.cpp
    client/terrain_image.hpp
    client/unit_image.cpp
    client/unit_image.hpp
    client/unit_selection.cpp
    client/unit_selection.hpp
    units/armor.cpp
    units/field_artillery.cpp
    units/infantry.cpp
    units/mechanized_infantry.cpp
    units/nuclear_missile.cpp
    units/recon.cpp
)
target_link_libraries(svanes_game_marching_orders PRIVATE svanes_marching_orders_common)
svanes_game_package(svanes_game_marching_orders marchingOrders marchingOrders marchingOrders)

add_executable(svanes_game_marching_orders_server
    ai/ai.hpp
    ai/basic_ai.cpp
    ai/basic_ai.hpp
    ai/idle_ai.cpp
    ai/idle_ai.hpp
    server/server_main.cpp
    server/marching_orders_server.cpp
    server/marching_orders_server.hpp
)
target_link_libraries(svanes_game_marching_orders_server PRIVATE svanes_marching_orders_common)
add_dependencies(svanes_game_marching_orders_server svanes_game_marching_orders_assets)
