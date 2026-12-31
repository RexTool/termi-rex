#include "component/mascot.hpp"

#include <algorithm>
#include <utility>

namespace termi_rex::component {

MascotController::MascotController(core::MascotConfig config)
    : config_(std::move(config)) {
    if (!config_.enabled) {
        mood_ = MascotMood::Hidden;
    }
}

void MascotController::configure(core::MascotConfig config) {
    config_ = std::move(config);
    if (!config_.enabled) {
        mood_ = MascotMood::Hidden;
    } else if (mood_ == MascotMood::Hidden) {
        mood_ = MascotMood::Roaming;
    }
}

void MascotController::tick(int terminalWidth) {
    if (!isVisible()) return;

    ++animFrame_;

    if (speechTicksRemaining_ > 0) {
        --speechTicksRemaining_;
        if (speechTicksRemaining_ == 0 && mood_ != MascotMood::Thinking) {
            speech_.clear();
            if (mood_ == MascotMood::Happy) {
                mood_ = paused_ ? MascotMood::Idle : MascotMood::Roaming;
            }
        }
    }

    if (mood_ == MascotMood::Thinking) {
        return;
    }

    if (paused_) {
        mood_ = MascotMood::Sleeping;
        return;
    }

    if (pauseTicksRemaining_ > 0) {
        --pauseTicksRemaining_;
        if (pauseTicksRemaining_ == 0) {
            mood_ = MascotMood::Roaming;
        }
        return;
    }

    mood_ = MascotMood::Roaming;
    const int spriteWidth = currentSprite().width;
    const int maxPos = std::max(0, terminalWidth - spriteWidth - 1);

    if (maxPos == 0) {
        position_ = 0;
        return;
    }

    position_ += direction_;
    if (position_ >= maxPos) {
        position_ = maxPos;
        direction_ = -1;
    } else if (position_ <= 0) {
        position_ = 0;
        direction_ = 1;
    }

    ++stepsSincePause_;
    if (stepsSincePause_ >= 28) {
        stepsSincePause_ = 0;
        pauseTicksRemaining_ = 8;
        mood_ = MascotMood::Idle;
    }
}

void MascotController::setThinking(bool thinking) {
    if (thinking) {
        if (config_.enabled) {
            mood_ = MascotMood::Thinking;
            speech_ = "Thinking...";
            speechTicksRemaining_ = 0;
        }
    } else if (mood_ == MascotMood::Thinking) {
        mood_ = paused_ ? MascotMood::Sleeping : MascotMood::Roaming;
        if (speech_ == "Thinking...") {
            speech_.clear();
        }
    }
}

void MascotController::pet() {
    if (!config_.enabled) return;
    mood_ = MascotMood::Happy;
    say("*happy dino chirps*", 14);
}

void MascotController::pause() {
    paused_ = true;
    if (mood_ != MascotMood::Hidden && mood_ != MascotMood::Thinking) {
        mood_ = MascotMood::Sleeping;
    }
}

void MascotController::resume() {
    paused_ = false;
    if (config_.enabled && mood_ != MascotMood::Thinking) {
        mood_ = MascotMood::Roaming;
    }
}

void MascotController::hide() {
    mood_ = MascotMood::Hidden;
}

void MascotController::show() {
    config_.enabled = true;
    mood_ = paused_ ? MascotMood::Sleeping : MascotMood::Roaming;
}

void MascotController::say(std::string message, int ttlTicks) {
    speech_ = std::move(message);
    speechTicksRemaining_ = ttlTicks;
}

void MascotController::reactToCommand(core::CommandAction action, std::string_view detail) {
    if (!isVisible()) return;
    switch (action) {
        case core::CommandAction::Write:
        case core::CommandAction::WriteQuit:
            mood_ = MascotMood::Happy;
            say("Saved!", 12);
            break;
        case core::CommandAction::GotoLine:
            say(detail.empty() ? "Jumped!" : ("Line " + std::string(detail)), 10);
            break;
        case core::CommandAction::SearchNotes:
            say("Sniffing out notes...", 10);
            break;
        case core::CommandAction::ImportFile:
        case core::CommandAction::ExportFile:
            mood_ = MascotMood::Happy;
            say(std::string(detail), 12);
            break;
        case core::CommandAction::Help:
            if (!config_.idlePhrases.empty()) {
                say(config_.idlePhrases[phraseIndex_ % config_.idlePhrases.size()], 16);
                ++phraseIndex_;
            }
            break;
        default:
            break;
    }
}

MascotSprite MascotController::currentSprite() const {
    const bool step = (animFrame_ % 2) == 0;
    if (config_.style == "compact") {
        if (mood_ == MascotMood::Thinking) {
            return {"", step ? "~(?o>" : "~(o?>", 5};
        }
        if (mood_ == MascotMood::Happy) {
            return {"", "~(^o^)", 6};
        }
        if (mood_ == MascotMood::Sleeping) {
            return {"", "~(-_-)", 6};
        }
        if (direction_ >= 0) {
            return {"", step ? "~(_o>" : "~(_o)", 5};
        }
        return {"", step ? "<o_)~" : "(o_)~", 5};
    }

    // Default "dino" 2-line ASCII sprite (constant 6-column width).
    if (mood_ == MascotMood::Thinking) {
        return {step ? "  ??  " : "  ?.  ", "~(_o> ", 6};
    }
    if (mood_ == MascotMood::Happy) {
        return {"  ^^  ", "~(^o>!", 6};
    }
    if (mood_ == MascotMood::Sleeping) {
        return {step ? "  zZ  " : "  Zz  ", "~(-_)-", 6};
    }
    if (direction_ >= 0) {
        return {"  __  ", step ? "~(_o> " : "~(_o) ", 6};
    }
    return {"  __  ", step ? " <o_)~" : " (o_)~", 6};
}

ftxui::Element MascotController::render(int terminalWidth) const {
    using namespace ftxui;

    if (!isVisible()) {
        return text("");
    }

    const int width = std::max(20, terminalWidth);
    const MascotSprite sprite = currentSprite();
    const int pos = std::clamp(position_, 0, std::max(0, width - sprite.width - 1));

    std::string speechBubble;
    if (!speech_.empty()) {
        speechBubble = " [" + config_.name + ": " + speech_ + "]";
    } else if (mood_ == MascotMood::Thinking) {
        speechBubble = " [" + config_.name + ": thinking...]";
    }

    const int bubbleWidth = static_cast<int>(speechBubble.size());
    const bool placeLeft =
        !speechBubble.empty() && (pos + sprite.width + bubbleWidth >= width - 1) && (pos >= bubbleWidth + 1);

    auto makeSpriteRow = [&](const std::string& line, bool attachBubble) -> Element {
        Elements parts;
        if (attachBubble && !speechBubble.empty()) {
            if (placeLeft) {
                const int leftPad = std::max(0, pos - bubbleWidth);
                if (leftPad > 0) parts.push_back(text(std::string(static_cast<std::size_t>(leftPad), ' ')));
                parts.push_back(text(speechBubble) | color(Color::YellowLight));
                parts.push_back(text(line) | bold | color(Color::GreenLight));
            } else {
                if (pos > 0) parts.push_back(text(std::string(static_cast<std::size_t>(pos), ' ')));
                parts.push_back(text(line) | bold | color(Color::GreenLight));
                parts.push_back(text(speechBubble) | color(Color::YellowLight));
            }
        } else {
            if (pos > 0) parts.push_back(text(std::string(static_cast<std::size_t>(pos), ' ')));
            parts.push_back(text(line) | bold | color(Color::GreenLight));
        }
        return hbox(std::move(parts));
    };

    if (sprite.topLine.empty()) {
        return makeSpriteRow(sprite.bottomLine, true);
    }

    return vbox({
        makeSpriteRow(sprite.topLine, true),
        makeSpriteRow(sprite.bottomLine, false),
    });
}

}  // namespace termi_rex::component
