#include "unit.hpp"
#include "terrain.hpp"
#include "units/armor.hpp"
#include "units/field_artillery.hpp"
#include "units/infantry.hpp"
#include "units/mechanized_infantry.hpp"
#include "units/recon.hpp"

#include <svanes/geometry/geometry.hpp>
#include <svanes/kinematic_system.hpp>
#include <svanes/registry.hpp>
#include <svanes/timeline_system.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace marching_orders {

/**
 * Provides the gameplay rules for a unit type.
 *
 * @param type The kind of unit to look up.
 *
 * @return The rules for the requested type.
 *
 * @throws std::invalid_argument if the type is unknown.
 */
const UnitRules &RulesFor(UnitType type) {
    switch (type) {
    case UnitType::Infantry:
        return InfantryRules;
    case UnitType::Armor:
        return ArmorRules;
    case UnitType::Recon:
        return ReconRules;
    case UnitType::FieldArtillery:
        return FieldArtilleryRules;
    case UnitType::MechanizedInfantry:
        return MechanizedInfantryRules;
    case UnitType::Count:
        break;
    }
    throw std::invalid_argument("Unknown unit type.");
}

// Maximum distance in world units between checks for water along a step.
constexpr float kTerrainMovementStep = 0.5F;

// Column and row of a cell in the terrain grid.
using TerrainCell = std::pair<std::int32_t, std::int32_t>;

/**
 * Helper that returns the cell at a given world coordinate.
 *
 * @param terrain The map centered at the world origin.
 * @param position The position in world coordinates.
 *
 * @return The cell containing the position, or std::nullopt if the position
 * is nonfinite or outside the map.
 */
static std::optional<TerrainCell> CellAt(const Terrain &terrain,
                                         svanes::Vector2D position) {
    const double x = static_cast<double>(position.x) + terrain.Width() * 0.5;
    const double y = static_cast<double>(position.y) + terrain.Height() * 0.5;
    if (!std::isfinite(x) || !std::isfinite(y) || x < 0.0 || y < 0.0 ||
        x >= terrain.Width() || y >= terrain.Height()) {
        return std::nullopt;
    }
    return TerrainCell{static_cast<std::int32_t>(std::floor(x)),
                       static_cast<std::int32_t>(std::floor(y))};
}

bool Unit::CanOccupy(std::int32_t column, std::int32_t row) const {
    return rules.can_cross_water || !terrain.IsWaterAt(column, row);
}

Unit::Unit(svanes::Registry &world, const Terrain &terrain,
           svanes::Vector2D position, UnitType type, std::uint32_t team)
    : terrain(terrain), previous_position(position), type(type),
      rules(RulesFor(type)), team(team), current_health(rules.max_health) {
    if (!std::isfinite(position.x) || !std::isfinite(position.y)) {
        throw std::invalid_argument("Unit requires a finite position.");
    }
    const auto cell = CellAt(terrain, position);
    if (!cell || !CanOccupy(cell->first, cell->second)) {
        throw std::invalid_argument("Unit cannot spawn on this terrain.");
    }
    entity = world.CreateEntity();
    world.AddComponent<svanes::Transform>(
        entity, svanes::Transform{.x = position.x, .y = position.y});
    world.AddComponent<svanes::Timeline>(entity);
    world.AddComponent<svanes::Kinematic2D>(entity);
}

void Unit::SetDestination(svanes::Registry &world, svanes::Vector2D position) {
    const auto cell = CellAt(terrain, position);
    if (!cell || !CanOccupy(cell->first, cell->second)) {
        throw std::invalid_argument(
            "Unit cannot enter the requested destination.");
    }
    if (mode == UnitMode::Defending && combat_target) {
        world.GetComponent<svanes::Transform>(entity).rotation =
            defense_heading;
    }
    combat_target.reset();
    mode = UnitMode::Moving;
    destination = position;
    UpdateVelocity(world);
}

void Unit::UpdateVelocity(svanes::Registry &world) {
    auto &motion = world.GetComponent<svanes::Kinematic2D>(entity);
    motion.velocity_x = 0.0F;
    motion.velocity_y = 0.0F;
    if (!destination) {
        if (mode == UnitMode::Moving) {
            mode = UnitMode::Defending;
        }
        return;
    }

    auto &transform = world.GetComponent<svanes::Transform>(entity);
    const svanes::Vector2D position{transform.x, transform.y};
    const auto offset = *destination - position;
    const float distance = std::hypot(offset.x, offset.y);
    if (distance == 0.0F) {
        destination.reset();
        if (mode == UnitMode::Moving) {
            mode = UnitMode::Defending;
        }
        return;
    }

    // Get the next cell in the direction of movement.
    const auto direction = offset / distance;
    const auto cell = CellAt(terrain, position).value();

    // The first grid line the unit reaches determines its next cell.
    // Equal distances mean the heading crosses a corner.
    const auto boundary_distance = [](float coordinate, float direction) {
        if (direction == 0.0F) {
            return std::numeric_limits<float>::infinity();
        }
        const float boundary =
            std::floor(coordinate) + (direction > 0.0F ? 1.0F : 0.0F);
        return (boundary - coordinate) / direction;
    };
    const float next_x =
        boundary_distance(position.x + terrain.Width() * 0.5F, direction.x);
    const float next_y =
        boundary_distance(position.y + terrain.Height() * 0.5F, direction.y);
    auto next = cell;
    if (next_x <= next_y) {
        next.first += direction.x > 0.0F ? 1 : -1;
    }

    if (next_y <= next_x) {
        next.second += direction.y > 0.0F ? 1 : -1;
    }

    float movement_speed = svanes::PerSecondToPerTic(rules.base_speed);

    // Calculate the move speed penalty.
    if (std::min(next_x, next_y) < distance && next.first >= 0 &&
        next.first < terrain.Width() && next.second >= 0 &&
        next.second < terrain.Height()) {
        const auto rise =
            std::max(0, terrain.ElevationAt(next.first, next.second) -
                            terrain.ElevationAt(cell.first, cell.second));
        const float spacing =
            std::hypot(next.first - cell.first, next.second - cell.second);

        // Reduce speed according to the uphill slope between the two cells.
        movement_speed /= 1.0F + rules.uphill_penalty * rise / spacing;
    }
    transform.rotation = std::atan2(offset.y, offset.x);
    motion.velocity_x = direction.x * movement_speed;
    motion.velocity_y = direction.y * movement_speed;
}

