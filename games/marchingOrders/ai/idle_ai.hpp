#pragma once

#include "ai.hpp"

namespace marching_orders {

/**
 * Defines an AI which issues no orders, leaving its units idle.
 */
class IdleAI final : public AI {
public:
    /**
     * Identifies the idle AI in the lobby and match roster.
     *
     * @return The display name used to select and identify idle bots.
     */
    std::string_view Name() const override;

    /**
     * Returns an empty order list for the team's tick.
     *
     * @param scenario The current match state.
     * @param team The idle team's ID.
     *
     * @return An empty order list.
     */
    std::vector<AIOrder> Tick(const Scenario &scenario,
                              std::uint32_t team) override;
};

} // namespace marching_orders
