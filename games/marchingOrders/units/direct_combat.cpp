#include "../unit.hpp"

#include <svanes/geometry/geometry.hpp>
#include <svanes/registry.hpp>

#include <cmath>
#include <limits>
#include <stdexcept>

namespace marching_orders {

void Unit::SetPursuit(svanes::Registry &world, svanes::Entity target) {
    if (current_health <= 0.0F) {
        throw std::invalid_argument("This unit cannot pursue enemies.");
    }
    if (!world.HasComponent<Unit>(target)) {
        throw std::invalid_argument("Pursuit target does not exist.");
    }
    const auto &enemy = world.GetComponent<Unit>(target);
    if (enemy.team == team || enemy.current_health <= 0.0F) {
        throw std::invalid_argument("Pursuit requires a living enemy target.");
    }
    combat_target = target;
    mode = UnitMode::Pursuing;
    path.clear();
    UpdateDirectCombat(world);
}

void Unit::UpdateDirectCombat(svanes::Registry &world) {
    if (mode == UnitMode::Moving || current_health <= 0.0F) {
        return;
    }
    auto &pose = world.GetComponent<svanes::Transform>(entity);

    // Distance to a living enemy. Infinity marks an invalid target.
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
    if (mode == UnitMode::Pursuing) {
        if (!combat_target ||
            !std::isfinite(distance_to_enemy(*combat_target))) {
            combat_target.reset();
            mode = UnitMode::Defending;
            path.clear();
            UpdateVelocity(world);
            return;
        }
    } else {
        if (combat_target &&
            distance_to_enemy(*combat_target) > rules.attack_range) {
            pose.rotation = defense_heading;
            combat_target.reset();
        }

        if (!combat_target) {
            float nearest = rules.attack_range;
            world.ForEach<Unit>([&](svanes::Entity candidate, const Unit &) {
                const float distance = distance_to_enemy(candidate);

                // Entity IDs break distance ties regardless of lookup order.
                if (distance <= nearest &&
                    (!combat_target || distance < nearest ||
                     candidate < *combat_target)) {
                    combat_target = candidate;
                    nearest = distance;
                }
            });
            if (combat_target) {
                defense_heading = pose.rotation;
            }
        }
    }

    if (combat_target) {
        const auto &target_pose =
            world.GetComponent<svanes::Transform>(*combat_target);
        const float dx = target_pose.x - pose.x;
        const float dy = target_pose.y - pose.y;
        if (mode == UnitMode::Pursuing) {
            const float distance = std::hypot(dx, dy);
            if (distance > rules.attack_range) {
                // Finish the detour's turns before tracking the target
                // directly.
                if (path.size() <= 1) {
                    path.assign(1,
                                svanes::Vector2D{target_pose.x, target_pose.y});
                }
            } else {
                path.clear();
            }
            UpdateVelocity(world);
        }
        if ((mode != UnitMode::Pursuing || path.empty()) &&
            (dx != 0.0F || dy != 0.0F)) {
            pose.rotation = std::atan2(dy, dx);
        }
        Attack(world, *combat_target);
    }
}

} // namespace marching_orders
