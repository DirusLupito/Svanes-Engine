#include "../match_setup.hpp"
#include "marching_orders_server.hpp"

#include <svanes/network/clientserver/network_server.hpp>

#include <charconv>
#include <cstdint>
#include <iostream>
#include <string_view>
#include <system_error>

int main(int argc, char *argv[]) {
    const auto usage = [] {
        std::cerr << "Usage: marching_orders_server [player count] [listen "
                     "IPv4:port]\n";
        return 1;
    };
    if (argc > 3) {
        return usage();
    }

    std::uint32_t player_count = 10;
    if (argc >= 2) {
        const std::string_view text = argv[1];
        const auto [end, error] = std::from_chars(
            text.data(), text.data() + text.size(), player_count);
        if (error != std::errc{} || end != text.data() + text.size() ||
            player_count == 0 || player_count > marching_orders::kMaxCities) {
            return usage();
        }
    }

    svanes::NetworkServer application;
    marching_orders::MarchingOrdersServer server(player_count);
    application.Listen(argc == 3 ? argv[2] : "127.0.0.1:5811");
    return application.run(server);
}
