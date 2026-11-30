#include "scenario.hpp"

#include "utils/influence_map.hpp"

#include <svanes/network/message_serialization.hpp>
#include <svanes/registry.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <stdexcept>
#include <utility>

namespace marching_orders {

// Side length of a control cell in world units.
constexpr std::uint32_t kControlCellSize = 10;

// Extra path cost, in world units, per meter climbed by a control stamp.
constexpr float kControlUphillPenalty = 0.025F;

// Time in seconds for accumulated influence to fall by half.
constexpr float kControlHalfLifeSeconds = 0.75F;

// Simulation tics between consecutive control stamps.
constexpr svanes::TicCount kControlStampInterval = svanes::TicsPerSecond / 16;

// Territory points gained per second for each point of net influence.
constexpr float kTerritoryCaptureRate = 10.0F;

// Maximum territory value a team can accrue in one control cell.
constexpr float kMaxTerritory = 100.0F;

// Bytes occupied by one unit's record.
constexpr std::size_t kUnitRecordBytes =
    2 * sizeof(std::uint32_t) + 5 * sizeof(float) + sizeof(UnitType);

// Bytes occupied by one control cell's ownership record in a snapshot.
constexpr std::size_t kTerritoryRecordBytes =
    2 * sizeof(std::uint8_t) + sizeof(std::uint32_t);

// Influence contributed at the center of an owned city's stamp.
constexpr float kCityControlStrength = 0.1F;

// Maximum distance of a city's influence stamp in world units.
constexpr float kCityControlRadius = 40.0F;

// Currency paid by each owned city at each income tick.
constexpr std::uint32_t kCityIncome = 10;

// Simulation tics between city income payments.
constexpr svanes::TicCount kIncomeInterval = svanes::TicsPerSecond;

// Bytes occupied by one team's balance record in a snapshot.
constexpr std::size_t kMoneyRecordBytes = 2 * sizeof(std::uint32_t);

// Bytes occupied by one city's ownership record in a snapshot.
constexpr std::size_t kCityRecordBytes =
    sizeof(std::uint8_t) + sizeof(std::uint32_t);

// City positions in world coordinates, in the order shared by all peers.
constexpr std::array<svanes::Vector2D, 3> kCityPositions{
    svanes::Vector2D{-289.5F, -269.5F}, svanes::Vector2D{-209.5F, 220.5F},
    svanes::Vector2D{120.5F, 360.5F}};

svanes::Color TeamColor(std::uint32_t team) {
    if (team == 1) {
        return {255, 0, 0};
    }

    if (team == 2) {
        return {0, 0, 255};
    }

    // Space successive teams around the color wheel by the golden ratio's
    // fractional part so neighboring IDs get visibly different hues.
    const double hue = std::fmod(team * 0.618033988749895, 1.0) * 6.0;
    const auto channel = static_cast<std::uint8_t>(
        std::lround(255.0 * (1.0 - std::abs(std::fmod(hue, 2.0) - 1.0))));
    const std::array<svanes::Color, 6> colors{
        svanes::Color{255, channel, 0}, svanes::Color{channel, 255, 0},
        svanes::Color{0, 255, channel}, svanes::Color{0, channel, 255},
        svanes::Color{channel, 0, 255}, svanes::Color{255, 0, channel}};
    return colors[static_cast<std::size_t>(hue)];
}

/**
 * Computes how much influence from a stamp reaches each cell across land.
 *
 * @param terrain The map the influence spreads across.
 * @param location Center of the stamp in world coordinates.
 * @param origin The terrain's upper-left corner in world coordinates.
 * @param radius Maximum reach of the stamp in world units.
 *
 * @return A stamp callback that scales influence by the cheapest land path
 * to the sampled cell. Unreachable cells receive zero influence.
 */
static auto MakeLandControlDecay(const Terrain &terrain,
                                 svanes::Vector2D location,
                                 svanes::Vector2D origin, float radius) {
    const auto source = location - origin;
    const auto bound = [](float coordinate, std::int32_t count) {
        return static_cast<std::int32_t>(std::clamp(
            std::floor(coordinate), 0.0F, static_cast<float>(count)));
    };
    const auto begin_x = bound(source.x - radius, terrain.Width());
    const auto begin_y = bound(source.y - radius, terrain.Height());
    const auto end_x = bound(source.x + radius + 1.0F, terrain.Width());
    const auto end_y = bound(source.y + radius + 1.0F, terrain.Height());
    const auto width = static_cast<std::size_t>(end_x - begin_x);

    // Each entry is the cheapest known cost from the source to a terrain cell.
    // Infinity marks cells the search has yet to reach.
    std::vector<float> costs(width * static_cast<std::size_t>(end_y - begin_y),
                             std::numeric_limits<float>::infinity());
    using Candidate = std::pair<float, std::size_t>;
    std::priority_queue<Candidate, std::vector<Candidate>, std::greater<>>
        pending;

    // Recursive function for flood searching connected squares
    const auto visit = [&](std::int32_t x, std::int32_t y, float cost) {
        if (x < begin_x || x >= end_x || y < begin_y || y >= end_y ||
            cost >= radius) {
            return;
        }
        const auto index =
            static_cast<std::size_t>(y - begin_y) * width + x - begin_x;
        if (cost >= costs[index]) {
            return;
        }
        if (terrain.IsWaterAt(x, y) ||
            std::hypot(x + 0.5F - source.x, y + 0.5F - source.y) > radius) {
            return;
        }
        costs[index] = cost;
        pending.emplace(cost, index);
    };
    if (source.x >= begin_x && source.x < end_x && source.y >= begin_y &&
        source.y < end_y) {
        visit(static_cast<std::int32_t>(std::floor(source.x)),
              static_cast<std::int32_t>(std::floor(source.y)), 0.0F);
    }

    // Expand the cheapest path first. A longer route can still be cheaper
    // if it goes around a steep climb.
    while (!pending.empty()) {
        const auto [cost, index] = pending.top();
        pending.pop();
        if (cost > costs[index]) {
            continue;
        }
        const auto x = begin_x + static_cast<std::int32_t>(index % width);
        const auto y = begin_y + static_cast<std::int32_t>(index / width);
        const auto elevation = terrain.ElevationAt(x, y);
        for (std::int32_t dy = -1; dy <= 1; ++dy) {
            for (std::int32_t dx = -1; dx <= 1; ++dx) {
                const auto next_x = x + dx;
                const auto next_y = y + dy;
                if ((dx == 0 && dy == 0) || next_x < begin_x ||
                    next_x >= end_x || next_y < begin_y || next_y >= end_y) {
                    continue;
                }

                // A diagonal step needs land on both sides of the corner.
                if (dx != 0 && dy != 0 &&
                    (terrain.IsWaterAt(next_x, y) ||
                     terrain.IsWaterAt(x, next_y))) {
                    continue;
                }
                const auto rise = std::max(
                    0, terrain.ElevationAt(next_x, next_y) - elevation);
                const float step =
                    std::hypot(static_cast<float>(dx), static_cast<float>(dy));
                visit(next_x, next_y,
                      cost + step + kControlUphillPenalty * rise);
            }
        }
    }
    return [origin, begin_x, begin_y, end_x, end_y, width, radius,
            costs = std::move(costs)](svanes::Vector2D, svanes::Vector2D cell,
                                      float) {
        const auto position = cell - origin;
        if (position.x < begin_x || position.x >= end_x ||
            position.y < begin_y || position.y >= end_y) {
            return 0.0F;
        }
        const auto x = static_cast<std::int32_t>(std::floor(position.x));
        const auto y = static_cast<std::int32_t>(std::floor(position.y));
        const auto index =
            static_cast<std::size_t>(y - begin_y) * width + x - begin_x;
        return std::max(0.0F, 1.0F - costs[index] / radius);
    };
}

/**
 * Holds one team's contribution to territorial control.
 *
 * FIELDS:
 * - influence stores the team's latest influence stamps in each control cell.
 * - territory stores the team's persistent territory value in each cell.
 * - TeamControl() creates both grids with zero values.
 */
struct TeamControl {
    /**
     * Creates the team's influence and territory maps on the control grid.
     *
     * @param control The grid that supplies the map's dimensions and origin.
     */
    explicit TeamControl(const ControlGrid &control)
        : influence(control.columns, control.rows, control.cell_size,
                    control.origin),
          territory(control.columns, control.rows, control.cell_size,
                    control.origin) {}

