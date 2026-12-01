#include "idle_ai.hpp"

namespace marching_orders {

std::string_view IdleAI::Name() const { return "Idle AI"; }

std::vector<AIOrder> IdleAI::Tick(const Scenario &, std::uint32_t) {
    return {};
}

} // namespace marching_orders
