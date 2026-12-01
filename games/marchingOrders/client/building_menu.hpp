#pragma once

#include "../city.hpp"
#include "../unit.hpp"

#include <svanes/MenuUtilities/font_manager.hpp>
#include <svanes/entity.hpp>
#include <svanes/render/render_system.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace svanes {
struct ClientFrameContext;
class Registry;
}

namespace marching_orders {

class BuildingMenu {
public:
    bool Update(const svanes::ClientFrameContext &context,
                std::span<const City> cities, std::uint32_t team,
                svanes::FontHandle font);

private:
    void Open(const svanes::ClientFrameContext &context, const City &city,
              std::size_t city_index, std::size_t building_index,
              std::uint32_t team, svanes::FontHandle font);
    void Close(svanes::Registry &world);

    struct ShapeLayer {
        svanes::Entity entity;
        svanes::Geometry2D geometry;
        svanes::Vector2D position;
    };

    struct LabelLayer {
        svanes::Entity entity;
        svanes::Vector2D position;
    };

    struct Option {
        UnitType type;
        const char *name;
    };

    std::optional<std::size_t> city_index;
    std::size_t building_index = 0;
    std::vector<Option> options;
    std::vector<ShapeLayer> shapes;
    std::vector<LabelLayer> labels;
};

}
