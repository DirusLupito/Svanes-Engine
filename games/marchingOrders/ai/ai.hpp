#pragma once

#include "../scenario.hpp"

#include <cstdint>
#include <string_view>
#include <variant>
#include <vector>

namespace marching_orders {

// An order that an AI can issue to a unit or production facility.
using AIOrder = std::variant<MoveOrder, ProductionOrder>;

/**
 * Represents an AI that can issue orders to units and production facilities.
 * An AI shall command a team and attempt to some arbitrary objective, specified
 * by the implementation of this virtual class. All AIs implementing this
 * interface need not have the same information restrictions as a human player,
 * though such restrictions are encouraged to make the AI more fair.
 */
class AI {
public:
    virtual ~AI() = default;

    /**
     * Identifies this AI type in the lobby and match roster.
     *
     * @return The unique, nonempty display name for this AI type. The
     * referenced text must remain valid for the lifetime of the program.
     */
    virtual std::string_view Name() const = 0;

    /**
     * Decides which orders to issue on this AI tick.
     *
     * @param scenario The current match state.
     * @param team The team issuing the orders.
     * @return The orders to execute in list order.
     */
    virtual std::vector<AIOrder> Tick(const Scenario &scenario,
                                      std::uint32_t team) = 0;
};

} // namespace marching_orders
