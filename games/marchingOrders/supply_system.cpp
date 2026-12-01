#include "supply_system.hpp"
#include "scenario.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace marching_orders {

SupplySystem::SupplySystem(const Terrain &terrain, const ControlGrid &control)
    : terrain(terrain), control(control),
      supplied(static_cast<std::size_t>(control.columns) * control.rows, 0) {}

void SupplySystem::Rebuild(const std::vector<TerritoryOwnership> &owners,
                           std::span<const City> cities) {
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
        const auto &owner = owners[index];
        if (supplied[index] || owner.contested || owner.team != city.owner ||
            !terrain.CanTraverse(city.position, position(index),
                                 TerrainKind::Land)) {
            continue;
        }
        supplied[index] = 1;
        pending.push_back(index);
    }

    // Extend supply through same-team, uncontested cells linked by land.
    for (std::size_t cursor = 0; cursor < pending.size(); ++cursor) {
        const auto cell = pending[cursor];
        const auto visit = [&](std::size_t next) {
            const auto &owner = owners[next];
            if (supplied[next] || owner.contested ||
                owner.team != owners[cell].team ||
                !terrain.CanTraverse(position(cell), position(next),
                                     TerrainKind::Land)) {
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
}

bool SupplySystem::IsSupplied(const std::vector<TerritoryOwnership> &owners,
                              std::uint32_t team,
                              svanes::Vector2D position) const {
    const auto cell = terrain.CellAt(position);
    if (!cell || terrain.IsWaterAt(cell->first, cell->second)) {
        return false;
    }
    const auto x = static_cast<std::uint32_t>(cell->first) / control.cell_size;
    const auto y = static_cast<std::uint32_t>(cell->second) / control.cell_size;
    const auto index = static_cast<std::size_t>(y) * control.columns + x;
    const auto &owner = owners[index];
    return owner.team == team && !owner.contested && supplied[index] != 0;
}

} // namespace marching_orders
