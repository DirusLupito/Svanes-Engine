#include "unit_image.hpp"

#include <svanes/asset_path.hpp>
#include <svanes/registry.hpp>
#include <svanes/render/render_system.hpp>
#include <svanes/render/texture_manager.hpp>

#include <cmath>
#include <numbers>

namespace marching_orders {

// Size of a unit icon on the map, in world units.
constexpr svanes::Rectangle2D kUnitIconGeometry{.width = 17.5F,
                                                .height = 8.75F};

// Rotation from the unit's heading to the icon's long edge, in radians.
constexpr float kUnitIconRotationOffset = std::numbers::pi_v<float> / 2.0F;

svanes::TextureHandle UnitImage::LoadTexture(svanes::TextureManager &assets) {
    return assets.LoadTexture(
        svanes::AssetPath("assets/marchingOrders/sprites/infantry_01.png"));
}

UnitImage::UnitImage(svanes::Registry &world, svanes::TextureHandle texture)
    : entity(world.CreateEntity()) {
    try {
        world.AddComponent<svanes::Sprite>(
            entity,
            svanes::Sprite{.texture = texture, .geometry = kUnitIconGeometry});
        world.AddComponent<svanes::ZOrder>(entity, svanes::ZOrder{2});
        world.AddComponent<svanes::Transform>(entity);
    } catch (...) {
        world.DestroyEntity(entity);
        throw;
    }
}

void UnitImage::SetPose(svanes::Registry &world,
                        const svanes::Transform &pose) {
    auto &display = world.GetComponent<svanes::Transform>(entity);
    display = pose;
    display.rotation += kUnitIconRotationOffset;
}

bool UnitImage::Contains(const svanes::Registry &world,
                         svanes::Vector2D position) const {
    const auto &pose = world.GetComponent<svanes::Transform>(entity);
    const float dx = position.x - pose.x;
    const float dy = position.y - pose.y;
    const float cosine = std::cos(pose.rotation);
    const float sine = std::sin(pose.rotation);

    // Undo the icon's rotation so the click can be tested against
    // the width and height of the original rectangle.
    const float local_x = dx * cosine + dy * sine;
    const float local_y = -dx * sine + dy * cosine;
    return std::abs(local_x) <= kUnitIconGeometry.width * 0.5F &&
           std::abs(local_y) <= kUnitIconGeometry.height * 0.5F;
}

svanes::Entity UnitImage::GetEntity() const { return entity; }

} // namespace marching_orders