    InfluenceMap influence;
    InfluenceMap territory;
};

/**
 * Holds the state used to advance a match on the server.
 *
 * FIELDS:
 * - world contains the units' movement and physics components.
 * - teams holds each team's control state, keyed by team ID.
 * - tics_until_stamp counts the simulation tics before influence is rebuilt.
 *   It starts at zero so the first simulation step includes a stamp pass.
 * - territory_elapsed_tics counts the simulation tics since territory was last
 *   updated.
 * - tics_until_income counts the simulation tics before cities next pay their
 *   owners.
 * - supplied marks control cells connected to a city of the cell owner's
 *   team, in row-major order.
 */
struct Scenario::Simulation {
    svanes::Registry &world;
    std::map<std::uint32_t, TeamControl> teams;
    svanes::TicCount tics_until_stamp = 0;
    svanes::TicCount territory_elapsed_tics = 0;
    svanes::TicCount tics_until_income = kIncomeInterval;
    std::vector<std::uint8_t> supplied;
};

svanes::NetworkMessage PursueOrder::Encode() const {
    svanes::MessageWriter writer;
    writer.WriteUint8(static_cast<std::uint8_t>(OrderType::Pursue));
    writer.WriteUint32(unit);
    writer.WriteUint32(target);
    return writer.Finish();
}

PursueOrder PursueOrder::Decode(const svanes::NetworkMessage &message) {
    svanes::MessageReader reader(message);
    if (reader.ReadUint8() != static_cast<std::uint8_t>(OrderType::Pursue)) {
        throw std::invalid_argument("Expected a unit pursuit request.");
    }
    const PursueOrder order{.unit = reader.ReadUint32(),
                            .target = reader.ReadUint32()};
    if (reader.Remaining() != 0) {
        throw std::invalid_argument("Invalid unit pursuit request.");
    }
    return order;
}

svanes::NetworkMessage MoveOrder::Encode() const {
    svanes::MessageWriter writer;
    writer.WriteUint8(static_cast<std::uint8_t>(OrderType::Move));
    writer.WriteUint32(unit);
    writer.WriteFloat32(destination.x);
    writer.WriteFloat32(destination.y);
    return writer.Finish();
}

MoveOrder MoveOrder::Decode(const svanes::NetworkMessage &message) {
    svanes::MessageReader reader(message);
    if (reader.ReadUint8() != static_cast<std::uint8_t>(OrderType::Move)) {
        throw std::invalid_argument("Expected a unit movement request.");
    }
    const MoveOrder order{
        .unit = reader.ReadUint32(),
        .destination = {reader.ReadFloat32(), reader.ReadFloat32()}};
    if (reader.Remaining() != 0 || !std::isfinite(order.destination.x) ||
        !std::isfinite(order.destination.y)) {
        throw std::invalid_argument("Invalid unit movement request.");
    }
    return order;
}

/**
 * Reads the unit type carried by a spawn order or snapshot.
 *
 * @param reader The reader positioned at the unit type.
 *
 * @return The type identified by the next byte.
 *
 * @throws std::invalid_argument if the type is missing or unknown.
 */
static UnitType ReadUnitType(svanes::MessageReader &reader) {
    const auto type = static_cast<UnitType>(reader.ReadUint8());
    if (type >= UnitType::Count) {
        throw std::invalid_argument("Unknown unit type.");
    }
    return type;
}

svanes::NetworkMessage SpawnOrder::Encode() const {
    svanes::MessageWriter writer;
    writer.WriteUint8(static_cast<std::uint8_t>(OrderType::Spawn));
    writer.WriteFloat32(position.x);
    writer.WriteFloat32(position.y);
    writer.WriteUint8(static_cast<std::uint8_t>(type));
    return writer.Finish();
}

SpawnOrder SpawnOrder::Decode(const svanes::NetworkMessage &message) {
    svanes::MessageReader reader(message);
    if (reader.ReadUint8() != static_cast<std::uint8_t>(OrderType::Spawn)) {
        throw std::invalid_argument("Expected a unit spawn request.");
    }
    const SpawnOrder order{
        .position = {reader.ReadFloat32(), reader.ReadFloat32()},
        .type = ReadUnitType(reader)};
    if (reader.Remaining() != 0 || !std::isfinite(order.position.x) ||
        !std::isfinite(order.position.y)) {
        throw std::invalid_argument("Invalid unit spawn request.");
    }
    return order;
}

Scenario::Scenario(const Terrain &terrain) : terrain(terrain) {
    // A partial cell along the far edge still belongs to the control grid.
    const auto cells_along = [](std::int32_t length) {
        return (static_cast<std::uint32_t>(length) + kControlCellSize - 1) /
               kControlCellSize;
    };
    control.columns = cells_along(terrain.Width());
    control.rows = cells_along(terrain.Height());
    control.cell_size = kControlCellSize;
    control.origin = {-0.5F * terrain.Width(), -0.5F * terrain.Height()};
    territory_owners.resize(static_cast<std::size_t>(control.columns) *
                            control.rows);

    for (const auto &position : kCityPositions) {
        const auto cell = position - control.origin;
        if (terrain.IsWaterAt(static_cast<std::int32_t>(std::floor(cell.x)),
                              static_cast<std::int32_t>(std::floor(cell.y)))) {
            throw std::runtime_error("City is placed on water.");
        }
        cities.push_back({.position = position, .owner = std::nullopt});
    }
}

Scenario::Scenario(const Terrain &terrain, svanes::Registry &world)
    : Scenario(terrain) {
    simulation = std::make_unique<Simulation>(world);
    simulation->supplied.resize(territory_owners.size(), 0);
}

Scenario::~Scenario() {
    if (simulation) {
        for (const auto &[id, transform] : units) {
            simulation->world.DestroyEntity(id);
        }
    }
}

Scenario::Simulation &Scenario::GetSimulation() {
    if (!simulation) {
        throw std::logic_error(
            "Only the server can advance or command a scenario.");
    }

    return *simulation;
}

const Terrain &Scenario::GetTerrain() const { return terrain; }

const Scenario::Simulation &Scenario::GetSimulation() const {
    if (!simulation) {
        throw std::logic_error(
            "Only the server can access territory simulation state.");
    }
    return *simulation;
}

const std::map<svanes::Entity, UnitState> &Scenario::GetUnits() const {
    return units;
}

const ControlGrid &Scenario::GetControl() const { return control; }

const std::vector<City> &Scenario::GetCities() const { return cities; }

const std::map<std::uint32_t, std::uint32_t> &Scenario::GetMoney() const {
    return money;
}

const std::vector<Scenario::TerritoryOwnership> &
Scenario::GetTerritoryOwners() const {
    return territory_owners;
}

float Scenario::GetTerritoryValue(std::uint32_t team, std::uint32_t x,
                                  std::uint32_t y) const {
    return GetSimulation().teams.at(team).territory.ReadCell(x, y);
}

Scenario::TerritoryOwnership
Scenario::GetTerritoryOwner(std::uint32_t x, std::uint32_t y) const {
    if (x >= control.columns || y >= control.rows) {
        throw std::out_of_range("Territory cell is outside the grid.");
    }
    return territory_owners[static_cast<std::size_t>(y) * control.columns + x];
}

bool Scenario::IsSupplied(std::uint32_t team, svanes::Vector2D position) const {
    const auto &server = GetSimulation();
    const auto cell = terrain.CellAt(position);
    if (!cell || terrain.IsWaterAt(cell->first, cell->second)) {
        return false;
    }
    const auto x = static_cast<std::uint32_t>(cell->first) / control.cell_size;
    const auto y = static_cast<std::uint32_t>(cell->second) / control.cell_size;
    const auto index = static_cast<std::size_t>(y) * control.columns + x;
    const auto &owner = territory_owners[index];
    return owner.team == team && !owner.contested &&
           server.supplied[index] != 0;
}

bool Scenario::AssignStartingCity(std::uint32_t team) {
    auto &server = GetSimulation();
    const auto city = std::ranges::find_if(
        cities, [](const City &candidate) { return !candidate.owner; });
    if (city == cities.end()) {
        return false;
    }
    city->owner = team;
    server.teams.try_emplace(team, control);
    money.try_emplace(team, 0);
    UpdateSupply();
    return true;
}

svanes::Entity Scenario::SpawnUnit(svanes::Vector2D position, UnitType type,
                                   std::uint32_t team) {
    auto &server = GetSimulation();
    auto &world = server.world;
    Unit unit(world, terrain, position, type, team);
    const auto id = unit.GetEntity();
    try {
        unit.SetSupplied(IsSupplied(team, position));
        server.teams.try_emplace(team, control);
        const auto &model = world.AddComponent<Unit>(id, std::move(unit));
        units.emplace(
            id,
            UnitState{.transform = world.GetComponent<svanes::Transform>(id),
                      .team = model.GetTeam(),
                      .type = model.GetType(),
                      .current_health = model.GetCurrentHealth(),
                      .morale = model.GetMorale(world)});
    } catch (...) {
        world.DestroyEntity(id);
        throw;
    }
    return id;
}

void Scenario::RemoveUnit(svanes::Entity id) {
    auto &world = GetSimulation().world;
    if (units.erase(id) != 0) {
        world.DestroyEntity(id);
    }
}

bool Scenario::MoveUnit(const MoveOrder &order) {
    auto &world = GetSimulation().world;
    if (!units.contains(order.unit)) {
        return false;
    }

    world.GetComponent<Unit>(order.unit)
        .SetDestination(world, order.destination);
    return true;
}

bool Scenario::PursueUnit(const PursueOrder &order) {
    auto &world = GetSimulation().world;
    if (!units.contains(order.unit)) {
        return false;
    }
    world.GetComponent<Unit>(order.unit).SetPursuit(world, order.target);
    return true;
}

void Scenario::Advance(svanes::TicCount delta_tics) {
    auto &server = GetSimulation();
    server.territory_elapsed_tics += delta_tics;

    // Income goes to the owners at the start of the step, before captures.
    const bool pay = delta_tics >= server.tics_until_income;
    server.tics_until_income =
        pay ? kIncomeInterval : server.tics_until_income - delta_tics;
    if (pay) {
        for (const auto &city : cities) {
            if (city.owner) {
                money[*city.owner] += kCityIncome;
            }
        }
    }

    // Fade influence once per step and check whether a stamp is due.
    for (auto &[team, state] : server.teams) {
        state.influence.Fade(static_cast<float>(delta_tics) /
                                 svanes::TicsPerSecond,
                             kControlHalfLifeSeconds);
    }
    const bool stamp = delta_tics >= server.tics_until_stamp;
    server.tics_until_stamp =
        stamp ? kControlStampInterval : server.tics_until_stamp - delta_tics;
    if (stamp) {
        // Rebuild influence from current sources.
        for (auto &[team, state] : server.teams) {
            state.influence.Clear();
        }
        for (const auto &city : cities) {
            if (!city.owner) {
                continue;
            }
            server.teams.at(*city.owner)
                .influence.Stamp(
                    city.position, kCityControlStrength, kCityControlRadius,
                    MakeLandControlDecay(terrain, city.position, control.origin,
                                         kCityControlRadius));
        }
    }

    // Stamp from the accepted position after resolving each unit's movement.
    for (auto &[id, state] : units) {
        auto &unit = server.world.GetComponent<Unit>(id);
        if (unit.GetCurrentHealth() <= 0.0F) {
            continue;
        }
        unit.PhysicsUpdate(server.world);
        const auto &pose = server.world.GetComponent<svanes::Transform>(id);
        const svanes::Vector2D position{pose.x, pose.y};
        unit.SetSupplied(IsSupplied(state.team, position));
        if (stamp) {
            const auto &rules = unit.GetRules();
            server.teams.at(state.team)
                .influence.Stamp(
                    position, unit.GetStrength(), rules.control_radius,
                    MakeLandControlDecay(terrain, position, control.origin,
                                         rules.control_radius));
        }
    }
    // Combat uses the accepted positions of all units for this step.
    for (auto &[id, state] : units) {
        server.world.GetComponent<Unit>(id).UpdateCombat(server.world);
    }

    // Refresh the roster after combat so the snapshot includes damage and
    // omits units killed during this step.
    for (auto it = units.begin(); it != units.end();) {
        const auto id = it->first;
        auto &unit = server.world.GetComponent<Unit>(id);
        if (unit.GetCurrentHealth() <= 0.0F) {
            ++it;
            RemoveUnit(id);
            continue;
        }
        auto &state = it->second;
        unit.UpdateMorale(server.world);
        state.transform = server.world.GetComponent<svanes::Transform>(id);
        state.current_health = unit.GetCurrentHealth();
        state.morale = unit.GetMorale(server.world);
        ++it;
    }

    if (!stamp) {
        return;
    }
    UpdateTerritory(server.territory_elapsed_tics);
    server.territory_elapsed_tics = 0;
    CaptureCities();
    UpdateSupply();
}

void Scenario::UpdateSupply() {
    auto &server = GetSimulation();
    auto &supplied = server.supplied;
    std::fill(supplied.begin(), supplied.end(), 0);
    std::vector<std::size_t> pending;
    pending.reserve(supplied.size());
    const auto position = [&](std::size_t cell) {
        return svanes::Vector2D{
            control.origin.x +
                (cell % control.columns + 0.5F) * control.cell_size,
            control.origin.y +
                (cell / control.columns + 0.5F) * control.cell_size};
    };
    // An owned city supplies its cell if it can reach the center over land
    // and the cell belongs to the same team.
    for (const auto &city : cities) {
        if (!city.owner) {
            continue;
        }
        const auto cell = (city.position - control.origin) /
                          static_cast<float>(control.cell_size);
        const auto x = static_cast<std::uint32_t>(std::floor(cell.x));
        const auto y = static_cast<std::uint32_t>(std::floor(cell.y));
        const auto index = static_cast<std::size_t>(y) * control.columns + x;
        const auto &owner = territory_owners[index];
        if (supplied[index] || owner.contested || owner.team != city.owner ||
            !terrain.CanTraverse(city.position, position(index), false)) {
            continue;
        }
        supplied[index] = 1;
        pending.push_back(index);
    }

    // Extend supply through same-team, uncontested cells linked by land.
    for (std::size_t cursor = 0; cursor < pending.size(); ++cursor) {
        const auto cell = pending[cursor];
        const auto visit = [&](std::size_t next) {
            const auto &owner = territory_owners[next];
            if (supplied[next] || owner.contested ||
                owner.team != territory_owners[cell].team ||
                !terrain.CanTraverse(position(cell), position(next), false)) {
                return;
            }
            supplied[next] = 1;
            pending.push_back(next);
        };
        if (cell % control.columns != 0) {
            visit(cell - 1);
        }
        if (cell % control.columns + 1 < control.columns) {
            visit(cell + 1);
        }
        if (cell >= control.columns) {
            visit(cell - control.columns);
        }
        if (cell + control.columns < supplied.size()) {
            visit(cell + control.columns);
        }
    }
    for (auto &[id, state] : units) {
        auto &unit = server.world.GetComponent<Unit>(id);
        const auto &pose = server.world.GetComponent<svanes::Transform>(id);
        unit.SetSupplied(IsSupplied(state.team, {pose.x, pose.y}));
        state.morale = unit.GetMorale(server.world);
    }
}

void Scenario::CaptureCities() {
    for (auto &city : cities) {
        const auto cell = (city.position - control.origin) /
                          static_cast<float>(control.cell_size);
        const auto ownership =
            GetTerritoryOwner(static_cast<std::uint32_t>(std::floor(cell.x)),
                              static_cast<std::uint32_t>(std::floor(cell.y)));
        if (ownership.team) {
            city.owner = ownership.team;
        }
    }
}

void Scenario::UpdateTerritory(svanes::TicCount elapsed_tics) {
    auto &server = GetSimulation();
    const float capture =
        kTerritoryCaptureRate *
        (static_cast<float>(elapsed_tics) / svanes::TicsPerSecond);
    for (std::uint32_t y = 0; y < control.rows; ++y) {
        for (std::uint32_t x = 0; x < control.columns; ++x) {
            TerritoryOwnership ownership;
            float highest = 0.0F;
            for (auto &[team, state] : server.teams) {
                // A team's net influence is measured against its strongest
                // rival in this cell.
                float opposing = 0.0F;
                for (const auto &[other_team, other] : server.teams) {
                    if (other_team != team) {
                        opposing =
                            std::max(opposing, other.influence.ReadCell(x, y));
                    }
                }
                const float advantage =
                    state.influence.ReadCell(x, y) - opposing;
                const float value = std::clamp(state.territory.ReadCell(x, y) +
                                                   advantage * capture,
                                               0.0F, kMaxTerritory);
                state.territory.SetCell(x, y, value);
                if (value > highest) {
                    highest = value;
                    ownership.team = team;
                    ownership.contested = false;
                } else if (value > 0.0F && value == highest) {
                    ownership.team.reset();
                    ownership.contested = true;
                }
            }
            territory_owners[static_cast<std::size_t>(y) * control.columns +
                             x] = ownership;
        }
    }
}

svanes::NetworkMessage Scenario::MakeSnapshot() const {
    if (!std::in_range<std::uint32_t>(units.size())) {
        throw std::length_error("Too many units for a scenario snapshot.");
    }

    svanes::MessageWriter writer;
    writer.WriteUint32(static_cast<std::uint32_t>(units.size()));
    writer.WriteUint32(static_cast<std::uint32_t>(money.size()));
    for (const auto &[id, state] : units) {
        writer.WriteUint32(id);
        writer.WriteFloat32(state.transform.x);
        writer.WriteFloat32(state.transform.y);
        writer.WriteFloat32(state.transform.rotation);
        writer.WriteUint32(state.team);
        writer.WriteUint8(static_cast<std::uint8_t>(state.type));
        writer.WriteFloat32(state.current_health);
        writer.WriteFloat32(state.morale);
    }

    for (const auto &ownership : territory_owners) {
        writer.WriteBool(ownership.team.has_value());
        writer.WriteUint32(ownership.team.value_or(0));
        writer.WriteBool(ownership.contested);
    }

    for (const auto &city : cities) {
        writer.WriteBool(city.owner.has_value());
        writer.WriteUint32(city.owner.value_or(0));
    }

    for (const auto &[team, amount] : money) {
        writer.WriteUint32(team);
        writer.WriteUint32(amount);
    }
    return writer.Finish();
}

void Scenario::ApplySnapshot(const svanes::NetworkMessage &message) {
    if (simulation) {
        throw std::logic_error(
            "A server scenario cannot receive a client view.");
    }

    svanes::MessageReader reader(message);
    const auto count = reader.ReadUint32();
    const auto money_count = reader.ReadUint32();
    const auto grid_bytes = territory_owners.size() * kTerritoryRecordBytes +
                            cities.size() * kCityRecordBytes;
    if (reader.Remaining() < grid_bytes ||
        reader.Remaining() - grid_bytes !=
            static_cast<std::uint64_t>(count) * kUnitRecordBytes +
                static_cast<std::uint64_t>(money_count) * kMoneyRecordBytes) {
        throw std::invalid_argument(
            "Scenario snapshot has an invalid roster, control grid, or money "
            "size.");
    }

    std::map<svanes::Entity, UnitState> received;
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto id = reader.ReadUint32();
        const svanes::Transform transform{.x = reader.ReadFloat32(),
                                          .y = reader.ReadFloat32(),
                                          .rotation = reader.ReadFloat32()};
        const auto team = reader.ReadUint32();
        const auto type = ReadUnitType(reader);
        const auto current_health = reader.ReadFloat32();
        const auto morale = reader.ReadFloat32();
        if (!std::isfinite(transform.x) || !std::isfinite(transform.y) ||
            !std::isfinite(transform.rotation)) {
            throw std::invalid_argument(
                "Scenario snapshot contains a nonfinite unit transform.");
        }
        if (!std::isfinite(current_health) || current_health < 0.0F ||
            !std::isfinite(morale) || morale < 0.0F || morale > 100.0F) {
            throw std::invalid_argument(
                "Scenario snapshot contains invalid unit combat stats.");
        }

        if (!received
                 .emplace(id, UnitState{.transform = transform,
                                        .team = team,
                                        .type = type,
                                        .current_health = current_health,
                                        .morale = morale})
                 .second) {
            throw std::invalid_argument(
                "Scenario snapshot contains a duplicate unit ID.");
        }
    }

