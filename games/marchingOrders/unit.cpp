#include "unit.hpp"
#include "scenario.hpp"
#include "terrain_pathfinding.hpp"
#include "units/armor.hpp"
#include "units/commander.hpp"
#include "units/field_artillery.hpp"
#include "units/infantry.hpp"
#include "units/mechanized_infantry.hpp"
#include "units/nuclear_missile.hpp"
#include "units/recon.hpp"
#include "units/ship.hpp"

#include <svanes/collision_system.hpp>
#include <svanes/geometry/geometry.hpp>
#include <svanes/kinematic_system.hpp>
#include <svanes/physics_system.hpp>
#include <svanes/registry.hpp>
#include <svanes/timeline_system.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace marching_orders {

// Morale points lost per second while engaged in combat.
constexpr float kCombatMoraleLossPerSecond = 2.0F;

// Morale points lost per second while unsupplied and out of combat.
constexpr float kUnsuppliedMoraleLossPerSecond = 1.0F;

// Time in unit tics before a supplied unit starts accruing recovery intervals.
constexpr svanes::TicCount kMoraleRecoveryDelay = 5 * svanes::TicsPerSecond;

// Unit tics required for one increment of morale recovery.
constexpr svanes::TicCount kMoraleRecoveryInterval = 2 * svanes::TicsPerSecond;

// Radius of the outer circle used for repulsion-based spacing, in world units.
constexpr float kUnitSpacingRadius = 1.5F * kUnitBodyRadius;

// Outer circle penetration at which a push supplies the unit's full speed.
constexpr float kFullRepulsionDepth = 5.0F;

// Time between route refreshes for a unit away from its destination.
constexpr svanes::TicCount kPathRefreshInterval = svanes::TicsPerSecond / 2;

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
    case UnitType::Commander:
        return CommanderRules;
    case UnitType::NuclearMissile:
        return NuclearMissileRules;
    case UnitType::Ship:
        return ShipRules;
    case UnitType::Count:
        break;
    }
    throw std::invalid_argument("Unknown unit type.");
}

Unit::Unit(svanes::Registry &world, const Scenario &scenario,
           svanes::Vector2D position, UnitType type, std::uint32_t team)
    : scenario(scenario), previous_position(position), hold_position(position),
      type(type), rules(RulesFor(type)), team(team),
      current_health(rules.max_health) {
    if (!std::isfinite(position.x) || !std::isfinite(position.y)) {
        throw std::invalid_argument("Unit requires a finite position.");
    }
    if (!scenario.GetTerrain().CanTraverse(position, position, rules.terrain)) {
        throw std::invalid_argument("Unit cannot spawn on this terrain.");
    }
    entity = world.CreateEntity();
    world.AddComponent<svanes::Transform>(
        entity, svanes::Transform{.x = position.x, .y = position.y});
    world.AddComponent<svanes::Timeline>(entity);
    world.AddComponent<svanes::Kinematic2D>(
        entity, svanes::Kinematic2D{
                    .max_speed = svanes::PerSecondToPerTic(rules.base_speed)});

    // So both circles share a center. Thus the outer contact depth also tells
    // us whether the smaller body circles overlap.
    world.AddComponent<svanes::Collider2D>(
        entity,
        svanes::Collider2D{svanes::Circle2D{.radius = kUnitSpacingRadius}});
}

void Unit::SetDestination(svanes::Registry &world, svanes::Vector2D position) {
    if (rules.base_speed == 0.0F) {
        return;
    }
    if (!scenario.GetTerrain().CellAt(position)) {
        throw std::invalid_argument(
            "Unit cannot enter the requested destination.");
    }
    if (mode == UnitMode::Defending && combat_target) {
        world.GetComponent<svanes::Transform>(entity).rotation =
            defense_heading;
    }
    combat_target.reset();
    mode = UnitMode::Moving;
    hold_position = position;
    path.clear();
    next_path_refresh = 0;
    UpdateMoveOrder(world);
    UpdateVelocity(world);
}

