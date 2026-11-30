#include "city_image.hpp"
#include "../scenario.hpp"

#include <svanes/registry.hpp>
#include <svanes/render/render_system.hpp>

namespace marching_orders {

// Side length of the city marker's square fill in world units.
constexpr float kCitySize = 8.0F;

// Width of the frame around a city marker in world units.
constexpr float kCityFrameWidth = 1.5F;

// Fill color of a city marker before a team claims it.
constexpr svanes::Color kUnclaimedCityColor{160, 160, 160};

// Border color shared by all city markers.
constexpr svanes::Color kCityFrameColor{20, 20, 20};

// Draw order of city markers, between the territory outlines and fog.
constexpr svanes::ZOrder kCityZOrder{2};

/**
 * Builds the frame drawn around a city marker's fill.
 *
 * @param center The city's position in world coordinates.
 *
 * @return Four bars that surround the fill without overlapping it.
 */
static svanes::CompositeShape2D CreateCityFrame(svanes::Vector2D center) {
    const float reach = 0.5F * (kCitySize + kCityFrameWidth);
    const float span = kCitySize + 2.0F * kCityFrameWidth;
    svanes::CompositeShape2D frame;
    for (const float side : {-reach, reach}) {
        frame.parts.push_back(
            {.shape = svanes::Rectangle2D{.x = center.x + side,
                                          .y = center.y,
                                          .width = kCityFrameWidth,
                                          .height = span}});
        frame.parts.push_back(
            {.shape = svanes::Rectangle2D{.x = center.x,
                                          .y = center.y + side,
                                          .width = span,
                                          .height = kCityFrameWidth}});
    }
    return frame;
}

CityImage::CityImage(svanes::Registry &world, svanes::Vector2D position) {
    const auto frame = world.CreateEntity();
    world.AddComponent<svanes::Transform>(frame);
    world.AddComponent<svanes::SolidShape>(
        frame, svanes::SolidShape{.color = kCityFrameColor,
                                  .geometry = CreateCityFrame(position)});
    world.AddComponent<svanes::ZOrder>(frame, kCityZOrder);

    fill = world.CreateEntity();
    world.AddComponent<svanes::Transform>(fill);
    world.AddComponent<svanes::SolidShape>(
        fill, svanes::SolidShape{.color = kUnclaimedCityColor,
                                 .geometry =
                                     svanes::Rectangle2D{.x = position.x,
                                                         .y = position.y,
                                                         .width = kCitySize,
                                                         .height = kCitySize}});
    world.AddComponent<svanes::ZOrder>(fill, kCityZOrder);
}

void CityImage::SetOwner(svanes::Registry &world,
                         std::optional<std::uint32_t> owner) const {
    world.GetComponent<svanes::SolidShape>(fill).color =
        owner ? TeamColor(*owner) : kUnclaimedCityColor;
}

} // namespace marching_orders
