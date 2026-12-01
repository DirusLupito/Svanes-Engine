#include "economy_system.hpp"

#include <stdexcept>

namespace marching_orders {

// Currency paid by each owned city at each income tick.
constexpr std::uint32_t kCityIncome = 10;

void EconomySystem::RegisterTeam(std::uint32_t team) {
    balances.try_emplace(team, 0);
}

void EconomySystem::Spend(std::uint32_t team, std::uint32_t amount) {
    const auto balance = balances.find(team);
    if (balance == balances.end() || balance->second < amount) {
        throw std::invalid_argument("Team cannot afford this purchase.");
    }
    balance->second -= amount;
}

void EconomySystem::Advance(std::span<const City> cities,
                            svanes::TicCount elapsed_tics) {
    if (elapsed_tics < tics_until_income) {
        tics_until_income -= elapsed_tics;
        return;
    }

    tics_until_income = kIncomeInterval;
    for (const auto &city : cities) {
        if (city.owner) {
            balances[*city.owner] += kCityIncome;
        }
    }
}

const std::map<std::uint32_t, std::uint32_t> &EconomySystem::Balances() const {
    return balances;
}

void EconomySystem::ReplaceBalances(
    std::map<std::uint32_t, std::uint32_t> balances) {
    this->balances.swap(balances);
}

} // namespace marching_orders
