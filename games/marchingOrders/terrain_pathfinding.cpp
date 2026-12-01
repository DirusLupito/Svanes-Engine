#include "terrain_pathfinding.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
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

} // namespace

std::vector<svanes::Vector2D>
FindTerrainPath(const Terrain &terrain, svanes::Vector2D from,
                svanes::Vector2D to, bool can_cross_water,
                const TerrainCellEntry &can_enter) {
    const auto start = terrain.CellAt(from);
    const auto goal = terrain.CellAt(to);
    if (!start || !goal ||
        (!can_cross_water && (terrain.IsWaterAt(start->first, start->second) ||
                              terrain.IsWaterAt(goal->first, goal->second)))) {
        return {};
    }
    if (terrain.CanTraverse(from, to, can_cross_water, can_enter)) {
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
                (!can_cross_water && terrain.IsWaterAt(next_x, next_y)) ||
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
        if (!terrain.CanTraverse(anchor, path[next], can_cross_water,
                                 can_enter)) {
            anchor = path[next - 1];
            path[kept++] = anchor;
        }
    }

    path[kept++] = to;
    path.resize(kept);
    std::ranges::reverse(path);
    return path;
}

} // namespace marching_orders
