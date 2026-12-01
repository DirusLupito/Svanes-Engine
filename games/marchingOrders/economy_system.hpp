#pragma once

#include "city.hpp"

#include <svanes/timeline_system.hpp>

#include <cstdint>
#include <map>
#include <span>

namespace marching_orders {

/**
 * Handles all economic aspects of the game.
 */
class EconomySystem {
public:
    /**
     * Opens a team balance at zero if the team has no existing balance.
     *
     * @param team The team whose balance to open.
     */
    void RegisterTeam(std::uint32_t team);

    void Spend(std::uint32_t team, std::uint32_t amount);

    /**
     * Advances the income timer and pays each owned city when a payment is
     * due.
     *
     * @param cities The cities and owners eligible for this payment.
     * @param elapsed_tics The elapsed simulation time in microseconds.
     */
    void Advance(std::span<const City> cities, svanes::TicCount elapsed_tics);

    /**
     * Provides the current team balances.
     *
     * @return Balances in game currency, keyed by team ID.
     */
    const std::map<std::uint32_t, std::uint32_t> &Balances() const;

    /**
     * Applies the balances from a validated match snapshot.
     *
     * @param balances The complete set of team balances to adopt.
     */
    void ReplaceBalances(std::map<std::uint32_t, std::uint32_t> balances);

private:
    // Simulation tics between city income payments.
    static constexpr svanes::TicCount kIncomeInterval = svanes::TicsPerSecond;

    // Currency balance for each team tracked by the match.
    std::map<std::uint32_t, std::uint32_t> balances;

    // Simulation tics remaining until cities next pay their owners.
    svanes::TicCount tics_until_income = kIncomeInterval;
};

} // namespace marching_orders
