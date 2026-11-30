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
#include <map>
#include <numbers>
#include <random>
#include <utility>
#include <vector>

namespace marching_orders {

namespace {

// World units covered by each texel in the settlement texture.
constexpr float kTexelSize = 24.0F / 73.0F;

// Number of land texels a settlement tries to claim.
constexpr std::int32_t kTargetTexels = 32000;

// Maximum number of texels claimed before restarting a walk.
constexpr std::int32_t kWalkSteps = 12;

// Column and row of a texel relative to the city center.
using Texel = std::pair<std::int32_t, std::int32_t>;

// Offsets for the four directions a walk can take.
constexpr std::array<Texel, 4> kNeighborOffsets{
    {{0, -1}, {-1, 0}, {1, 0}, {0, 1}}};

// Darkest shade in the settlement palette.
constexpr svanes::Color kDeepUrbanColor{34, 29, 26};

// Lightest shade used for the roofs and ground in the settlement.
constexpr svanes::Color kLightUrbanColor{79, 63, 49};

// Fill color of an overview marker for an unclaimed city.
constexpr svanes::Color kUnclaimedCityColor{229, 217, 192};

// Outline color of the overview marker.
constexpr svanes::Color kMarkerOutlineColor{28, 23, 20};

// Draw order of the city footprint between the terrain and territory lines.
constexpr svanes::ZOrder kFootprintZOrder{1};

// Draw order of the overview outline above fog. The fill draws one layer up.
constexpr std::int32_t kMarkerOutlineZOrder = 8;

// Side length of the rotated square outlining the overview marker, in pixels.
constexpr float kMarkerOutlinePixels = 10.0F;

// Side length of the rotated square filling the overview marker, in pixels.
constexpr float kMarkerFillPixels = 6.5F;

// World-space reference length used to measure zoom for the marker fade.
constexpr float kMarkerReferenceSize = 24.0F;

// Projected reference length in pixels at which the marker starts fading.
constexpr float kMarkerFadeStart = 24.0F;

// Projected reference length in pixels at which the marker finishes fading.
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
 * Holds a settlement texture and its placement relative to the city center.
 *
 * FIELDS:
 * - image contains the cropped footprint and its transparent border.
 * - geometry places the cropped texture in world units relative to the city.
 */
struct CityFootprint {
    svanes::ImageData image;
    svanes::Rectangle2D geometry;
};

/**
 * Grows a settlement texture with short walks through connected land.
 *
 * @param terrain The map that determines which texels the walk can enter.
 * @param position The city center in world coordinates.
 *
 * @return An RGBA image cropped to the claimed area and its local bounds.
 */
CityFootprint MakeFootprint(const Terrain &terrain, svanes::Vector2D position) {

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

    const auto is_land = [&](Texel texel) {
        const auto [x, y] = texel;
        const auto cell = terrain.CellAt(
            position + svanes::Vector2D{x * kTexelSize, y * kTexelSize});
        return cell && !terrain.IsWaterAt(cell->first, cell->second);
    };

    const auto budget = static_cast<std::size_t>(std::max(kTargetTexels, 0));
    const Texel center{};
    if (budget == 0 || !is_land(center)) {
        return {.image = {.width = 1, .height = 1, .rgba_pixels = {0, 0, 0, 0}},
                .geometry = {.width = kTexelSize, .height = kTexelSize}};
    }

    // Keep each texel's claim order for shading after the walk.
    std::map<Texel, std::size_t> claimed;

    // Track claimed texels as places to restart the walk. Remove them as we
    // discover that all their neighbors are blocked or already claimed.
    std::vector<Texel> frontier;
    const auto claim = [&](Texel texel) {
        claimed.emplace(texel, claimed.size());
        frontier.push_back(texel);
    };

    // Start at the city center and grow until the size budget is used up or
    // the frontier runs out of restart points.
    claim(center);
    while (claimed.size() < budget && !frontier.empty()) {
        // Jump to a random part of the frontier for a walk of up to kWalkSteps.
        const auto restart = choose(frontier.size());
        auto current = frontier[restart];
        std::int32_t steps = 0;
        for (; steps < kWalkSteps && claimed.size() < budget; ++steps) {
            // Only unclaimed land neighbors can be candidates for this step.
            // Water and positions outside the map are excluded.
            std::array<Texel, kNeighborOffsets.size()> candidates;
            std::size_t count = 0;
            for (const auto &[dx, dy] : kNeighborOffsets) {
                const Texel neighbor{current.first + dx, current.second + dy};
                if (!claimed.contains(neighbor) && is_land(neighbor)) {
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

    // Size the city texture to the texels claimed by the walk, with a
    // one-texel transparent border.
    const auto left = claimed.begin()->first.first - 1;
    const auto right = claimed.rbegin()->first.first + 1;
    const auto [topmost, bottommost] = std::ranges::minmax_element(
        claimed, {}, [](const auto &entry) { return entry.first.second; });
    const auto top = topmost->first.second - 1;
    const auto bottom = bottommost->first.second + 1;
    const auto width = right - left + 1;
    const auto height = bottom - top + 1;
    CityFootprint footprint{
        .image = {.width = width, .height = height},
        .geometry = {.x = (left + right) * 0.5F * kTexelSize,
                     .y = (top + bottom) * 0.5F * kTexelSize,
                     .width = width * kTexelSize,
                     .height = height * kTexelSize}};
    footprint.image.rgba_pixels.resize(static_cast<std::size_t>(width) *
                                       height * 4);

    for (const auto &[texel, order] : claimed) {
        // Start dark and get lighter as the remaining size budget runs down.
        const float progress =
            static_cast<float>(order) / std::max<std::size_t>(budget - 1, 1);
        const auto color =
            MixColors(kDeepUrbanColor, kLightUrbanColor, progress);
        const auto [x, y] = texel;
        const auto pixel =
            (static_cast<std::size_t>(y - top) * width + (x - left)) * 4;
        footprint.image.rgba_pixels[pixel] = color.red;
        footprint.image.rgba_pixels[pixel + 1] = color.green;
        footprint.image.rgba_pixels[pixel + 2] = color.blue;
        footprint.image.rgba_pixels[pixel + 3] = color.alpha;
    }
    return footprint;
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
    const auto footprint_image = MakeFootprint(terrain, position);
    const auto texture = textures.CreateTexture(footprint_image.image);
    const auto footprint = world.CreateEntity();
    world.AddComponent<svanes::Transform>(
        footprint, svanes::Transform{.x = position.x, .y = position.y});
    world.AddComponent<svanes::Sprite>(
        footprint, svanes::Sprite{.texture = texture,
                                  .geometry = footprint_image.geometry});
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
    const float projected_size = kMarkerReferenceSize * pixels_per_unit;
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
