#include "terrain_pathfinding.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <optional>
#include <queue>
#include <tuple>

namespace marching_orders {

namespace {

// Terrain cells reachable in one search step.
constexpr std::array<TerrainCell, 4> kNeighbors{{
    {1, 0},
    {0, 1},
    {-1, 0},
    {0, -1},
}};

/**
 * Stores the best known route to a cell during the search.
 *
 * FIELDS:
 * - distance is the number of steps from the start, or the maximum value
 *   if the search has yet to reach the cell.
 * - previous is the grid index of the preceding cell on that route.
 */
struct PathRecord {
    std::int32_t distance = std::numeric_limits<std::int32_t>::max();
    std::size_t previous = 0;
};

// Estimated total distance, remaining distance to break ties, and cell index.
using SearchEntry = std::tuple<std::int32_t, std::int32_t, std::size_t>;

/**
 * Identifies how far a transport route has progressed across the sea.
 *
 * MEMBERS:
 * - BeforeSea is on land, before the unit boards.
 * - AtSea is aboard the ship in the main sea.
 * - AfterSea is on land, after the unit lands.
 */
enum class TransportPhase : std::uint8_t { BeforeSea, AtSea, AfterSea };

// Number of phases a transport route passes through.
constexpr std::size_t kTransportPhases = 3;

/**
 * Stores the fastest known transport route to a cell in one phase.
 *
 * FIELDS:
 * - time is the travel time from the start in seconds, or infinity if the
 *   search has yet to reach the state.
 * - previous is the search state preceding this one on that route.
 */
struct TransportRecord {
    float time = std::numeric_limits<float>::infinity();
    std::uint32_t previous = 0;
};

// Estimated total time, time so far, and search state.
using TransportEntry = std::tuple<float, float, std::size_t>;

} // namespace

std::vector<svanes::Vector2D>
FindTerrainPath(const Terrain &terrain, svanes::Vector2D from,
                svanes::Vector2D to, TerrainKind kind,
                const TerrainCellEntry &can_enter) {
    const bool water = kind == TerrainKind::Water;
    const auto start = terrain.CellAt(from);
    const auto goal = terrain.CellAt(to);
    if (!start || !goal ||
        terrain.IsWaterAt(start->first, start->second) != water ||
        terrain.IsWaterAt(goal->first, goal->second) != water) {
        return {};
    }
    if (terrain.CanTraverse(from, to, kind, can_enter)) {
        return {to};
    }

    const auto width = terrain.Width();
    const auto height = terrain.Height();
    const auto index_of = [width](std::int32_t x, std::int32_t y) {
        return static_cast<std::size_t>(y) * width + x;
    };

    // a* heuristic here is the Manhattan distance
    const auto heuristic = [&](std::int32_t x, std::int32_t y) {
        return std::abs(x - goal->first) + std::abs(y - goal->second);
    };

    const auto start_index = index_of(start->first, start->second);
    const auto goal_index = index_of(goal->first, goal->second);
    std::vector<PathRecord> records(static_cast<std::size_t>(width) * height);
    std::priority_queue<SearchEntry, std::vector<SearchEntry>, std::greater<>>
        frontier;

    records[start_index].distance = 0;
    const auto initial_estimate = heuristic(start->first, start->second);
    frontier.emplace(initial_estimate, initial_estimate, start_index);

    while (!frontier.empty()) {
        const auto [estimate, remaining, index] = frontier.top();
        frontier.pop();
        const auto distance = estimate - remaining;

        // A shorter route can supersede an entry already in the queue.
        if (distance != records[index].distance) {
            continue;
        }

        if (index == goal_index) {
            break;
        }

        const auto x = static_cast<std::int32_t>(index % width);
        const auto y = static_cast<std::int32_t>(index / width);
        for (const auto &[dx, dy] : kNeighbors) {
            const auto next_x = x + dx;
            const auto next_y = y + dy;
            if (next_x < 0 || next_x >= width || next_y < 0 ||
                next_y >= height ||
                terrain.IsWaterAt(next_x, next_y) != water ||
                (can_enter && !can_enter({x, y}, {next_x, next_y}))) {
                continue;
            }
            const auto next = index_of(next_x, next_y);
            const auto next_distance = distance + 1;
            if (next_distance < records[next].distance) {
                records[next] = {next_distance, index};
                const auto next_remaining = heuristic(next_x, next_y);
                frontier.emplace(next_distance + next_remaining, next_remaining,
                                 next);
            }
        }
    }

    if (records[goal_index].distance ==
        std::numeric_limits<std::int32_t>::max()) {
        return {};
    }

    std::vector<svanes::Vector2D> path{to};
    for (auto index = records[goal_index].previous; index != start_index;
         index = records[index].previous) {
        path.push_back(
            {static_cast<float>(index % width) + 0.5F - width * 0.5F,
             static_cast<float>(index / width) + 0.5F - height * 0.5F});
    }

    std::ranges::reverse(path);

    // Keep the last reachable point before each turn to skip extra cell steps.
    auto anchor = from;
    std::size_t kept = 0;
    for (std::size_t next = 1; next < path.size(); ++next) {
        if (!terrain.CanTraverse(anchor, path[next], kind, can_enter)) {
            anchor = path[next - 1];
            path[kept++] = anchor;
        }
    }

    path[kept++] = to;
    path.resize(kept);
    std::ranges::reverse(path);
    return path;
}

std::optional<TransportRoute>
FindTransportRoute(const Terrain &terrain, svanes::Vector2D from,
                   svanes::Vector2D to, float land_speed, float sea_speed,
                   const TerrainCellEntry &can_enter) {
    const auto start = terrain.CellAt(from);
    const auto goal = terrain.CellAt(to);
    if (!start || !goal || terrain.IsWaterAt(goal->first, goal->second)) {
        return std::nullopt;
    }
    const bool start_at_sea = terrain.IsSeaAt(start->first, start->second);
    if (terrain.IsWaterAt(start->first, start->second) && !start_at_sea) {
        return std::nullopt;
    }

    const auto width = terrain.Width();
    const auto height = terrain.Height();
    const auto cells = static_cast<std::size_t>(width) * height;
    const auto state_of = [&](TransportPhase phase, std::int32_t x,
                              std::int32_t y) {
        return static_cast<std::size_t>(phase) * cells +
               static_cast<std::size_t>(y) * width + x;
    };
    const auto phase_of = [&](std::size_t state) {
        return static_cast<TransportPhase>(state / cells);
    };
    const auto center_of = [&](std::size_t state) {
        const auto cell = state % cells;
        return svanes::Vector2D{
            static_cast<float>(cell % width) + 0.5F - width * 0.5F,
            static_cast<float>(cell / width) + 0.5F - height * 0.5F};
    };
    const float land_step = 1.0F / land_speed;
    const float sea_step = 1.0F / sea_speed;

    // Every step takes at least the faster of the two step times, so the
    // Manhattan distance at that pace never overestimates.
    const float fastest_step = std::min(land_step, sea_step);
    const auto heuristic = [&](std::int32_t x, std::int32_t y) {
        return fastest_step * static_cast<float>(std::abs(x - goal->first) +
                                                 std::abs(y - goal->second));
    };

    const auto start_state = state_of(start_at_sea ? TransportPhase::AtSea
                                                   : TransportPhase::BeforeSea,
                                      start->first, start->second);
    const auto goal_state =
        state_of(TransportPhase::AfterSea, goal->first, goal->second);
    std::vector<TransportRecord> records(kTransportPhases * cells);
    std::priority_queue<TransportEntry, std::vector<TransportEntry>,
                        std::greater<>>
        frontier;
    records[start_state].time = 0.0F;
    frontier.emplace(heuristic(start->first, start->second), 0.0F, start_state);

    while (!frontier.empty()) {
        const auto [estimate, time, state] = frontier.top();
        frontier.pop();

        // A faster route can supersede an entry already in the queue.
        if (time != records[state].time) {
            continue;
        }
        if (state == goal_state) {
            break;
        }

        const auto phase = phase_of(state);
        const auto x = static_cast<std::int32_t>(state % cells % width);
        const auto y = static_cast<std::int32_t>(state % cells / width);
        for (const auto &[dx, dy] : kNeighbors) {
            const auto next_x = x + dx;
            const auto next_y = y + dy;
            if (next_x < 0 || next_x >= width || next_y < 0 ||
                next_y >= height) {
                continue;
            }
            const bool water = terrain.IsWaterAt(next_x, next_y);
            if (water && (!terrain.IsSeaAt(next_x, next_y) ||
                          phase == TransportPhase::AfterSea)) {
                continue;
            }
            if (!water && phase == TransportPhase::BeforeSea && can_enter &&
                !can_enter({x, y}, {next_x, next_y})) {
                continue;
            }

            auto next_phase = phase;
            if (water && phase == TransportPhase::BeforeSea) {
                next_phase = TransportPhase::AtSea;
            } else if (!water && phase == TransportPhase::AtSea) {
                next_phase = TransportPhase::AfterSea;
            }
            const auto next = state_of(next_phase, next_x, next_y);
            const float next_time = time + (water ? sea_step : land_step);
            if (next_time < records[next].time) {
                records[next] = {next_time, static_cast<std::uint32_t>(state)};
                frontier.emplace(next_time + heuristic(next_x, next_y),
                                 next_time, next);
            }
        }
    }

    if (records[goal_state].time == std::numeric_limits<float>::infinity()) {
        return std::nullopt;
    }

    // Walk back from the goal and record the cells on either side of each
    // change of phase.
    TransportRoute route{.pickup = from, .embark = from};
    for (auto state = goal_state; state != start_state;
         state = records[state].previous) {
        const std::size_t previous = records[state].previous;
        if (phase_of(previous) == TransportPhase::BeforeSea &&
            phase_of(state) == TransportPhase::AtSea) {
            route.pickup = center_of(previous);
            route.embark = center_of(state);
        } else if (phase_of(previous) == TransportPhase::AtSea &&
                   phase_of(state) == TransportPhase::AfterSea) {
            route.disembark = center_of(previous);
            route.dropoff = center_of(state);
        }
    }
    return route;
}

} // namespace marching_orders
