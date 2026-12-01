#include "../unit.hpp"

#include <svanes/geometry/geometry.hpp>
#include <svanes/registry.hpp>

#include <cmath>
#include <limits>
#include <stdexcept>

namespace marching_orders {

void Unit::SetPursuit(svanes::Registry &world, svanes::Entity target) {
    if (rules.base_speed == 0.0F) {
        return;
    }
    if (current_health <= 0.0F) {
        throw std::invalid_argument("This unit cannot pursue enemies.");
    }
    if (!world.HasComponent<Unit>(target)) {
        throw std::invalid_argument("Pursuit target does not exist.");
    }
    const auto &enemy = world.GetComponent<Unit>(target);
    if (enemy.team == team || enemy.current_health <= 0.0F ||
        enemy.type == UnitType::Ship || enemy.carrier) {
        throw std::invalid_argument(
            "Pursuit requires a living enemy target that can be attacked.");
    }
    combat_target = target;
    mode = UnitMode::Pursuing;
    path.clear();
    UpdateDirectCombat(world);
}

void Unit::UpdateDirectCombat(svanes::Registry &world) {
    if (current_health <= 0.0F) {
        return;
    }
    auto &pose = world.GetComponent<svanes::Transform>(entity);

    // Distance to a living enemy that can be attacked. Infinity marks an
    // invalid target.
    const auto distance_to_enemy = [&](svanes::Entity candidate) {
        if (candidate == entity || !world.HasComponent<Unit>(candidate)) {
            return std::numeric_limits<float>::infinity();
        }
        const auto &other = world.GetComponent<Unit>(candidate);
        if (other.team == team || other.current_health <= 0.0F ||
            other.type == UnitType::Ship || other.carrier) {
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
            hold_position = {pose.x, pose.y};
            path.clear();
            UpdateVelocity(world);
            return;
        }
    } else {
        if (combat_target &&
            distance_to_enemy(*combat_target) > rules.attack_range) {
            if (mode == UnitMode::Defending) {
                pose.rotation = defense_heading;
            }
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
            if (combat_target && mode == UnitMode::Defending) {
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
                const auto now =
                    world.GetComponent<svanes::Timeline>(entity).GetTotalTics();
                if (path.empty() || now >= next_path_refresh) {
                    ReplanPath(world, {target_pose.x, target_pose.y});
                }
            } else {
                path.clear();
            }
            UpdateVelocity(world);
        }
        if ((mode == UnitMode::Defending ||
             (mode == UnitMode::Pursuing && path.empty())) &&
            (dx != 0.0F || dy != 0.0F)) {
            pose.rotation = std::atan2(dy, dx);
        }
        Attack(world, *combat_target);
    }
}

} // namespace marching_orders
