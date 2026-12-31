#pragma once

#include <string>
#include <string_view>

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

struct MascotSprite {
    std::string headLine;
    std::string bodyLine;
    std::string legsLine;
    std::string shadowLine;
    int width = 10;
    bool lifted = false;
};

class MascotController {
public:
    explicit MascotController(core::MascotConfig config = {});

    void configure(core::MascotConfig config);
    void tick(int terminalWidth);

    void setThinking(bool thinking);
    void setSpeaking(bool speaking);
    void hop(double impulse = 0.85);
    void pet();
    void pause();
    void resume();
    void hide();
    void show();
    void say(std::string message, int ttlTicks = 28);
    void reactToCommand(core::CommandAction action, std::string_view detail = "");

    [[nodiscard]] bool isVisible() const { return mood_ != MascotMood::Hidden && config_.enabled; }
    [[nodiscard]] bool isPaused() const { return paused_; }
    [[nodiscard]] MascotMood mood() const { return mood_; }
    [[nodiscard]] int position() const { return static_cast<int>(x_ + 0.5); }
    [[nodiscard]] double verticalOffset() const { return y_; }
    [[nodiscard]] int direction() const { return direction_; }
    [[nodiscard]] const std::string& speech() const { return speech_; }
    [[nodiscard]] const std::string& name() const { return config_.name; }

    [[nodiscard]] MascotSprite currentSprite() const;
    [[nodiscard]] ftxui::Element render(int terminalWidth) const;

private:
    core::MascotConfig config_;
    MascotMood mood_ = MascotMood::Roaming;

    // Continuous 2D physics state for natural motion.
    double x_ = 4.0;
    double vx_ = 0.45;
    double targetVx_ = 0.55;
    double y_ = 0.0;
    double vy_ = 0.0;
    double stepPhase_ = 0.0;
    double bobPhase_ = 0.0;

    int direction_ = 1;  // +1 right, -1 left
    int animFrame_ = 0;
    int idleCountdown_ = 36;
    int pauseTicksRemaining_ = 0;
    int blinkTicksRemaining_ = 0;
    int nextBlinkIn_ = 24;
    std::size_t phraseIndex_ = 0;
    std::string speech_;
    int speechTicksRemaining_ = 0;
    bool paused_ = false;
};

}  // namespace termi_rex::component