void Unit::PhysicsUpdate(svanes::Registry &world) {
    if (!destination) {
        return;
    }
    auto &transform = world.GetComponent<svanes::Transform>(entity);
    auto &motion = world.GetComponent<svanes::Kinematic2D>(entity);
    const auto offset =
        *destination - svanes::Vector2D{transform.x, transform.y};

    // If the target is now behind the unit, physics carried it past the
    // destination. Check the segment only as far as the target.
    const bool arrived =
        offset.x * motion.velocity_x + offset.y * motion.velocity_y <= 0.0F;
    const svanes::Vector2D position =
        arrived ? *destination : svanes::Vector2D{transform.x, transform.y};

    // Validate the transform update by checking each tile along the step.
    auto previous = CellAt(terrain, previous_position);
    bool traversable = previous && CellAt(terrain, position) &&
                       CanOccupy(previous->first, previous->second);
    const auto movement = position - previous_position;

    // Sample the whole segment so a long step cannot skip a strip of water.
    const auto steps = traversable
                           ? std::max(std::uint32_t{1},
                                      static_cast<std::uint32_t>(std::ceil(
                                          std::hypot(movement.x, movement.y) /
                                          kTerrainMovementStep)))
                           : std::uint32_t{0};
    for (std::uint32_t step = 1; step <= steps; ++step) {
        const auto cell =
            CellAt(terrain, previous_position +
                                movement * (static_cast<float>(step) / steps));
        if (!cell || !CanOccupy(cell->first, cell->second)) {
            traversable = false;
            break;
        }

        // At a corner, both routes through the side cells must be traversable.
        if (cell->first != previous->first &&
            cell->second != previous->second) {
            if (!CanOccupy(cell->first, previous->second) ||
                !CanOccupy(previous->first, cell->second)) {
                traversable = false;
                break;
            }
        }
        previous = cell;
    }

    // If the transform change was not valid, reset to the previous position.
    if (!traversable) {
        transform.x = previous_position.x;
        transform.y = previous_position.y;
        destination.reset();
        combat_target.reset();
        mode = UnitMode::Defending;
    } else {
        transform.x = position.x;
        transform.y = position.y;
        if (arrived) {
            destination.reset();
        }
    }
    previous_position = {transform.x, transform.y};
    UpdateVelocity(world);
}

void Unit::UpdateCombat(svanes::Registry &world) {
    switch (type) {
    case UnitType::Infantry:
        UpdateInfantryCombat(world);
        break;
    default:
        break;
    }
}

void Unit::Attack(svanes::Registry &world, svanes::Entity target) {
    if (current_health <= 0.0F || rules.attack_damage <= 0.0F ||
        rules.attack_speed <= 0.0F || !world.HasComponent<Unit>(target)) {
        return;
    }
    auto &enemy = world.GetComponent<Unit>(target);
    if (enemy.team == team || enemy.current_health <= 0.0F) {
        return;
    }
    const auto now =
        world.GetComponent<svanes::Timeline>(entity).GetTotalTics();
    if (now < next_attack_tic) {
        return;
    }
    const auto &pose = world.GetComponent<svanes::Transform>(entity);
    const auto &target_pose = world.GetComponent<svanes::Transform>(target);
    if (std::hypot(target_pose.x - pose.x, target_pose.y - pose.y) >
        rules.attack_range) {
        return;
    }
    next_attack_tic = now + svanes::SecondsToTics(1.0 / rules.attack_speed);
    enemy.current_health =
        std::max(0.0F, enemy.current_health - rules.attack_damage);
    if (enemy.current_health == 0.0F) {
        enemy.HandleDeath(world);
    }
}

void Unit::HandleDeath(svanes::Registry &world) {
    current_health = 0.0F;
    destination.reset();
    combat_target.reset();
    mode = UnitMode::Defending;
    UpdateVelocity(world);
}

svanes::Entity Unit::GetEntity() const { return entity; }

UnitType Unit::GetType() const { return type; }

const UnitRules &Unit::GetRules() const { return rules; }

float Unit::GetCurrentHealth() const { return current_health; }

float Unit::GetMorale() const { return morale; }

std::uint32_t Unit::GetTeam() const { return team; }
} // namespace marching_orders