void Unit::UpdateMoveOrder(svanes::Registry &world) {
    const auto &pose = world.GetComponent<svanes::Transform>(entity);
    if (std::hypot(hold_position.x - pose.x, hold_position.y - pose.y) <=
        kUnitMoveEpsilon) {
        if (mode == UnitMode::Moving) {
            defense_heading = pose.rotation;
        }
        path.clear();
        mode = UnitMode::Defending;
        return;
    }

    const auto now =
        world.GetComponent<svanes::Timeline>(entity).GetTotalTics();
    if (mode == UnitMode::Defending || now >= next_path_refresh) {
        ReplanPath(world, hold_position);
    }
    mode = UnitMode::Moving;
}

void Unit::ReplanPath(const svanes::Registry &world,
                      svanes::Vector2D destination) {
    const auto &pose = world.GetComponent<svanes::Transform>(entity);
    const svanes::Vector2D position{pose.x, pose.y};
    const auto &terrain = scenario.GetTerrain();
    const auto can_enter = TerritoryEntry();
    path.clear();
    if (!can_enter || can_enter(terrain.CellAt(position).value(),
                                terrain.CellAt(destination).value())) {
        path = FindTerrainPath(terrain, position, destination, rules.terrain,
                               can_enter);
    }

    // An order can point across the front. Keep following the terrain route
    // toward it and let the movement check stop each step at the border.
    if (path.empty() && can_enter) {
        path = FindTerrainPath(terrain, position, destination, rules.terrain);
    }
    if (path.empty()) {
        path.push_back(destination);
    }

    // Spread refreshes across physics steps when a group gets the same order.
    const auto now =
        world.GetComponent<svanes::Timeline>(entity).GetTotalTics();
    const auto phase = (static_cast<svanes::TicCount>(entity) *
                        svanes::DefaultPhysicsStepTics) %
                       kPathRefreshInterval;
    next_path_refresh = now - now % kPathRefreshInterval + phase;
    if (next_path_refresh <= now) {
        next_path_refresh += kPathRefreshInterval;
    }
}

TerrainCellEntry Unit::TerritoryEntry() const {
    if (rules.terrain == TerrainKind::Water) {
        return {};
    }
    return scenario.TerritoryEntryFor(team);
}

void Unit::UpdateVelocity(svanes::Registry &world) {
    auto &motion = world.GetComponent<svanes::Kinematic2D>(entity);
    motion.velocity_x = 0.0F;
    motion.velocity_y = 0.0F;
    auto &transform = world.GetComponent<svanes::Transform>(entity);
    const svanes::Vector2D position{transform.x, transform.y};
    while (!path.empty() && path.back().x == position.x &&
           path.back().y == position.y) {
        path.pop_back();
    }

    if (path.empty()) {
        return;
    }

    const auto offset = path.back() - position;
    const float distance = std::hypot(offset.x, offset.y);

    // Get the next cell in the direction of movement.
    const auto direction = offset / distance;
    const auto &terrain = scenario.GetTerrain();
    const auto cell = terrain.CellAt(position).value();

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
    auto &transform = world.GetComponent<svanes::Transform>(entity);
    auto &motion = world.GetComponent<svanes::Kinematic2D>(entity);
    motion.acceleration_x = 0.0F;
    motion.acceleration_y = 0.0F;
    const auto waypoint =
        path.empty() ? svanes::Vector2D{transform.x, transform.y} : path.back();
    const auto offset = waypoint - svanes::Vector2D{transform.x, transform.y};
    const auto previous_offset = waypoint - previous_position;

    // If physics carried the unit past the waypoint, stop the step there.
    const bool arrived =
        !path.empty() &&
        offset.x * previous_offset.x + offset.y * previous_offset.y <= 0.0F;
    const svanes::Vector2D position =
        arrived ? waypoint : svanes::Vector2D{transform.x, transform.y};

    if (!scenario.GetTerrain().CanTraverse(previous_position, position,
                                           rules.terrain, TerritoryEntry())) {
        transform.x = previous_position.x;
        transform.y = previous_position.y;
    } else {
        transform.x = position.x;
        transform.y = position.y;
        if (arrived) {
            path.pop_back();
        }
    }
    previous_position = {transform.x, transform.y};
    if (mode != UnitMode::Pursuing) {
        UpdateMoveOrder(world);
    }
    UpdateVelocity(world);
}

