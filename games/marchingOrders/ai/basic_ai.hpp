#pragma once

#include "ai.hpp"

#include <svanes/memory/object_pool.hpp>

#include <map>

namespace marching_orders {

/**
 * A basic AI that builds infantry first and spends its remaining budget on
 * armor. It assigns one unit to defend each city it owns as units become
 * available. It sends each remaining unit toward its nearest neutral or
 * enemy-held city.
 */
class BasicAI final : public AI {
public:
    // Name used to select and identify this AI in the lobby.
    static constexpr std::string_view kName = "Basic AI";

    /**
     * Identifies this controller in the lobby and match roster.
     *
     * @return The basic AI's display name.
     */
    std::string_view Name() const override;

    /**
     * Given the current state of the game, issues orders to units and
     * production facilities.
     *
     * @param scenario The current match state.
     * @param team The team issuing the orders.
     * @return Production orders and any new movement orders for the team.
     */
    std::vector<AIOrder> Tick(const Scenario &scenario,
                              std::uint32_t team) override;

private:
    /**
     * Records the city and role assigned to a unit.
     *
     * FIELDS:
     * - city is the destination's index in the scenario's city roster.
     * - garrison indicates whether the unit is reserved to hold the city.
     */
    struct Assignment {
        std::uint32_t city;
        bool garrison;
    };

    /**
     * Records a unit's assignment and orders movement when its destination
     * changes.
     *
     * @param unit The assigned unit's entity ID.
     * @param next The city and role to assign.
     * @param destination The assigned city's position in world coordinates.
     * @param orders The orders to append to for this tick.
     */
    void Assign(svanes::Entity unit, Assignment next,
                svanes::Vector2D destination, std::vector<AIOrder> &orders);

    // Storage for unit assignments.
    svanes::ObjectPool<Assignment> assignment_pool{16};

    // Current unit assignments, keyed by entity ID.
    std::map<svanes::Entity, svanes::ObjectPool<Assignment>::Pointer>
        assignments;
};

} // namespace marching_orders
