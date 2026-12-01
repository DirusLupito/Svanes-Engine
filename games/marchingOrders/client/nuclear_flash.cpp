#include "nuclear_flash.hpp"
#include "../units/nuclear_missile.hpp"

#include <svanes/camera2d.hpp>
#include <svanes/network/clientserver/IClient.hpp>
#include <svanes/registry.hpp>
#include <svanes/render/render_system.hpp>

#include <algorithm>

namespace marching_orders {

// Time, in real tics, for a completed blast flash to fade away.
constexpr svanes::TicCount kNuclearFlashFade = 5 * svanes::TicsPerSecond;

// Client-side lifetime for one second of expansion followed by the fade.
constexpr svanes::TicCount kNuclearFlashLifetime =
    kNuclearBlastExpansion + kNuclearFlashFade;

// Time for the screen whiteout to rise from zero opacity, in real tics.
constexpr svanes::TicCount kWhiteoutRise = 16 * svanes::TicsPerSecond / 1000;

// Time after impact when the screen whiteout reaches full opacity, in real
// tics.
constexpr svanes::TicCount kWhiteoutPeak = 32 * svanes::TicsPerSecond / 1000;

// Duration of the screen whiteout, in real tics.
constexpr svanes::TicCount kWhiteoutDuration = svanes::TicsPerSecond / 2;

// Draw order for blast effects above the game scene.
constexpr std::int32_t kNuclearFlashZOrder = 100;

void NuclearFlashes::Add(svanes::Registry &world, svanes::Vector2D position) {
    const auto flash = world.CreateEntity();
    world.AddComponent<svanes::Transform>(
        flash, svanes::Transform{position.x, position.y});
    world.AddComponent<svanes::ZOrder>(flash,
                                       svanes::ZOrder{kNuclearFlashZOrder});
    world.AddComponent<svanes::RadialGradient2D>(
        flash,
        svanes::RadialGradient2D{.geometry = {.radius = 0.01F},
                                 .center_color = {255, 255, 255, 255},
                                 .edge_color = {0, 0, 0, 0},
                                 .blend_mode = svanes::BlendMode::Additive});
    flashes.push_back({.entity = flash});
}

void NuclearFlashes::Update(const svanes::ClientFrameContext &context) {
    auto &world = context.world;
    float whiteout_opacity = 0.0F;
    std::erase_if(flashes, [&](Flash &flash) {
        const auto elapsed = flash.elapsed;
        if (elapsed >= kNuclearFlashLifetime) {
            world.DestroyEntity(flash.entity);
            return true;
        }

        const float expansion =
            static_cast<float>(std::min(elapsed, kNuclearBlastExpansion)) /
            kNuclearBlastExpansion;
        // Hold the center at full brightness through expansion, then fade it.
        const float fade =
            elapsed <= kNuclearBlastExpansion
                ? 1.0F
                : 1.0F - static_cast<float>(elapsed - kNuclearBlastExpansion) /
                             kNuclearFlashFade;
        auto &gradient =
            world.GetComponent<svanes::RadialGradient2D>(flash.entity);
        gradient.geometry.radius =
            std::max(0.01F, kNuclearBlastRadius * expansion);
        gradient.center_color.alpha = static_cast<std::uint8_t>(255.0F * fade);

        if (elapsed < kWhiteoutDuration) {
            const float rise = static_cast<float>(elapsed) / kWhiteoutRise;
            const float fall = static_cast<float>(kWhiteoutDuration - elapsed) /
                               (kWhiteoutDuration - kWhiteoutPeak);
            // Overlapping impacts contribute the strongest whiteout only.
            whiteout_opacity =
                std::max(whiteout_opacity, std::min({rise, fall, 1.0F}));
        }
        flash.elapsed += context.real_delta_tics;
        return false;
    });

    if (whiteout_opacity <= 0.0F || context.output_width <= 0 ||
        context.output_height <= 0) {
        if (whiteout) {
            world.DestroyEntity(*whiteout);
            whiteout.reset();
        }
        return;
    }

    if (!whiteout) {
        whiteout = world.CreateEntity();
        world.AddComponent<svanes::Transform>(*whiteout);
        world.AddComponent<svanes::ZOrder>(
            *whiteout, svanes::ZOrder{kNuclearFlashZOrder + 1});
        world.AddComponent<svanes::SolidShape>(*whiteout);
    }
    auto &overlay = world.GetComponent<svanes::SolidShape>(*whiteout);
    overlay.color = {255, 255, 255,
                     static_cast<std::uint8_t>(255.0F * whiteout_opacity)};
    overlay.geometry = context.camera.ScreenToWorld(context.camera.Viewport());
}

} // namespace marching_orders
