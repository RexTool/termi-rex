#pragma once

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
    Happy,
    Sleeping,
    Hidden,
};

struct MascotSprite {
    std::string topLine;
    std::string bottomLine;
    int width = 6;
};

class MascotController {
public:
    explicit MascotController(core::MascotConfig config = {});

    void configure(core::MascotConfig config);
    void tick(int terminalWidth);

    void setThinking(bool thinking);
    void pet();
    void pause();
    void resume();
    void hide();
    void show();
    void say(std::string message, int ttlTicks = 18);
    void reactToCommand(core::CommandAction action, std::string_view detail = "");

    [[nodiscard]] bool isVisible() const { return mood_ != MascotMood::Hidden && config_.enabled; }
    [[nodiscard]] bool isPaused() const { return paused_; }
    [[nodiscard]] MascotMood mood() const { return mood_; }
    [[nodiscard]] int position() const { return position_; }
    [[nodiscard]] int direction() const { return direction_; }
    [[nodiscard]] const std::string& speech() const { return speech_; }
    [[nodiscard]] const std::string& name() const { return config_.name; }

    [[nodiscard]] MascotSprite currentSprite() const;
    [[nodiscard]] ftxui::Element render(int terminalWidth) const;

private:
    core::MascotConfig config_;
    MascotMood mood_ = MascotMood::Roaming;
    int position_ = 2;
    int direction_ = 1;  // +1 right, -1 left
    int animFrame_ = 0;
    int stepsSincePause_ = 0;
    int pauseTicksRemaining_ = 0;
    std::size_t phraseIndex_ = 0;
    std::string speech_;
    int speechTicksRemaining_ = 0;
    bool paused_ = false;
};

}  // namespace termi_rex::component
