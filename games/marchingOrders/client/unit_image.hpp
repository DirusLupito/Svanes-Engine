#pragma once

#include <svanes/entity.hpp>
#include <svanes/render/basic_render_types.hpp>
#include <svanes/vector2d.hpp>

namespace svanes {
class Registry;
class TextureManager;
struct Transform;
} // namespace svanes

namespace marching_orders {

/**
 * Represents a unit on the client's map.
 */
class UnitImage {
public:
    /**
     * Loads the texture used by a unit image.
     *
     * @param assets The client's texture manager.
     * @return The texture to use when creating unit images.
     * @throws std::runtime_error if the texture cannot be loaded.
     */
    static svanes::TextureHandle LoadTexture(svanes::TextureManager &assets);

    /**
     * Creates the unit's sprite in the client's world.
     *
     * @param world The registry that holds the sprite.
     * @param texture The texture used to draw the unit.
     */
    UnitImage(svanes::Registry &world, svanes::TextureHandle texture);

    /**
     * Positions the image according to the unit's pose.
     *
     * @param world The registry containing the sprite.
     * @param pose The unit's position and heading in world coordinates.
     */
    void SetPose(svanes::Registry &world, const svanes::Transform &pose);

    /**
     * Tests whether a point falls on the displayed unit.
     *
     * @param world The registry containing the sprite.
     * @param position The point in world coordinates.
     * @return True if the point lies inside or on the edge of the icon.
     */
    bool Contains(const svanes::Registry &world,
                  svanes::Vector2D position) const;

    /**
     * Identifies the sprite in the client's world.
     *
     * @return The local entity representing the unit image.
     */
    svanes::Entity GetEntity() const;

private:
    // The local entity that draws this unit.
    svanes::Entity entity;
};

} // namespace marching_orders
