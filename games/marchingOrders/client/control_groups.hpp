#pragma once

#include <svanes/entity.hpp>

#include <array>
#include <cstdint>
#include <map>
#include <vector>

namespace svanes {
struct ClientFrameContext;
class InputManager;
} // namespace svanes

namespace marching_orders {

class UnitImage;
class UnitSelection;
struct UnitState;

/**
 * Represents a collection of unit selections that can be saved and recalled.
 */
class ControlGroups {
public:
    /**
     * Configures input history for recognizing consecutive group recalls.
     *
     * @param input The client's input manager.
     */
    void Initialize(svanes::InputManager &input);

    /**
     * Handles input for saving and recalling control groups, and panning the
     * camera to the control group.
     *
     * @param context The input, registry, and camera for the current frame.
     * @param units The current scenario roster.
     * @param images The symbols used to display the selection.
     * @param team The local player's team.
     * @param selection The current unit selection.
     */
    void Update(const svanes::ClientFrameContext &context,
                const std::map<svanes::Entity, UnitState> &units,
                std::map<svanes::Entity, UnitImage> &images, std::uint32_t team,
                UnitSelection &selection);

private:
    // Saved unit IDs in selection order, indexed by the group number.
    std::array<std::vector<svanes::Entity>, 10> groups;
};

} // namespace marching_orders
