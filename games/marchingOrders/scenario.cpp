#include "scenario.hpp"

#include "supply_system.hpp"
#include "transport_system.hpp"
#include "units/nuclear_missile.hpp"
#include "utils/influence_map.hpp"

#include <svanes/network/message_serialization.hpp>
#include <svanes/registry.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <set>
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
constexpr std::size_t kUnitRecordBytes = 3 * sizeof(std::uint32_t) +
                                         5 * sizeof(float) + sizeof(UnitType) +
                                         sizeof(std::uint8_t);

// Bytes occupied by one control cell's ownership record in a snapshot.
constexpr std::size_t kTerritoryRecordBytes =
    2 * sizeof(std::uint8_t) + sizeof(std::uint32_t);

// Bytes occupied by one team's balance record in a snapshot.
constexpr std::size_t kMoneyRecordBytes = 2 * sizeof(std::uint32_t);

// Bytes occupied by a city record before its buildings' production queues.
constexpr std::size_t kCityRecordBytes =
    2 * sizeof(float) + 2 * sizeof(std::uint8_t) + sizeof(std::uint32_t);

// Building types in the order their production queues appear in a snapshot.
constexpr std::array kBuildingSnapshotOrder{
    BuildingType::Barracks, BuildingType::Factory, BuildingType::NuclearSilo,
    BuildingType::Dockyard};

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
 * Tracks a nuclear explosion while its lethal radius expands.
 *
 * FIELDS:
 * - position is the impact point in world coordinates.
 * - elapsed is the expansion time elapsed in simulation tics.
 */
struct NuclearBlast {
    svanes::Vector2D position;
    svanes::TicCount elapsed = 0;
};

/**
 * Holds the state used to advance a match on the server.
 *
 * FIELDS:
 * - world contains the units' movement and physics components.
 * - supply caches land connections to friendly cities.
 * - transport carries land units across the sea on ships.
 * - teams holds each team's control state, keyed by team ID.
 * - tics_until_stamp counts the simulation tics before influence is rebuilt.
 *   It starts at zero so the first simulation step includes a stamp pass.
 * - territory_elapsed_tics counts the simulation tics since territory was last
 *   updated.
 * - missile_targets maps each nuke to its world-space destination.
 * - nuclear_blasts holds active impacts and their elapsed expansion time.
 * - nuclear_impacts queues world-space impact positions for client broadcasts.
 */
