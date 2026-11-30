#include "city_image.hpp"
#include "../scenario.hpp"
#include "../terrain.hpp"

#include <svanes/camera2d.hpp>
#include <svanes/registry.hpp>
#include <svanes/render/render_system.hpp>
#include <svanes/render/texture_manager.hpp>
#include <svanes/utility/hash.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <random>
#include <vector>

namespace marching_orders {

namespace {

// Side length of the world-space area sampled by the settlement texture.
constexpr float kFootprintSize = 24.0F;

// Texels per side, with one texel centered on the city.
constexpr std::int32_t kFootprintTexels = 73;

// Number of land texels a settlement tries to claim.
constexpr std::int32_t kTargetTexels = 3200;

// Maximum number of texels claimed before restarting a walk.
constexpr std::int32_t kWalkSteps = 12;

// Offsets to the four side-adjacent texels in a row-major texture.
constexpr std::array kNeighborOffsets{-kFootprintTexels, -1, 1,
                                      kFootprintTexels};

// Darkest shade in the settlement palette.
constexpr svanes::Color kDeepUrbanColor{34, 29, 26};

// Lightest shade used for the roofs and ground in the settlement.
constexpr svanes::Color kLightUrbanColor{79, 63, 49};

// Fill color of an overview marker for an unclaimed city.
constexpr svanes::Color kUnclaimedCityColor{229, 217, 192};

// Outline color of the overview marker.
constexpr svanes::Color kMarkerOutlineColor{28, 23, 20};

// Draw order of the footprint between territory outlines and fog.
constexpr svanes::ZOrder kFootprintZOrder{2};

// Draw order of the overview outline above fog. The fill draws one layer up.
constexpr std::int32_t kMarkerOutlineZOrder = 8;

// Side length of the rotated square outlining the overview marker, in pixels.
constexpr float kMarkerOutlinePixels = 10.0F;

// Side length of the rotated square filling the overview marker, in pixels.
constexpr float kMarkerFillPixels = 6.5F;

// Projected footprint width in pixels at which the marker starts fading.
constexpr float kMarkerFadeStart = 24.0F;

// Projected footprint width in pixels at which the marker finishes fading.
constexpr float kMarkerFadeEnd = 42.0F;

// Fractional opacity that keeps the owner readable at close zoom.
constexpr float kMarkerCloseOpacity = 0.65F;

/**
 * Blends the RGB channels of two opaque colors.
 *
 * @param low The color at the start of the interval.
 * @param high The color at the end of the interval.
 * @param fraction The interpolation amount from 0 to 1.
 *
 * @return The blended color at full opacity.
 */
svanes::Color MixColors(svanes::Color low, svanes::Color high, float fraction) {
    const auto channel = [fraction](float a, float b) {
        return static_cast<std::uint8_t>(std::lerp(a, b, fraction));
    };
    return {channel(low.red, high.red), channel(low.green, high.green),
            channel(low.blue, high.blue)};
}

/**
 * Grows a settlement texture with short walks through connected land.
 *
 * @param terrain The map that determines which texels the walk can enter.
 * @param position The city center in world coordinates.
 *
 * @return An RGBA image with transparent texels outside the claimed area.
 */
svanes::ImageData MakeFootprint(const Terrain &terrain,
                                svanes::Vector2D position) {

    // The approach: Starting from the city center, take a short random walk
    // through land texels. When the walk gets stuck, or after a set number of
    // steps, jump to a random claimed texel on the frontier (as in, it has at
    // least one unclaimed land neighbor) and continue the walk. Repeat until
    // the target number of texels is claimed or there are no more frontier
    // texels to jump to. This will make a city.

    // Seed the random walk from the city position so its footprint is
    // repeatable.
    const std::array seed_bits{std::bit_cast<std::uint32_t>(position.x),
                               std::bit_cast<std::uint32_t>(position.y)};
    std::mt19937 random{static_cast<std::uint32_t>(svanes::Hash(seed_bits))};
    const auto choose = [&random](std::size_t count) {
        return std::uniform_int_distribution<std::size_t>{0, count - 1}(random);
    };

    std::array<bool, kFootprintTexels * kFootprintTexels> available{};
    const auto middle = kFootprintTexels / 2;
    const float texel_size = kFootprintSize / kFootprintTexels;

    // Mark only land texels as available for the walk. Water and positions
    // outside the map are excluded. Leave the outer ring clear so that every
    // neighbor of a claimed texel is within the texture.
    for (std::int32_t y = 1; y < kFootprintTexels - 1; ++y) {
        for (std::int32_t x = 1; x < kFootprintTexels - 1; ++x) {
            const svanes::Vector2D offset{(x - middle) * texel_size,
                                          (y - middle) * texel_size};
            const auto cell = terrain.CellAt(position + offset);
            available[y * kFootprintTexels + x] =
                cell && !terrain.IsWaterAt(cell->first, cell->second);
        }
    }

    svanes::ImageData image{.width = kFootprintTexels,
                            .height = kFootprintTexels};
    image.rgba_pixels.resize(available.size() * 4);
    const auto center = middle * kFootprintTexels + middle;
    if (!available[center]) {
        return image;
    }

    // Track claimed texels as places to restart the walk. Remove them as we
    // discover that all their neighbors are blocked or already claimed.
    std::vector<std::int32_t> frontier;
    frontier.reserve(kTargetTexels);
    std::int32_t claimed = 0;
    const auto claim = [&](std::int32_t texel) {
        // Color each texel when the walk claims it. Start dark and get
        // lighter as the remaining size budget runs down.
        const float progress =
            static_cast<float>(claimed) / (kTargetTexels - 1);
        const auto color =
            MixColors(kDeepUrbanColor, kLightUrbanColor, progress);
        const auto pixel = texel * 4;
        image.rgba_pixels[pixel] = color.red;
        image.rgba_pixels[pixel + 1] = color.green;
        image.rgba_pixels[pixel + 2] = color.blue;
        image.rgba_pixels[pixel + 3] = color.alpha;
        // Add the texel to the frontier and take it out of the step candidates.
        available[texel] = false;
        frontier.push_back(texel);
        ++claimed;
    };

    // Start at the city center and grow until the size budget is used up or
    // the frontier runs out of restart points.
    claim(center);
    while (claimed < kTargetTexels && !frontier.empty()) {
        // Jump to a random part of the frontier for a walk of up to kWalkSteps.
        const auto restart = choose(frontier.size());
        auto current = frontier[restart];
        std::int32_t steps = 0;
        for (; steps < kWalkSteps && claimed < kTargetTexels; ++steps) {
            // Only unclaimed land neighbors can be candidates for this step.
            std::array<std::int32_t, kNeighborOffsets.size()> candidates;
            std::size_t count = 0;
            for (const auto offset : kNeighborOffsets) {
                const auto neighbor = current + offset;
                if (available[neighbor]) {
                    candidates[count++] = neighbor;
                }
            }
            if (count == 0) {
                // A dead end cuts the current walk short.
                break;
            }
            current = candidates[choose(count)];
            claim(current);
        }

        // Retire a restart point whose walk was blocked on the first step.
        if (steps == 0) {
            frontier[restart] = frontier.back();
            frontier.pop_back();
        }
    }
    return image;
}

/**
 * Adds one diamond-shaped layer of the overview marker.
 *
 * @param world The registry that holds the layer.
 * @param position The city center in world coordinates.
 * @param color The layer's color.
 * @param z_order The layer's draw order.
 *
 * @return The entity whose size is adjusted to the camera each frame.
 */
svanes::Entity CreateMarkerLayer(svanes::Registry &world,
                                 svanes::Vector2D position, svanes::Color color,
                                 std::int32_t z_order) {
    const auto entity = world.CreateEntity();
    world.AddComponent<svanes::Transform>(
        entity,
        svanes::Transform{.x = position.x,
                          .y = position.y,
                          .rotation = std::numbers::pi_v<float> / 4.0F});
    world.AddComponent<svanes::SolidShape>(
        entity, svanes::SolidShape{.color = color,
                                   .geometry = svanes::Rectangle2D{
                                       .width = 1.0F, .height = 1.0F}});
    world.AddComponent<svanes::ZOrder>(entity, svanes::ZOrder{z_order});
    return entity;
}

} // namespace

CityImage::CityImage(svanes::Registry &world, svanes::TextureManager &textures,
                     const Terrain &terrain, svanes::Vector2D position) {
    const auto texture =
        textures.CreateTexture(MakeFootprint(terrain, position));
    const auto footprint = world.CreateEntity();
    world.AddComponent<svanes::Transform>(
        footprint, svanes::Transform{.x = position.x, .y = position.y});
    world.AddComponent<svanes::Sprite>(
        footprint, svanes::Sprite{.texture = texture,
                                  .geometry = {.width = kFootprintSize,
                                               .height = kFootprintSize}});
    world.AddComponent<svanes::ZOrder>(footprint, kFootprintZOrder);

    marker_outline = CreateMarkerLayer(world, position, kMarkerOutlineColor,
                                       kMarkerOutlineZOrder);
    marker_fill = CreateMarkerLayer(world, position, kUnclaimedCityColor,
                                    kMarkerOutlineZOrder + 1);
}

void CityImage::SetOwner(svanes::Registry &world,
                         std::optional<std::uint32_t> owner) const {
    auto &color = world.GetComponent<svanes::SolidShape>(marker_fill).color;
    const auto alpha = color.alpha;
    color = owner ? MixColors(TeamColor(*owner), kUnclaimedCityColor, 0.28F)
                  : kUnclaimedCityColor;
    color.alpha = alpha;
}

void CityImage::UpdateZoom(svanes::Registry &world,
                           const svanes::Camera2D &camera) const {
    const float pixels_per_unit = camera.zoom * camera.Scale();
    const float projected_size = kFootprintSize * pixels_per_unit;
    const float detail = std::clamp((projected_size - kMarkerFadeStart) /
                                        (kMarkerFadeEnd - kMarkerFadeStart),
                                    0.0F, 1.0F);
    const float opacity = std::lerp(1.0F, kMarkerCloseOpacity, detail);
    const auto update = [&](svanes::Entity entity, float pixels) {
        const float size = pixels / pixels_per_unit;
        auto &shape = world.GetComponent<svanes::SolidShape>(entity);
        shape.color.alpha = static_cast<std::uint8_t>(255.0F * opacity);
        shape.geometry = svanes::Rectangle2D{.width = size, .height = size};
    };
    update(marker_outline, kMarkerOutlinePixels);
    update(marker_fill, kMarkerFillPixels);
}

} // namespace marching_orders
