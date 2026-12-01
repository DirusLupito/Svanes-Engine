#include "control_groups.hpp"
#include "../scenario.hpp"
#include "unit_image.hpp"
#include "unit_selection.hpp"

#include <svanes/camera2d.hpp>
#include <svanes/input/chord.hpp>
#include <svanes/input/input_manager.hpp>
#include <svanes/network/clientserver/IClient.hpp>

#include <cstddef>

namespace marching_orders {

namespace {

// Maximum time between the two presses of a group key.
constexpr svanes::TicCount kDoubleTapWindow = 3 * svanes::TicsPerSecond / 10;

// Number-row keys indexed by control group number.
constexpr std::array kGroupKeys{svanes::Key::Digit0, svanes::Key::Digit1,
                                svanes::Key::Digit2, svanes::Key::Digit3,
                                svanes::Key::Digit4, svanes::Key::Digit5,
                                svanes::Key::Digit6, svanes::Key::Digit7,
                                svanes::Key::Digit8, svanes::Key::Digit9};

// Left Ctrl binding for saving control group 0.
const auto kGroup0SaveLeft =
    svanes::Chord::AllDown(svanes::Key::LeftControl, svanes::Key::Digit0);

// Left Ctrl binding for saving control group 1.
const auto kGroup1SaveLeft =
    svanes::Chord::AllDown(svanes::Key::LeftControl, svanes::Key::Digit1);

// Left Ctrl binding for saving control group 2.
const auto kGroup2SaveLeft =
    svanes::Chord::AllDown(svanes::Key::LeftControl, svanes::Key::Digit2);

// Left Ctrl binding for saving control group 3.
const auto kGroup3SaveLeft =
    svanes::Chord::AllDown(svanes::Key::LeftControl, svanes::Key::Digit3);

// Left Ctrl binding for saving control group 4.
const auto kGroup4SaveLeft =
    svanes::Chord::AllDown(svanes::Key::LeftControl, svanes::Key::Digit4);

// Left Ctrl binding for saving control group 5.
const auto kGroup5SaveLeft =
    svanes::Chord::AllDown(svanes::Key::LeftControl, svanes::Key::Digit5);

// Left Ctrl binding for saving control group 6.
const auto kGroup6SaveLeft =
    svanes::Chord::AllDown(svanes::Key::LeftControl, svanes::Key::Digit6);

// Left Ctrl binding for saving control group 7.
const auto kGroup7SaveLeft =
    svanes::Chord::AllDown(svanes::Key::LeftControl, svanes::Key::Digit7);

// Left Ctrl binding for saving control group 8.
const auto kGroup8SaveLeft =
    svanes::Chord::AllDown(svanes::Key::LeftControl, svanes::Key::Digit8);

// Left Ctrl binding for saving control group 9.
const auto kGroup9SaveLeft =
    svanes::Chord::AllDown(svanes::Key::LeftControl, svanes::Key::Digit9);

// Right Ctrl binding for saving control group 0.
const auto kGroup0SaveRight =
    svanes::Chord::AllDown(svanes::Key::RightControl, svanes::Key::Digit0);

// Right Ctrl binding for saving control group 1.
const auto kGroup1SaveRight =
    svanes::Chord::AllDown(svanes::Key::RightControl, svanes::Key::Digit1);

// Right Ctrl binding for saving control group 2.
const auto kGroup2SaveRight =
    svanes::Chord::AllDown(svanes::Key::RightControl, svanes::Key::Digit2);

// Right Ctrl binding for saving control group 3.
const auto kGroup3SaveRight =
    svanes::Chord::AllDown(svanes::Key::RightControl, svanes::Key::Digit3);

// Right Ctrl binding for saving control group 4.
const auto kGroup4SaveRight =
    svanes::Chord::AllDown(svanes::Key::RightControl, svanes::Key::Digit4);

// Right Ctrl binding for saving control group 5.
const auto kGroup5SaveRight =
    svanes::Chord::AllDown(svanes::Key::RightControl, svanes::Key::Digit5);

// Right Ctrl binding for saving control group 6.
const auto kGroup6SaveRight =
    svanes::Chord::AllDown(svanes::Key::RightControl, svanes::Key::Digit6);

// Right Ctrl binding for saving control group 7.
const auto kGroup7SaveRight =
    svanes::Chord::AllDown(svanes::Key::RightControl, svanes::Key::Digit7);

// Right Ctrl binding for saving control group 8.
const auto kGroup8SaveRight =
    svanes::Chord::AllDown(svanes::Key::RightControl, svanes::Key::Digit8);

// Right Ctrl binding for saving control group 9.
const auto kGroup9SaveRight =
    svanes::Chord::AllDown(svanes::Key::RightControl, svanes::Key::Digit9);

// Left Ctrl save chords indexed by control group number.
constexpr std::array kGroupSavesLeft{
    &kGroup0SaveLeft, &kGroup1SaveLeft, &kGroup2SaveLeft, &kGroup3SaveLeft,
    &kGroup4SaveLeft, &kGroup5SaveLeft, &kGroup6SaveLeft, &kGroup7SaveLeft,
    &kGroup8SaveLeft, &kGroup9SaveLeft};

// Right Ctrl save chords indexed by control group number.
constexpr std::array kGroupSavesRight{
    &kGroup0SaveRight, &kGroup1SaveRight, &kGroup2SaveRight, &kGroup3SaveRight,
    &kGroup4SaveRight, &kGroup5SaveRight, &kGroup6SaveRight, &kGroup7SaveRight,
    &kGroup8SaveRight, &kGroup9SaveRight};

// Double-tap binding for control group 0.
const auto kGroup0DoubleTap = svanes::Chord::Then(
    svanes::Chord::Press(svanes::Key::Digit0),
    svanes::Chord::Press(svanes::Key::Digit0), kDoubleTapWindow,
    svanes::Chord::InterveningPresses::Reject);

// Double-tap binding for control group 1.
const auto kGroup1DoubleTap = svanes::Chord::Then(
    svanes::Chord::Press(svanes::Key::Digit1),
    svanes::Chord::Press(svanes::Key::Digit1), kDoubleTapWindow,
    svanes::Chord::InterveningPresses::Reject);

// Double-tap binding for control group 2.
const auto kGroup2DoubleTap = svanes::Chord::Then(
    svanes::Chord::Press(svanes::Key::Digit2),
    svanes::Chord::Press(svanes::Key::Digit2), kDoubleTapWindow,
    svanes::Chord::InterveningPresses::Reject);

// Double-tap binding for control group 3.
const auto kGroup3DoubleTap = svanes::Chord::Then(
    svanes::Chord::Press(svanes::Key::Digit3),
    svanes::Chord::Press(svanes::Key::Digit3), kDoubleTapWindow,
    svanes::Chord::InterveningPresses::Reject);

// Double-tap binding for control group 4.
const auto kGroup4DoubleTap = svanes::Chord::Then(
    svanes::Chord::Press(svanes::Key::Digit4),
    svanes::Chord::Press(svanes::Key::Digit4), kDoubleTapWindow,
    svanes::Chord::InterveningPresses::Reject);

// Double-tap binding for control group 5.
const auto kGroup5DoubleTap = svanes::Chord::Then(
    svanes::Chord::Press(svanes::Key::Digit5),
    svanes::Chord::Press(svanes::Key::Digit5), kDoubleTapWindow,
    svanes::Chord::InterveningPresses::Reject);

// Double-tap binding for control group 6.
const auto kGroup6DoubleTap = svanes::Chord::Then(
    svanes::Chord::Press(svanes::Key::Digit6),
    svanes::Chord::Press(svanes::Key::Digit6), kDoubleTapWindow,
    svanes::Chord::InterveningPresses::Reject);

// Double-tap binding for control group 7.
const auto kGroup7DoubleTap = svanes::Chord::Then(
    svanes::Chord::Press(svanes::Key::Digit7),
    svanes::Chord::Press(svanes::Key::Digit7), kDoubleTapWindow,
    svanes::Chord::InterveningPresses::Reject);

// Double-tap binding for control group 8.
const auto kGroup8DoubleTap = svanes::Chord::Then(
    svanes::Chord::Press(svanes::Key::Digit8),
    svanes::Chord::Press(svanes::Key::Digit8), kDoubleTapWindow,
    svanes::Chord::InterveningPresses::Reject);

// Double-tap binding for control group 9.
const auto kGroup9DoubleTap = svanes::Chord::Then(
    svanes::Chord::Press(svanes::Key::Digit9),
    svanes::Chord::Press(svanes::Key::Digit9), kDoubleTapWindow,
    svanes::Chord::InterveningPresses::Reject);

// Double-tap chords indexed by control group number.
constexpr std::array kGroupDoubleTaps{
    &kGroup0DoubleTap, &kGroup1DoubleTap, &kGroup2DoubleTap, &kGroup3DoubleTap,
    &kGroup4DoubleTap, &kGroup5DoubleTap, &kGroup6DoubleTap, &kGroup7DoubleTap,
    &kGroup8DoubleTap, &kGroup9DoubleTap};

} // namespace

void ControlGroups::Initialize(svanes::InputManager &input) {
    input.SetChordWindow(kDoubleTapWindow);
}

void ControlGroups::Update(const svanes::ClientFrameContext &context,
                           const std::map<svanes::Entity, UnitState> &units,
                           std::map<svanes::Entity, UnitImage> &images,
                           std::uint32_t team, UnitSelection &selection) {
    for (std::size_t number = 0; number < groups.size(); ++number) {
        auto &group = groups[number];
        const bool save =
            context.input.WasTriggered(*kGroupSavesLeft[number]) ||
            context.input.WasTriggered(*kGroupSavesRight[number]);
        if (save) {
            const auto selected = selection.SelectedUnits();
            group.assign(selected.begin(), selected.end());
        } else if (!context.input.WasPressed(kGroupKeys[number])) {
            continue;
        }

        const bool pan = context.input.WasTriggered(*kGroupDoubleTaps[number]);
        if (save && !pan) {
            return;
        }
        std::erase_if(group, [&](svanes::Entity id) {
            const auto unit = units.find(id);
            return unit == units.end() || unit->second.team != team;
        });
        if (group.empty()) {
            return;
        }
        selection.SetSelectedUnits(context.world, images, group);

        if (pan) {
            double x = 0.0;
            double y = 0.0;
            for (const auto id : group) {
                const auto &position = units.at(id).transform;
                x += position.x;
                y += position.y;
            }
            context.camera.x = static_cast<float>(x / group.size());
            context.camera.y = static_cast<float>(y / group.size());
        }
        return;
    }
}

} // namespace marching_orders
