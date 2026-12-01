#pragma once

#include <svanes/entity.hpp>
#include <svanes/timeline_system.hpp>
#include <svanes/vector2d.hpp>

#include <optional>
#include <vector>

namespace svanes {
struct ClientFrameContext;
class Registry;
} // namespace svanes

namespace marching_orders {

/**
 * Creates and advances the client-side visuals for nuclear impacts.
 */
class NuclearFlashes {
public:
    /**
     * Creates a radial flash at an impact position.
     *
     * @param world The registry that owns the visual entities.
     * @param position The impact point in world coordinates.
     */
    void Add(svanes::Registry &world, svanes::Vector2D position);

    /**
     * Advances active flashes and updates their screen-space whiteout.
     *
     * @param context Current frame timing, camera, output size, and world.
     */
    void Update(const svanes::ClientFrameContext &context);

private:
    /**
     * Associates a flash entity with its age.
     *
     * FIELDS:
     * - entity is the registry entity carrying the radial-gradient visual.
     * - elapsed is the flash age in real-time tics.
     */
    struct Flash {
        svanes::Entity entity;
        svanes::TicCount elapsed = 0;
    };

    // Active flashes currently exploding in the world.
    std::vector<Flash> flashes;

    // Full screen overlay used during the initial impact whiteout.
    std::optional<svanes::Entity> whiteout;
};

} // namespace marching_orders