    std::vector<TerritoryOwnership> owners;
    owners.reserve(territory_owners.size());
    for (std::size_t index = 0; index < territory_owners.size(); ++index) {
        const bool has_owner = reader.ReadBool();
        const auto team = reader.ReadUint32();
        const bool contested = reader.ReadBool();
        if ((has_owner && contested) || (!has_owner && team != 0)) {
            throw std::invalid_argument(
                "Scenario snapshot contains invalid territory ownership.");
        }
        owners.push_back(
            {.team = has_owner ? std::optional{team} : std::nullopt,
             .contested = contested});
    }

    // The map already supplies the city positions in snapshot order.

    std::vector<City> received_cities = cities;
    for (auto &city : received_cities) {
        const bool has_owner = reader.ReadBool();
        const auto team = reader.ReadUint32();
        if (!has_owner && team != 0) {
            throw std::invalid_argument(
                "Scenario snapshot contains invalid city ownership.");
        }
        city.owner = has_owner ? std::optional{team} : std::nullopt;
    }

    std::map<std::uint32_t, std::uint32_t> received_money;
    for (std::uint32_t i = 0; i < money_count; ++i) {
        const auto team = reader.ReadUint32();
        const auto amount = reader.ReadUint32();
        if (!received_money.emplace(team, amount).second) {
            throw std::invalid_argument(
                "Scenario snapshot contains a duplicate money entry.");
        }
    }

    money.swap(received_money);
    cities.swap(received_cities);
    territory_owners.swap(owners);
    units.swap(received);
}

} // namespace marching_orders