struct Scenario::Simulation {
    svanes::Registry &world;
    SupplySystem supply;
    TransportSystem transport;
    std::map<std::uint32_t, TeamControl> teams;
    svanes::TicCount tics_until_stamp = 0;
    svanes::TicCount territory_elapsed_tics = 0;
    std::map<svanes::Entity, svanes::Vector2D> missile_targets;
    std::vector<NuclearBlast> nuclear_blasts;
    std::vector<svanes::Vector2D> nuclear_impacts;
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

svanes::NetworkMessage ProductionOrder::Encode() const {
    svanes::MessageWriter writer;
    writer.WriteUint8(static_cast<std::uint8_t>(OrderType::Produce));
    writer.WriteUint32(city);
    writer.WriteUint8(static_cast<std::uint8_t>(building));
    writer.WriteUint8(static_cast<std::uint8_t>(type));
    return writer.Finish();
}

ProductionOrder ProductionOrder::Decode(const svanes::NetworkMessage &message) {
    svanes::MessageReader reader(message);
    if (reader.ReadUint8() != static_cast<std::uint8_t>(OrderType::Produce)) {
        throw std::invalid_argument("Expected a production request.");
    }
    const ProductionOrder order{
        .city = reader.ReadUint32(),
        .building = static_cast<BuildingType>(reader.ReadUint8()),
        .type = ReadUnitType(reader)};
    if (reader.Remaining() != 0 || order.building > BuildingType::Dockyard) {
        throw std::invalid_argument("Invalid production request.");
    }
    return order;
}

svanes::NetworkMessage TargetSiloOrder::Encode() const {
    svanes::MessageWriter writer;
    writer.WriteUint8(static_cast<std::uint8_t>(OrderType::TargetSilo));
    writer.WriteUint32(city);
    writer.WriteFloat32(target.x);
    writer.WriteFloat32(target.y);
    return writer.Finish();
}

TargetSiloOrder TargetSiloOrder::Decode(const svanes::NetworkMessage &message) {
    svanes::MessageReader reader(message);
    if (reader.ReadUint8() !=
        static_cast<std::uint8_t>(OrderType::TargetSilo)) {
        throw std::invalid_argument("Expected a silo targeting request.");
    }
    const TargetSiloOrder order{
        .city = reader.ReadUint32(),
        .target = {reader.ReadFloat32(), reader.ReadFloat32()}};
    if (reader.Remaining() != 0) {
        throw std::invalid_argument("Invalid silo targeting request.");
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
}

Scenario::Scenario(const Terrain &terrain, svanes::Registry &world,
                   std::vector<City> cities)
    : Scenario(terrain) {
    this->cities = std::move(cities);
    simulation = std::make_unique<Simulation>(
        world, SupplySystem{terrain, control}, TransportSystem{world, *this});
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
    return economy.Balances();
}

const std::vector<TerritoryOwnership> &Scenario::GetTerritoryOwners() const {
    return territory_owners;
}

float Scenario::GetTerritoryValue(std::uint32_t team, std::uint32_t x,
                                  std::uint32_t y) const {
    return GetSimulation().teams.at(team).territory.ReadCell(x, y);
}

TerritoryOwnership Scenario::GetTerritoryOwner(std::uint32_t x,
                                               std::uint32_t y) const {
    if (x >= control.columns || y >= control.rows) {
        throw std::out_of_range("Territory cell is outside the grid.");
    }
    return territory_owners[static_cast<std::size_t>(y) * control.columns + x];
}

TerrainCellEntry Scenario::TerritoryEntryFor(std::uint32_t team) const {
    return [this, team](TerrainCell from, TerrainCell to) {
        // The two grids share an origin, so each control cell groups a fixed
        // number of terrain cells along each axis.
        const auto size = static_cast<std::int32_t>(control.cell_size);
        const auto x = to.first / size;
        const auto y = to.second / size;
        return (from.first / size == x && from.second / size == y) ||
               GetTerritoryOwner(x, y).team == team;
    };
}

bool Scenario::IsSupplied(std::uint32_t team, svanes::Vector2D position) const {
    return GetSimulation().supply.IsSupplied(territory_owners, team, position);
}

bool Scenario::AssignStartingCity(std::uint32_t team) {
    auto &server = GetSimulation();
    if (!ClaimStartingCity(cities, team)) {
        return false;
    }
    server.teams.try_emplace(team, control);
    economy.RegisterTeam(team);
    UpdateSupply();
    return true;
}

svanes::Entity Scenario::SpawnUnit(svanes::Vector2D position, UnitType type,
                                   std::uint32_t team) {
    if (type == UnitType::NuclearMissile) {
        throw std::invalid_argument("Missiles must launch from a silo.");
    }
    auto &server = GetSimulation();
    auto &world = server.world;
    Unit unit(world, *this, position, type, team);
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
    if (type == UnitType::Ship) {
        server.transport.AddShip(id);
    }
    return id;
}

void Scenario::QueueProduction(const ProductionOrder &order,
                               std::uint32_t team) {
    GetSimulation();
    if (order.city >= cities.size() || cities[order.city].owner != team) {
        throw std::invalid_argument(
            "Team does not own the requested facility.");
    }
    auto &city = cities[order.city];
    const auto building =
        std::ranges::find(city.buildings, order.building, &Building::type);
    if (building == city.buildings.end()) {
        throw std::invalid_argument("The city does not have that facility.");
    }
    const auto types = building->ProductionTypes();
    if (std::ranges::find(types, order.type) == types.end()) {
        throw std::invalid_argument("The facility cannot produce that unit.");
    }
    const auto &rules = RulesFor(order.type);
    const auto position = building->WorldPosition(city.position);
    if (!terrain.CanTraverse(position, position, rules.terrain)) {
        throw std::invalid_argument("The facility cannot deploy this unit.");
    }

    building->production_queue.push_back(order.type);
    try {
        economy.Spend(team, rules.cost);
    } catch (...) {
        building->production_queue.pop_back();
        throw;
    }
    if (building->production_queue.size() == 1) {
        building->production_remaining = rules.production_time;
    }
}

void Scenario::TargetSilo(const TargetSiloOrder &order, std::uint32_t team) {
    GetSimulation();
    if (order.city >= cities.size() || cities[order.city].owner != team ||
        !terrain.CellAt(order.target)) {
        throw std::invalid_argument("Invalid silo target order.");
    }
    auto &city = cities[order.city];
    const auto silo = std::ranges::find(
        city.buildings, BuildingType::NuclearSilo, &Building::type);
    if (silo == city.buildings.end()) {
        throw std::invalid_argument("The city has no nuclear silo.");
    }
    silo->missile_target = order.target;
    LaunchNuclearMissile(*silo, city);
}

void Scenario::LaunchNuclearMissile(Building &silo, const City &city) {
    if (silo.missile_stockpile == 0 || !silo.missile_target) {
        return;
    }
    auto &server = GetSimulation();
    const auto position = silo.WorldPosition(city.position);
    const auto target = *silo.missile_target;
    const auto direction = target - position;
    const auto id = server.world.CreateEntity();
    try {
        // If either insertion throws, remove the entity and partial state.
        units.emplace(
            id, UnitState{.transform = {.x = position.x,
                                        .y = position.y,
                                        .rotation = std::atan2(direction.y,
                                                               direction.x)},
                          .team = *city.owner,
                          .type = UnitType::NuclearMissile,
                          .current_health = NuclearMissileRules.max_health,
                          .morale = 100.0F});
        server.missile_targets.emplace(id, target);
    } catch (...) {
        units.erase(id);
        server.world.DestroyEntity(id);
        throw;
    }
    --silo.missile_stockpile;
    silo.missile_target.reset();
}

void Scenario::AdvanceNuclearMissiles(svanes::TicCount elapsed_tics) {
    auto &server = GetSimulation();
    const float travel =
        kNuclearMissileSpeed *
        (static_cast<float>(elapsed_tics) / svanes::TicsPerSecond);
    // Advance the iterator before RemoveUnit erases the current flight entry.
    for (auto flight = server.missile_targets.begin();
         flight != server.missile_targets.end();) {
        const auto [id, target] = *flight++;
        auto &pose = units.at(id).transform;
        const auto offset = target - svanes::Vector2D{pose.x, pose.y};
        const float distance = std::hypot(offset.x, offset.y);
        if (distance <= travel) {
            // Record the impact for gameplay and broadcast its visual event.
            server.nuclear_blasts.push_back({.position = target});
            server.nuclear_impacts.push_back(target);
            RemoveUnit(id);
        } else {
            const auto step = offset * (travel / distance);
            pose.x += step.x;
            pose.y += step.y;
        }
    }
}

void Scenario::AdvanceNuclearBlasts(svanes::TicCount elapsed_tics) {
    auto &blasts = GetSimulation().nuclear_blasts;
    std::erase_if(blasts, [&](NuclearBlast &blast) {
        // Clamp at full expansion so later steps cannot extend the lifetime.
        blast.elapsed +=
            std::min(elapsed_tics, kNuclearBlastExpansion - blast.elapsed);
        const float radius = kNuclearBlastRadius *
                             static_cast<float>(blast.elapsed) /
                             kNuclearBlastExpansion;

        // Collect the victims first, since removing a ship also removes its
        // cargo from the roster.
        std::vector<svanes::Entity> destroyed;
        for (const auto &[id, state] : units) {
            const float dx = state.transform.x - blast.position.x;
            const float dy = state.transform.y - blast.position.y;
            // Compare squared distances to avoid a square root per unit.
            if (dx * dx + dy * dy <= radius * radius) {
                destroyed.push_back(id);
            }
        }
        for (const auto id : destroyed) {
            RemoveUnit(id);
        }
        return blast.elapsed == kNuclearBlastExpansion;
    });
}

std::vector<svanes::Vector2D> Scenario::TakeNuclearImpacts() {
    return std::exchange(GetSimulation().nuclear_impacts, {});
}

bool Scenario::HasActiveNuclearMissilesOrBlasts() const {
    const auto &server = GetSimulation();
    return !server.missile_targets.empty() || !server.nuclear_blasts.empty();
}

void Scenario::RemoveUnit(svanes::Entity id) {
    auto &server = GetSimulation();
    server.missile_targets.erase(id);
    if (!units.contains(id)) {
        return;
    }
    const auto cargo = server.transport.RemoveUnit(id);
    units.erase(id);
    server.world.DestroyEntity(id);
    if (cargo) {
        RemoveUnit(*cargo);
    }
}

bool Scenario::MoveUnit(const MoveOrder &order) {
    auto &server = GetSimulation();
    if (!server.world.HasComponent<Unit>(order.unit)) {
        return false;
    }
    server.transport.MoveUnit(order.unit, order.destination);
    return true;
}

bool Scenario::PursueUnit(const PursueOrder &order) {
    auto &server = GetSimulation();
    auto &world = server.world;
    if (!world.HasComponent<Unit>(order.unit)) {
        return false;
    }
    auto &unit = world.GetComponent<Unit>(order.unit);
    if (unit.GetCarrier() || unit.GetType() == UnitType::Ship) {
        throw std::invalid_argument(
            "Ships and units aboard them cannot pursue enemies.");
    }
    unit.SetPursuit(world, order.target);
    server.transport.CancelRequest(order.unit);
    return true;
}

std::vector<svanes::Entity> Scenario::UpdateUnitMovement() {
    auto &world = GetSimulation().world;
    std::vector<svanes::Entity> colliders;
    colliders.reserve(units.size());
    for (const auto &[id, state] : units) {
        if (state.type == UnitType::NuclearMissile) {
            continue;
        }
        auto &unit = world.GetComponent<Unit>(id);
        if (unit.GetCurrentHealth() <= 0.0F || unit.GetCarrier()) {
            continue;
        }
        unit.PhysicsUpdate(world);
        colliders.push_back(id);
    }

    return colliders;
}

void Scenario::Advance(svanes::TicCount delta_tics) {
    auto &server = GetSimulation();
    server.territory_elapsed_tics += delta_tics;

    // Income goes to the owners at the start of the step, before captures.
    economy.Advance(cities, delta_tics);

    // Board and land units using the positions accepted after movement.
    server.transport.Update(delta_tics);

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

    // Stamp from the positions accepted after movement and separation.
    for (auto &[id, state] : units) {
        if (state.type == UnitType::NuclearMissile) {
            continue;
        }
        auto &unit = server.world.GetComponent<Unit>(id);
        if (unit.GetCurrentHealth() <= 0.0F || unit.GetCarrier()) {
            continue;
        }
        const auto &pose = server.world.GetComponent<svanes::Transform>(id);
        const svanes::Vector2D position{pose.x, pose.y};
        unit.SetSupplied(IsSupplied(state.team, position));
        if (stamp && unit.GetRules().control_strength != 0.0F) {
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
        if (state.type == UnitType::NuclearMissile) {
            continue;
        }
        auto &unit = server.world.GetComponent<Unit>(id);
        if (!unit.GetCarrier()) {
            unit.UpdateCombat(server.world);
        }
    }

    // Refresh the roster after combat so the snapshot includes damage and
    // omits units killed during this step.
    for (auto it = units.begin(); it != units.end();) {
        const auto id = it->first;
        if (it->second.type == UnitType::NuclearMissile) {
            ++it;
            continue;
        }
        auto &unit = server.world.GetComponent<Unit>(id);
        if (unit.GetCurrentHealth() <= 0.0F) {
            ++it;
            RemoveUnit(id);
            continue;
        }
        auto &state = it->second;
        state.carrier = unit.GetCarrier();
        auto &pose = server.world.GetComponent<svanes::Transform>(id);
        if (state.carrier) {
            // Cargo rides at its ship's position, and its morale holds
            // until it lands.
            pose = server.world.GetComponent<svanes::Transform>(*state.carrier);
        } else {
            unit.UpdateMorale(server.world);
        }
        state.transform = pose;
        state.current_health = unit.GetCurrentHealth();
        state.morale = unit.GetMorale(server.world);
        ++it;
    }

    if (stamp) {
        UpdateTerritory(server.territory_elapsed_tics);
        server.territory_elapsed_tics = 0;
        CaptureCities();
        UpdateSupply();
    }

    AdvanceNuclearBlasts(delta_tics);
    AdvanceNuclearMissiles(delta_tics);
    AdvanceProduction(delta_tics);
}

void Scenario::AdvanceProduction(svanes::TicCount elapsed_tics) {
    for (auto &city : cities) {
        if (!city.owner) {
            continue;
        }
        for (auto &building : city.buildings) {
            auto time = elapsed_tics;
            auto &queue = building.production_queue;
            auto &remaining = building.production_remaining;
            while (!queue.empty() && time >= remaining) {
                if (building.type == BuildingType::NuclearSilo) {
                    // Store completed missiles until a target is available.
                    ++building.missile_stockpile;
                    LaunchNuclearMissile(building, city);
                } else {
                    SpawnUnit(building.WorldPosition(city.position),
                              queue.front(), *city.owner);
                }
                time -= remaining;
                queue.pop_front();
                remaining =
                    queue.empty() ? 0 : RulesFor(queue.front()).production_time;
            }
            if (!queue.empty()) {
                remaining -= time;
            }
        }
    }
}

void Scenario::UpdateSupply() {
    auto &server = GetSimulation();
    server.supply.Rebuild(territory_owners, cities);
    for (auto &[id, state] : units) {
        if (state.type == UnitType::NuclearMissile) {
            continue;
        }
        auto &unit = server.world.GetComponent<Unit>(id);
        if (unit.GetCarrier()) {
            continue;
        }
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
        city.Capture(ownership.team);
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

    const auto &money = economy.Balances();
    svanes::MessageWriter writer;
    writer.WriteUint32(static_cast<std::uint32_t>(units.size()));
    writer.WriteUint32(static_cast<std::uint32_t>(money.size()));
    writer.WriteUint32(static_cast<std::uint32_t>(cities.size()));
    for (const auto &[id, state] : units) {
        writer.WriteUint32(id);
        writer.WriteFloat32(state.transform.x);
        writer.WriteFloat32(state.transform.y);
        writer.WriteFloat32(state.transform.rotation);
        writer.WriteUint32(state.team);
        writer.WriteUint8(static_cast<std::uint8_t>(state.type));
        writer.WriteFloat32(state.current_health);
        writer.WriteFloat32(state.morale);
        writer.WriteBool(state.carrier.has_value());
        writer.WriteUint32(state.carrier.value_or(0));
    }

    for (const auto &ownership : territory_owners) {
        writer.WriteBool(ownership.team.has_value());
        writer.WriteUint32(ownership.team.value_or(0));
        writer.WriteBool(ownership.contested);
    }

    for (const auto &city : cities) {
        writer.WriteFloat32(city.position.x);
        writer.WriteFloat32(city.position.y);
        writer.WriteBool(city.owner.has_value());
        writer.WriteUint32(city.owner.value_or(0));
        std::uint8_t buildings = 0;
        for (const auto &building : city.buildings) {
            buildings |= 1U << std::to_underlying(building.type);
        }
        writer.WriteUint8(buildings);
        for (const auto type : kBuildingSnapshotOrder) {
            const auto building =
                std::ranges::find(city.buildings, type, &Building::type);
            if (building == city.buildings.end()) {
                continue;
            }
            if (type == BuildingType::NuclearSilo) {
                writer.WriteUint32(building->missile_stockpile);
            }
            if (type == BuildingType::Dockyard) {
                writer.WriteFloat32(building->offset.x);
                writer.WriteFloat32(building->offset.y);
            }
            const auto &queue = building->production_queue;
            if (!std::in_range<std::uint32_t>(queue.size())) {
                throw std::length_error(
                    "Production queue exceeds snapshot size.");
            }
            writer.WriteUint32(static_cast<std::uint32_t>(queue.size()));
            if (!queue.empty()) {
                writer.WriteUint64(building->production_remaining);
                for (const auto unit : queue) {
                    writer.WriteUint8(static_cast<std::uint8_t>(unit));
                }
            }
        }
    }

    for (const auto &[team, amount] : money) {
        writer.WriteUint32(team);
        writer.WriteUint32(amount);
    }
    return writer.Finish();
}

void Scenario::ApplySnapshot(std::span<const std::byte> message) {
    if (simulation) {
        throw std::logic_error(
            "A server scenario cannot receive a client view.");
    }

    svanes::MessageReader reader(message);
    const auto count = reader.ReadUint32();
    const auto money_count = reader.ReadUint32();
    const auto city_count = reader.ReadUint32();
    const auto grid_bytes = territory_owners.size() * kTerritoryRecordBytes;
    if (reader.Remaining() < grid_bytes ||
        reader.Remaining() - grid_bytes <
            static_cast<std::uint64_t>(count) * kUnitRecordBytes +
                static_cast<std::uint64_t>(money_count) * kMoneyRecordBytes +
                static_cast<std::uint64_t>(city_count) * kCityRecordBytes) {
        throw std::invalid_argument(
            "Scenario snapshot has an invalid roster, control grid, money, or "
            "city size.");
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
        const bool aboard = reader.ReadBool();
        const auto carrier = reader.ReadUint32();
        if (!aboard && carrier != 0) {
            throw std::invalid_argument(
                "Scenario snapshot contains an invalid unit carrier.");
        }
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
                 .emplace(id,
                          UnitState{.transform = transform,
                                    .team = team,
                                    .type = type,
                                    .current_health = current_health,
                                    .morale = morale,
                                    .carrier = aboard ? std::optional{carrier}
                                                      : std::nullopt})
                 .second) {
            throw std::invalid_argument(
                "Scenario snapshot contains a duplicate unit ID.");
        }
    }

    // Each carrier must be a ship of the cargo's team carrying nothing else.
    std::set<svanes::Entity> carriers;
    for (const auto &[id, unit] : received) {
        if (!unit.carrier) {
            continue;
        }
        const auto ship = received.find(*unit.carrier);
        if (ship == received.end() || ship->second.type != UnitType::Ship ||
            ship->second.team != unit.team || ship->second.carrier ||
            unit.type == UnitType::Ship ||
            !carriers.insert(*unit.carrier).second) {
            throw std::invalid_argument(
                "Scenario snapshot contains invalid ship cargo.");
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

    std::vector<City> received_cities;
    received_cities.reserve(city_count);
    for (std::uint32_t i = 0; i < city_count; ++i) {
        const svanes::Vector2D position{reader.ReadFloat32(),
                                        reader.ReadFloat32()};
        const bool has_owner = reader.ReadBool();
        const auto team = reader.ReadUint32();
        const auto building_mask = reader.ReadUint8();
        if (building_mask >= (1U << kBuildingSnapshotOrder.size())) {
            throw std::invalid_argument(
                "Scenario snapshot contains unknown buildings.");
        }
        if (!std::isfinite(position.x) || !std::isfinite(position.y)) {
            throw std::invalid_argument(
                "Scenario snapshot contains a nonfinite city position.");
        }
        if (!has_owner && team != 0) {
            throw std::invalid_argument(
                "Scenario snapshot contains invalid city ownership.");
        }
        std::vector<Building> buildings;
        for (const auto type : kBuildingSnapshotOrder) {
            if ((building_mask & (1U << std::to_underlying(type))) == 0) {
                continue;
            }
            if (type == BuildingType::Dockyard) {
                const svanes::Vector2D offset{reader.ReadFloat32(),
                                              reader.ReadFloat32()};
                if (!std::isfinite(offset.x) || !std::isfinite(offset.y)) {
                    throw std::invalid_argument(
                        "Scenario snapshot contains a nonfinite dockyard.");
                }
                buildings.push_back({.type = type, .offset = offset});
            } else {
                buildings.push_back(MakeCityBuilding(type));
            }
            auto &building = buildings.back();
            if (type == BuildingType::NuclearSilo) {
                building.missile_stockpile = reader.ReadUint32();
            }
            const auto queued = reader.ReadUint32();
            if (queued == 0) {
                continue;
            }
            const auto remaining = reader.ReadUint64();
            if (!has_owner || remaining == 0 || queued > reader.Remaining()) {
                throw std::invalid_argument(
                    "Invalid production queue in snapshot.");
            }
            const auto allowed = building.ProductionTypes();
            for (std::uint32_t job = 0; job < queued; ++job) {
                const auto unit = ReadUnitType(reader);
                if (std::ranges::find(allowed, unit) == allowed.end()) {
                    throw std::invalid_argument(
                        "Invalid production unit in snapshot.");
                }
                building.production_queue.push_back(unit);
            }
            if (remaining >
                RulesFor(building.production_queue.front()).production_time) {
                throw std::invalid_argument(
                    "Invalid production time in snapshot.");
            }
            building.production_remaining = remaining;
        }
        received_cities.push_back(
            {.position = position,
             .owner = has_owner ? std::optional{team} : std::nullopt,
             .buildings = std::move(buildings)});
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
    if (reader.Remaining() != 0) {
        throw std::invalid_argument("Scenario snapshot has trailing data.");
    }

    economy.ReplaceBalances(std::move(received_money));
    cities.swap(received_cities);
    territory_owners.swap(owners);
    units.swap(received);
}

} // namespace marching_orders