void Unit::ResolveCollision(svanes::Registry &world, Unit &other,
                            const svanes::Collision2D &contact,
                            svanes::TicCount delta_tics) {
    if (contact.penetration_depth <= 0.0F ||
        rules.terrain != other.rules.terrain) {
        return;
    }

    const float body_depth = contact.penetration_depth -
                             2.0F * (kUnitSpacingRadius - kUnitBodyRadius);
    if (body_depth > 0.0F) {
        const auto separation = contact.normal * (0.5F * body_depth);
        ApplySeparation(world, separation);
        other.ApplySeparation(world, separation * -1.0F);
        return;
    }

    if (delta_tics == 0) {
        return;
    }

    // Express the velocity contribution as one step of acceleration so it
    // combines with movement orders before kinematics applies the speed cap.
    const float strength =
        std::min(1.0F, contact.penetration_depth / kFullRepulsionDepth);
    const auto push =
        contact.normal * (strength / static_cast<float>(delta_tics));
    auto &a = world.GetComponent<svanes::Kinematic2D>(entity);
    auto &b = world.GetComponent<svanes::Kinematic2D>(other.entity);
    const auto a_push = push * a.max_speed.value();
    const auto b_push = push * b.max_speed.value();
    a.acceleration_x += a_push.x;
    a.acceleration_y += a_push.y;
    b.acceleration_x -= b_push.x;
    b.acceleration_y -= b_push.y;
}

void Unit::ApplySeparation(svanes::Registry &world, svanes::Vector2D offset) {
    auto &pose = world.GetComponent<svanes::Transform>(entity);
    const svanes::Vector2D position{pose.x, pose.y};
    const auto separated = position + offset;
    if (!scenario.GetTerrain().CanTraverse(position, separated, rules.terrain,
                                           TerritoryEntry())) {
        return;
    }

    pose.x = separated.x;
    pose.y = separated.y;
    previous_position = separated;
    UpdateVelocity(world);
}

bool SupportsDirectCombat(UnitType type) {
    switch (type) {
    case UnitType::Infantry:
    case UnitType::MechanizedInfantry:
    case UnitType::Commander:
    case UnitType::Armor:
    case UnitType::Recon:
        return true;
    default:
        return false;
    }
}

