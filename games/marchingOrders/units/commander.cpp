#include "commander.hpp"

#include <svanes/geometry/primitive_geometry.hpp>
#include <svanes/registry.hpp>

#include <cmath>

namespace marching_orders {

constexpr float kCommanderAuraRadius = 80.0F;
constexpr float kCommanderMoraleBonus = 20.0F;

float CommanderMoraleBonus(const svanes::Registry &world, const Unit &unit) {
    const auto &pose = world.GetComponent<svanes::Transform>(unit.GetEntity());
    float bonus = 0.0F;
    world.ForEach<Unit, svanes::Transform>(
        [&](svanes::Entity, const Unit &commander,
            const svanes::Transform &commander_pose) {
            if (bonus != 0.0F || commander.GetType() != UnitType::Commander ||
                commander.GetTeam() != unit.GetTeam() ||
                commander.GetCurrentHealth() <= 0.0F) {
                return;
            }
            if (std::hypot(commander_pose.x - pose.x,
                           commander_pose.y - pose.y) <= kCommanderAuraRadius) {
                bonus = kCommanderMoraleBonus;
            }
        });
    return bonus;
}

}
