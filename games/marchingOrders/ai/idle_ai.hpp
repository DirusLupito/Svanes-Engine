#pragma once

#include "ai.hpp"

namespace marching_orders {

/**
 * Defines an AI which issues no orders, leaving its units idle.
 */
class IdleAI final : public AI {
public:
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
