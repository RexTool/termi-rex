#pragma once

#include <random>
#include <string>
#include <string_view>
#include <vector>

#include <ftxui/dom/elements.hpp>

#include "core/command_parser.hpp"
#include "core/config.hpp"

namespace termi_rex::component {

enum class MascotMood {
    Roaming,
    Idle,
    Thinking,
    Speaking,
    Happy,
    Sleeping,
    Hidden,
};

enum class MascotGesture {
    None,
    Blink,
    Wave,
    Roar,
    Sniff,
    LookAround,
    TailWag,
};

struct MascotSprite {
    std::string crownLine;
    std::string headLine;
    std::string torsoLine;
    std::string bellyLine;
    std::string legsLine;
    std::string shadowLine;
    int width = 13;
    bool lifted = false;
};

class MascotController {
public:
    explicit MascotController(core::MascotConfig config = {});

    void configure(core::MascotConfig config);
    void tick(int terminalWidth);

    void setThinking(bool thinking);
    void setSpeaking(bool speaking);
    void hop(double impulse = 0.95);
    void pet();
    void roar();
    void wave();
    void showQuoteOfTheDay();
    void pause();
    void resume();
    void hide();
    void show();
    void say(std::string message, int ttlTicks = 32);
    void reactToCommand(core::CommandAction action, std::string_view detail = "");

    [[nodiscard]] bool isVisible() const { return mood_ != MascotMood::Hidden && config_.enabled; }
    [[nodiscard]] bool isPaused() const { return paused_; }
    [[nodiscard]] MascotMood mood() const { return mood_; }
    [[nodiscard]] MascotGesture gesture() const { return gesture_; }
    [[nodiscard]] int position() const { return static_cast<int>(x_ + 0.5); }
    [[nodiscard]] double verticalOffset() const { return y_; }
    [[nodiscard]] int direction() const { return direction_; }
    [[nodiscard]] const std::string& speech() const { return speech_; }
    [[nodiscard]] const std::string& name() const { return config_.name; }
    [[nodiscard]] std::string quoteOfTheDay(std::size_t indexOffset = 0) const;

    [[nodiscard]] MascotSprite currentSprite() const;
    [[nodiscard]] ftxui::Element render(int terminalWidth) const;

private:
    void pickNextWanderTarget(int maxPos);
    void triggerRandomGesture();

    core::MascotConfig config_;
    MascotMood mood_ = MascotMood::Roaming;
    MascotGesture gesture_ = MascotGesture::None;

    // Continuous physics state for lively, non-linear motion.
    double x_ = 4.0;
    double vx_ = 0.45;
    double targetX_ = 28.0;
    double cruiseSpeed_ = 0.62;
    double y_ = 0.0;
    double vy_ = 0.0;
    double stepPhase_ = 0.0;
    int pendingHops_ = 0;

    int direction_ = 1;  // +1 right, -1 left
    int animFrame_ = 0;
    int pauseTicksRemaining_ = 0;
    int gestureTicksRemaining_ = 0;
    int nextGestureIn_ = 18;
    int blinkTicksRemaining_ = 0;
    int nextBlinkIn_ = 22;
    int nextQuoteIn_ = 140;
    std::size_t quoteIndex_ = 0;
    std::size_t phraseIndex_ = 0;
    std::string speech_;
    int speechTicksRemaining_ = 0;
    bool paused_ = false;
    std::mt19937 rng_;
};

}  // namespace termi_rex::component