void Unit::UpdateCombat(svanes::Registry &world) {
    if (SupportsDirectCombat(type)) {
        UpdateDirectCombat(world);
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
    const auto &pose = world.GetComponent<svanes::Transform>(entity);
    const auto &target_pose = world.GetComponent<svanes::Transform>(target);
    if (std::hypot(target_pose.x - pose.x, target_pose.y - pose.y) >
        rules.attack_range) {
        return;
    }

    // Engagement affects morale throughout the attack cooldown.
    in_combat = true;
    enemy.in_combat = true;
    const auto now =
        world.GetComponent<svanes::Timeline>(entity).GetTotalTics();
    if (now < next_attack_tic) {
        return;
    }

    // Effective morale scales both damage per hit and attacks per second.
    const float morale_multiplier = 0.6F + GetMorale(world) * 0.005F;
    next_attack_tic = now + svanes::SecondsToTics(
                                1.0 / (rules.attack_speed * morale_multiplier));
    enemy.current_health = std::max(
        0.0F, enemy.current_health - rules.attack_damage * morale_multiplier);
    if (enemy.current_health == 0.0F) {
        enemy.HandleDeath(world);
    }
}

void Unit::SetSupplied(bool value) { supplied = value; }

void Unit::UpdateMorale(svanes::Registry &world) {
    const auto elapsed =
        world.GetComponent<svanes::Timeline>(entity).GetDeltaTics();
    if (current_health > 0.0F && (in_combat || !supplied)) {
        const float seconds =
            static_cast<float>(elapsed) / svanes::TicsPerSecond;
        const float loss_per_second = in_combat
                                          ? kCombatMoraleLossPerSecond
                                          : kUnsuppliedMoraleLossPerSecond;
        morale = std::max(0.0F, morale - loss_per_second * seconds);
        morale_recovery_tics = 0;
    } else if (current_health > 0.0F) {
        morale_recovery_tics += elapsed;
        if (morale_recovery_tics >=
            kMoraleRecoveryDelay + kMoraleRecoveryInterval) {
            const auto recovery =
                (morale_recovery_tics - kMoraleRecoveryDelay) /
                kMoraleRecoveryInterval;
            if (morale < 80.0F) {
                morale = std::min(80.0F,
                                  morale + 2.0F * static_cast<float>(recovery));
            }

            // Keep credit for the delay and any unfinished recovery interval.
            morale_recovery_tics =
                kMoraleRecoveryDelay +
                (morale_recovery_tics - kMoraleRecoveryDelay) %
                    kMoraleRecoveryInterval;
        }
    }
    in_combat = false;
}

void Unit::HandleDeath(svanes::Registry &world) {
    current_health = 0.0F;
    path.clear();
    combat_target.reset();
    mode = UnitMode::Defending;
    UpdateVelocity(world);
}

svanes::Entity Unit::GetEntity() const { return entity; }

UnitType Unit::GetType() const { return type; }

const UnitRules &Unit::GetRules() const { return rules; }

float Unit::GetStrength() const {
    const float health_fraction =
        std::clamp(current_health / rules.max_health, 0.0F, 1.0F);
    return rules.control_strength * (0.4F + 0.6F * health_fraction);
}

float Unit::GetCurrentHealth() const { return current_health; }

float Unit::GetMorale(const svanes::Registry &world) const {
    const float supply_penalty = supplied ? 0.0F : 10.0F;
    return std::clamp(morale + CommanderMoraleBonus(world, *this) -
                          supply_penalty,
                      0.0F, 100.0F);
}

std::uint32_t Unit::GetTeam() const { return team; }

void Unit::Board(svanes::Registry &world, svanes::Entity ship) {
    carrier = ship;
    path.clear();
    combat_target.reset();
    mode = UnitMode::Defending;
    auto &motion = world.GetComponent<svanes::Kinematic2D>(entity);
    motion.velocity_x = 0.0F;
    motion.velocity_y = 0.0F;
    motion.acceleration_x = 0.0F;
    motion.acceleration_y = 0.0F;
}

void Unit::Disembark(svanes::Registry &world, svanes::Vector2D position) {
    if (!carrier) {
        throw std::invalid_argument("Only a unit aboard a ship can land.");
    }
    if (!scenario.GetTerrain().CanTraverse(position, position, rules.terrain)) {
        throw std::invalid_argument("Unit cannot land on this terrain.");
    }
    carrier.reset();
    auto &pose = world.GetComponent<svanes::Transform>(entity);
    pose.x = position.x;
    pose.y = position.y;
    previous_position = position;
    hold_position = position;

    // Kinematics kept running on the hidden unit, so drop any motion it
    // gathered while aboard.
    auto &motion = world.GetComponent<svanes::Kinematic2D>(entity);
    motion.velocity_x = 0.0F;
    motion.velocity_y = 0.0F;
    motion.acceleration_x = 0.0F;
    motion.acceleration_y = 0.0F;
}

std::optional<svanes::Entity> Unit::GetCarrier() const { return carrier; }
} // namespace marching_orders
