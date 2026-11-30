#pragma once

#include <svanes/entity.hpp>
#include <svanes/vector2d.hpp>

#include <cstdint>
#include <optional>

namespace svanes {
class Camera2D;
class Registry;
class TextureManager;
} // namespace svanes

namespace marching_orders {

class Terrain;

/**
 * Displays a city's footprint and overview marker on the map.
 */
class CityImage {
public:
    /**
     * Creates the city's footprint and unclaimed overview marker.
     *
     * @param world The registry that holds the city's render entities.
     * @param textures The manager that owns the city's footprint texture.
     * @param terrain The map used to confine the footprint to land.
     * @param position The city's position in world coordinates.
     */
    CityImage(svanes::Registry &world, svanes::TextureManager &textures,
              const Terrain &terrain, svanes::Vector2D position);

    /**
     * Updates the marker's appearance to reflect the city's owner.
     *
     * @param world The registry containing the marker.
     * @param owner The owning team's ID, or empty while the city is unclaimed.
     */
    void SetOwner(svanes::Registry &world,
                  std::optional<std::uint32_t> owner) const;

    /**
     * Keeps the overview marker sized in screen pixels and fades it as the
     * footprint grows on screen.
     *
     * @param world The registry containing the marker.
     * @param camera The camera used to render this frame.
     */
    void UpdateZoom(svanes::Registry &world,
                    const svanes::Camera2D &camera) const;

private:
    // The render entity that outlines the overview marker.
    svanes::Entity marker_outline;

    // The render entity whose color shows ownership on the overview marker.
    svanes::Entity marker_fill;
};

} // namespace marching_orders
