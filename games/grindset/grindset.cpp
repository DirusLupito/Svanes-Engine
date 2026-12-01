#include "grindset.hpp"

#include <svanes/MenuUtilities/font_manager.hpp>
#include <svanes/asset_path.hpp>
#include <svanes/camera2d.hpp>
#include <svanes/events/event_handler_wrapper.hpp>
#include <svanes/input/input_manager.hpp>

#include <memory>
#include <stdexcept>
#include <string>

namespace grindset {

namespace {

constexpr float kFontPoints = 28.0F;
constexpr float kStatusFontPoints = 20.0F;
constexpr float kReelFontPoints = 36.0F;
constexpr float kEmojiFontPoints = 64.0F;

svanes::FontHandle LoadFont(svanes::FontManager &fonts, const std::string &path,
                            float points) {
    const svanes::FontHandle font = fonts.LoadFont(path, points);
    if (font.id == 0) {
        throw std::runtime_error("Grindset could not load its font from " +
                                 path + ".");
    }
    return font;
}

} // namespace

void Grindset::Initialize(svanes::GameContext &context) {
    const std::string font_path =
        svanes::AssetPath(GRINDSET_ASSETS_DIR) + "/fonts/consola.ttf";
    font = LoadFont(context.fonts, font_path, kFontPoints);
    status_font = LoadFont(context.fonts, font_path, kStatusFontPoints);
    const svanes::FontHandle reel_font =
        LoadFont(context.fonts, font_path, kReelFontPoints);
    const svanes::FontHandle emoji_font = LoadFont(
        context.fonts,
        svanes::AssetPath(GRINDSET_ASSETS_DIR) + "/fonts/Twemoji.Mozilla.ttf",
        kEmojiFontPoints);

    road.Initialize(context.world);
    interior.Initialize(context.world);
    phone.Initialize(context.world, font, status_font);
    casino.Initialize(context.world, context.events, status_font, font, phone);
    reels.Initialize(context.world,
                     {.small = status_font,
                      .medium = font,
                      .large = reel_font,
                      .emoji = emoji_font},
                     svanes::AssetPath(GRINDSET_ASSETS_DIR) + "/text", phone);

    context.events.Subscribe(
        std::make_unique<
            svanes::EventHandlerWrapper<blackjack::BetPlacedEvent>>(
            [this](const blackjack::BetPlacedEvent &event) {
                if (event.bet_cents > balance_cents) {
                    throw std::logic_error(
                        "A bet of " + FormatDollars(event.bet_cents) +
                        " was placed with only " +
                        FormatDollars(balance_cents) + " left.");
                }
                balance_cents -= event.bet_cents;
            }));
    context.events.Subscribe(
        std::make_unique<
            svanes::EventHandlerWrapper<blackjack::RoundFinishedEvent>>(
            [this](const blackjack::RoundFinishedEvent &event) {
                balance_cents += event.payout_cents;
            }));
}

void Grindset::Update(const svanes::FrameContext &frame) {
    if (frame.input.WasPressed(svanes::Key::Escape)) {
        quit = true;
    }

    frame.camera.x = static_cast<float>(frame.output_width) * 0.5F;
    frame.camera.y = static_cast<float>(frame.output_height) * 0.5F;

    const float seconds = static_cast<float>(frame.real_delta_tics) /
                          static_cast<float>(svanes::TicsPerSecond);
    if (frame.input.WasPressed(svanes::Key::Space) ||
        frame.input.WasPressed(svanes::Key::Tab)) {
        phone.Toggle();
    }
    if (frame.input.WasPressed(svanes::Key::A)) {
        road.SteerLeft();
    }
    if (frame.input.WasPressed(svanes::Key::D)) {
        road.SteerRight();
    }

    road.Update(frame.world, seconds);
    interior.Update(frame.world, road.CurrentBob(), road.Steering());
    phone.Update(frame.world, frame.input, seconds, balance_cents,
                 reels.IsOverButton(frame.input.MousePosition(), phone));
    casino.Update(frame.world, frame.input, phone, seconds, balance_cents);
    balance_cents += reels.Update(frame.world, frame.input, phone, seconds);
}

bool Grindset::ShouldQuit() const { return quit; }

svanes::TicCount Grindset::GetFrameIntervalTics() const {
    return svanes::TicsPerSecond / 60;
}

} // namespace grindset
