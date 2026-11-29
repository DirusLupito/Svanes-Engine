#include "../unit.hpp"

#include <svanes/geometry/geometry.hpp>
#include <svanes/registry.hpp>

#include <cmath>
#include <limits>

namespace marching_orders {

void Unit::UpdateInfantryCombat(svanes::Registry &world) {
    if (mode != UnitMode::Defending || current_health <= 0.0F) {
        return;
    }
    auto &pose = world.GetComponent<svanes::Transform>(entity);
    const auto distance_to_enemy = [&](svanes::Entity candidate) {
        if (candidate == entity || !world.HasComponent<Unit>(candidate)) {
            return std::numeric_limits<float>::infinity();
        }
        const auto &other = world.GetComponent<Unit>(candidate);
        if (other.team == team || other.current_health <= 0.0F) {
            return std::numeric_limits<float>::infinity();
        }
        const auto &other_pose =
            world.GetComponent<svanes::Transform>(candidate);
        return std::hypot(other_pose.x - pose.x, other_pose.y - pose.y);
    };
    if (combat_target &&
        distance_to_enemy(*combat_target) > rules.attack_range) {
        pose.rotation = defense_heading;
        combat_target.reset();
    }
    if (!combat_target) {
        float nearest = rules.attack_range;
        world.ForEach<Unit>([&](svanes::Entity candidate, const Unit &) {
            const float distance = distance_to_enemy(candidate);
            if (distance <= nearest && (!combat_target || distance < nearest ||
                                        candidate < *combat_target)) {
                combat_target = candidate;
                nearest = distance;
            }
        });
        if (combat_target) {
            defense_heading = pose.rotation;
        }
    }
    if (combat_target) {
        const auto &target_pose =
            world.GetComponent<svanes::Transform>(*combat_target);
        const float dx = target_pose.x - pose.x;
        const float dy = target_pose.y - pose.y;
        if (dx != 0.0F || dy != 0.0F) {
            pose.rotation = std::atan2(dy, dx);
        }
    }
}

}
